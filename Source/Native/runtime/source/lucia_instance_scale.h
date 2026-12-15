/* SPDX-License-Identifier: GPL-3.0-or-later
 * Local story actor only, on the serialized input callback. No archetype,
 * wardrobe, save or config writes. The separate body switch owns presets. */
static wchar_t instance_scale_path[PATH_CAPACITY];

static unsigned parse_instance_scale(const char *s,size_t n)
{
    if (n && s[n-1]=='\n') {
        --n;
        if (n && s[n-1]=='\r') --n;
    }
    // Disabled covers missing, "original" and any malformed record.
    if (n!=11 || memcmp(s,"scale=",6) || s[7]!='.' || (s[6]!='0' && s[6]!='1')) return 0;
    unsigned value=s[6]-'0';
    for (unsigned i=8;i<11;++i) {
        if (s[i]<'0' || s[i]>'9') return 0;
        value=value*10+(s[i]-'0');
    }
    return value>=850 && value<=1150 ? value : 0;
}

static unsigned read_instance_scale(bool *busy)
{
    HANDLE file=CreateFileW(instance_scale_path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                            OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file==INVALID_HANDLE_VALUE) {
        DWORD error=GetLastError();
        *busy=error==ERROR_SHARING_VIOLATION || error==ERROR_LOCK_VIOLATION;
        return 0;
    }
    BY_HANDLE_FILE_INFORMATION info;
    char text[16];
    DWORD count=0;
    bool ok=GetFileType(file)==FILE_TYPE_DISK && GetFileInformationByHandle(file,&info) &&
        !(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) &&
        info.nNumberOfLinks==1 && !info.nFileSizeHigh && info.nFileSizeLow<sizeof(text) &&
        read_config_bytes(file,text,sizeof(text),&count,busy) && count==info.nFileSizeLow;
    CloseHandle(file);
    return ok ? parse_instance_scale(text,count) : 0;
}

typedef struct {
  uint8_t *ped,*arch,*matrix[4];
  uint32_t handle;
  uint64_t key,epoch;
  uintptr_t session;
} ScaleActor;

static bool scale_current(ScaleActor *actor) {
  *actor=(ScaleActor){0};
  AcquireSRWLockExclusive(&story_lock);
  bool ready=story_check_locked(false,0);
  actor->session=story.object;
#ifdef NUANNUAN_LIVE
  actor->epoch=live_epoch;
#endif
  ReleaseSRWLockExclusive(&story_lock);
  if(!ready)return false;
  uint8_t *p=local_ped();
  // The identity and both links occupy one 128-byte span. Never retain the
  // sampled bytes or reuse this observation for a write in a later tick.
  struct ScaleLinks {
    uint8_t *arch,*draw,kind,pad[7],*secondary,rest[92];
    uint32_t handle;
  } observed;
  _Static_assert(offsetof(struct ScaleLinks,kind)==0x10 && offsetof(struct ScaleLinks,secondary)==0x18 &&
                 offsetof(struct ScaleLinks,handle)==0x7c && sizeof(observed)==0x80,"local actor layout");
  if(!p || !story_read(p+0x20,&observed,sizeof(observed)) || observed.kind!=3 || !observed.arch ||
     !story_read(observed.arch+0x60,&actor->key,sizeof(actor->key)) || actor->key!=LUCIA_MODEL)return false;
  actor->arch=observed.arch;
  actor->handle=observed.handle;
  if((actor->handle&0x3e0000)!=0x60000 || (actor->handle&0x1ffff)==0x1ffff)return false;
  actor->ped=p;
  actor->matrix[0]=p+0x40;
  if(observed.draw){
    actor->matrix[1]=observed.draw+0x160;
    actor->matrix[2]=observed.draw+0x1e0;
  }
  if(observed.secondary)actor->matrix[3]=observed.secondary+0x50;
  return p==local_ped();
}

static bool scale_same(const ScaleActor *a,const ScaleActor *b) {
  return a->ped==b->ped && a->handle==b->handle && a->arch==b->arch && a->key==b->key &&
         a->session==b->session && a->epoch==b->epoch;
}

// Only a read-only scan may share the region description between matrices.
// A write or rollback always queries the current page again.
static bool scale_read_matrix(uint8_t *m,MEMORY_BASIC_INFORMATION *info,float v[16]) {
  uintptr_t addr=(uintptr_t)m;
  if(!m || (addr&3) || addr>UINTPTR_MAX-64)return false;
  if(addr<(uintptr_t)info->BaseAddress || addr+64>(uintptr_t)info->BaseAddress+info->RegionSize) {
    if(!VirtualQuery(m,info,sizeof(*info)))return false;
  }
  return info->State==MEM_COMMIT &&
         (info->Protect==PAGE_READWRITE || info->Protect==PAGE_EXECUTE_READWRITE) &&
         addr+64<=(uintptr_t)info->BaseAddress+info->RegionSize && story_read(m,v,64);
}

static bool scale_position(const float v[16],const float pos[3]) {
  for(int i=0;i<3;i++)
    if(!isfinite(v[12+i])||!isfinite(pos[i])||fabsf(v[12+i]-pos[i])>1.f)return false;
  return true;
}

static bool scale_matrix(uint8_t *m,uint8_t *base,float v[16]) {
  MEMORY_BASIC_INFORMATION info={0};
  float pos[3];
  return scale_read_matrix(m,&info,v) && story_read(base+48,pos,sizeof(pos)) && scale_position(v,pos);
}

typedef struct {
  ScaleActor owner;
  float target,original[4][2];
  unsigned saved,touched,setting;
} ScaleRun;

static LONG scale_bits(float value) {
  LONG bits;
  memcpy(&bits,&value,sizeof(bits));
  return bits;
}

// No writes here. Read each live matrix once and bracket the scan with a
// fresh actor/session check. Only a changed value needs the guarded slow path.
enum ScaleCheck { ScaleLost,ScaleChanged,ScaleStable };
static enum ScaleCheck scale_check(const ScaleRun *run,const ScaleActor *current)
{
    MEMORY_BASIC_INFORMATION region={0};
    float root[3]={0};
    LONG goal=scale_bits(run->target-1.f);
    for (unsigned i=0;i<4;i++) {
        if (!(run->saved&(3u<<(2*i)))) continue;
        float v[16];
        uint8_t *m=current->matrix[i];
        if (m!=run->owner.matrix[i] || !scale_read_matrix(m,&region,v)) return ScaleLost;
        if (!i) memcpy(root,v+12,sizeof(root));
        if (!scale_position(v,root)) return ScaleLost;
        if (scale_bits(v[7])!=goal || scale_bits(v[11])!=goal) return ScaleChanged;
    }
    ScaleActor after;
    if (!scale_current(&after) || !scale_same(current,&after)) return ScaleLost;
    for (unsigned i=0;i<4;i++)
        if ((run->saved&(3u<<(2*i))) && current->matrix[i]!=after.matrix[i]) return ScaleLost;
    return ScaleStable;
}

// Bit 2*i+j identifies a single field. Check the live link, compare the exact bits,
// and read back from the current matrix. Never follow a detached saved pointer.
static unsigned scale_update(ScaleRun *run,bool restore) {
  unsigned wanted=restore?run->touched:run->saved,verified=0;
  ScaleActor current;
  bool checked=false;
  for(unsigned i=0;i<4;i++){
    unsigned pair=3u<<(2*i);
    if(!(wanted&pair))continue;
    float v[16];
    // The preceding pair's readback also resolved all live links. Reuse
    // that observation only for the next read, never for a write.
    if(!checked && (!scale_current(&current)||!scale_same(&current,&run->owner)))break;
    checked=false;
    uint8_t *m=current.matrix[i];
    if(m!=run->owner.matrix[i]||!scale_matrix(m,current.matrix[0],v)){
      if(!restore)break;
      continue;
    }
    if(!restore){
      bool owned=true;
      for(unsigned j=0;j<2;j++){
        LONG bits=scale_bits(v[7+4*j]);
        if(bits!=scale_bits(run->original[i][j]) && bits!=scale_bits(run->target-1.f))owned=false;
      }
      if(!owned)break;
      // The existing pair was already observed on the current actor. Skip redundant CAS and readback.
      if(scale_bits(v[7])==scale_bits(run->target-1.f) && scale_bits(v[11])==scale_bits(run->target-1.f)){
        verified|=pair;
        continue;
      }
    }
    for(unsigned j=0;j<2;j++){
      unsigned bit=1u<<(2*i+j);
      if(!(wanted&bit))continue;
      LONG orig=scale_bits(run->original[i][j]),trial=scale_bits(run->target-1.f);
      LONG now=scale_bits(v[7+4*j]),goal=restore?orig:trial;
      if(now!=orig && now!=trial)continue;
      if(now!=goal){
        // A switch can occur while reading the matrix or between its two
        // components. Verify the link as close as possible to each CAS.
        if(!scale_current(&current) || !scale_same(&current,&run->owner) || current.matrix[i]!=m)break;
        volatile LONG *field=(volatile LONG *)(m+28+16*j);
        if(InterlockedCompareExchange(field,goal,now)!=now)continue;
        if(!restore)run->touched|=bit;
      }
      verified|=bit;
    }
    if(!scale_current(&current)||!scale_same(&current,&run->owner)){
      verified&=~pair;
      break;
    }
    checked=true;
    if(current.matrix[i]!=m || !scale_matrix(m,current.matrix[0],v))verified&=~pair;
    else for(unsigned j=0;j<2;j++)
      if(scale_bits(v[7+4*j])!=scale_bits(restore?run->original[i][j]:run->target-1.f))
        verified&=~(1u<<(2*i+j));
    if(!restore && (verified&pair)!=(wanted&pair))break;
  }
  return wanted&~verified;
}

static ScaleRun scale_run;
static ScaleActor scale_candidate;
static unsigned scale_samples,scale_setting;
static float scale_base;
// After a partial rollback do not recapture a smaller subset around an
// externally changed field. Keep no values to write back to the old object.
static ScaleActor scale_conflict;
static unsigned scale_required,scale_conflict_setting;
static void stop_instance_scale(const char *reason)
{
    scale_samples=0;
    if (!scale_run.saved) return;
    unsigned failed=scale_update(&scale_run,true);
    if (failed && scale_setting==scale_run.setting) {
        scale_conflict=scale_run.owner;
        scale_conflict_setting=scale_setting;
        scale_required=failed;
    }
    char msg[192];
    snprintf(msg,sizeof(msg),"[StudioCore/scale] %s reason=%s target=%.3f touched=0x%02x failed=0x%02x",
        failed?"partial":"restored",reason,scale_run.target,scale_run.touched,failed);
    log_line(msg);
    // A disconnected actor or matrix is never revisited with its old values.
    scale_run=(ScaleRun){0};
}

static bool scale_native_pair(const float *v,float original)
{
    return isfinite(v[7]) && isfinite(v[11]) && fabsf(v[7])<.3f && fabsf(v[11])<.3f &&
           fabsf(v[7]-v[11])<.00001f && fabsf(v[7]-original)<=.00001f;
}

static void poll_instance_scale(ULONGLONG now)
{
    if (config_read_due(ScaleFile,instance_scale_path,now)) {
        bool busy=false;
        scale_setting=read_instance_scale(&busy);
        config_read_result(ScaleFile,now,busy);
    }
    if (!instance_scale_path[0]) scale_setting=0;
    if (scale_setting!=scale_conflict_setting) scale_required=0;
    if (scale_run.saved && scale_setting!=scale_run.setting)
        stop_instance_scale(scale_setting?"reselect":"off");
    if (!scale_setting) { scale_samples=0; return; }

    ScaleActor current;
    if (!scale_current(&current)) { stop_instance_scale("actor/session"); return; }
    if (scale_required && !scale_same(&scale_conflict,&current)) scale_required=0;
    // A missing link is not a new owner. Wait for the same slots to become
    // native again; never retry writes via a detached pointer.
    if (scale_required) for (unsigned i=0;i<4;i++)
        if ((scale_required&(3u<<(2*i))) && !current.matrix[i]) { scale_samples=0; return; }
    float model;
    if (!story_read(current.arch+0x1cc,&model,sizeof(model)) || !isfinite(model) || model<.8f || model>1.25f) {
        stop_instance_scale("invalid model scale");
        return;
    }
    bool starting=!scale_run.saved;
    if (starting) {
        float root[16];
        if (!scale_matrix(current.matrix[0],current.matrix[0],root) ||
            !scale_native_pair(root,root[7]) || fabsf(1.f+root[7]-model)>.001f) {
            scale_samples=0;
            return;
        }
        if (!scale_samples || !scale_same(&scale_candidate,&current) || scale_base!=model) {
            scale_samples=0;
            scale_candidate=current;
            scale_base=model;
        }
        if (++scale_samples<3) return;
        scale_run=(ScaleRun){.owner=current,.setting=scale_setting,.target=scale_setting/1000.f};
        for (unsigned i=0;i<4;i++) {
            float v[16];
            if (!scale_matrix(current.matrix[i],current.matrix[0],v) || !scale_native_pair(v,root[7])) continue;
            scale_run.saved|=3u<<(2*i);
            scale_run.original[i][0]=v[7];
            scale_run.original[i][1]=v[11];
        }
        if (!(scale_run.saved&3u)) { stop_instance_scale("root"); return; }
        if ((scale_run.saved&scale_required)!=scale_required) {
            scale_run=(ScaleRun){0};
            scale_samples=0;
            return;
        }
        scale_required=0;
    } else if (!scale_same(&current,&scale_run.owner) || scale_base!=model) {
        stop_instance_scale("actor/model");
        return;
    }
    if (!starting) {
        enum ScaleCheck check=scale_check(&scale_run,&current);
        if (check==ScaleStable) return;
        if (check==ScaleLost) { stop_instance_scale("actor/matrix lost"); return; }
    }
    if (scale_update(&scale_run,false)) {
        stop_instance_scale("matrix/verification");
        return;
    }
    if (starting) {
        char msg[128];
        snprintf(msg,sizeof(msg),"[StudioCore/scale] verified target=%.3f components=0x%02x",scale_run.target,scale_run.saved);
        log_line(msg);
    }
}
