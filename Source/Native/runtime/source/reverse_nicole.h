static SRWLOCK reverse_lock=SRWLOCK_INIT;
static struct {
    uint32_t model, bank;
    uint16_t word;
    LookRequest look, high;
    uint8_t *source;
    ULONGLONG next, retry_actors;
    uint64_t keys[256];
    unsigned key_count;
    uint32_t actors[16];
} reverse_nicole;
static uint8_t *current_owner(uint8_t *ped);
static bool redraw(uint8_t *owner);
static int reverse_region(const RenderPart *part)
{
    if (!part->definition) return 0;
    uint64_t key=FIELD(uint64_t,part->definition,0x18);
    if (key==MANDY_UPPER) return 1;
    if (key==MANDY_LOWER) return 2;
    return 0;
}
static void reverse_note_actor(uint8_t *ped)
{
    uint32_t handle=FIELD(uint32_t,ped,0x9c);
    AcquireSRWLockExclusive(&reverse_lock);
    for (unsigned i=0;i<ARRAYSIZE(reverse_nicole.actors);++i) {
        if (reverse_nicole.actors[i]==handle) break;
        if (!reverse_nicole.actors[i]) { reverse_nicole.actors[i]=handle; break; }
    }
    ReleaseSRWLockExclusive(&reverse_lock);
}
static void reverse_tick(ULONGLONG now)
{
    AcquireSRWLockExclusive(&reverse_lock);
    if (now>=reverse_nicole.next) {
        reverse_nicole.next=now+1000;
        typedef uint8_t *(*Lookup)(uint64_t,uint32_t *,void *);
        typedef void (*IssueModel)(uint16_t *,const uint32_t *,const void *,const uint32_t *,uint8_t,uint8_t,uint8_t,const void *);
        typedef uint8_t (*Ready)(uint32_t);
        typedef uint8_t (*Loaded)(LookRequest *);
        typedef LookRequest *(*Default)(LookRequest *,uint64_t,void *);
        if (!(reverse_nicole.word&0x3fff)) {
            reverse_nicole.model=0x3fffff;
            if (TITLE(Lookup,0xbf810)(LUCIA_MODEL,&reverse_nicole.model,NULL) && (reverse_nicole.model&0x3fffff)!=0x3fffff) {
                uint32_t zero=0;
                _Alignas(16) uint8_t extra[16]={0};
                TITLE(IssueModel,0x7a0f90)(&reverse_nicole.word,&reverse_nicole.model,appearance_game+0xaaeb6ec,&zero,6,1,0,extra);
            }
        }
        if ((reverse_nicole.word&0x3fff) && TITLE(Ready,0x4f16110)(reverse_nicole.model)) {
            if (!reverse_nicole.look.kit) {
                LookRequest wanted={0};
                TITLE(Default,0x27aa9e0)(&wanted,LUCIA_MODEL,NULL);
                if (wanted.kit) reverse_nicole.look=request_look(wanted);
            }
            if (reverse_nicole.look.kit && !reverse_nicole.high.kit) {
                LookRequest high=reverse_nicole.look;
                high.detail=15;
                reverse_nicole.high=request_look(high);
            }
            LookRequest *look=reverse_nicole.high.kit && TITLE(Loaded,0x19e4dd0)(&reverse_nicole.high) ? &reverse_nicole.high : &reverse_nicole.look;
            if (look->kit && TITLE(Loaded,0x19e4dd0)(look)) {
                uint8_t *source=TITLE(GetAsset,0x2778940)(look);
                if (source && source!=reverse_nicole.source) {
                    reverse_nicole.source=source;
                    char line[200];
                    snprintf(line,sizeof(line),"[Valentina/reverse.ready] Lucia default kit=%08x family=%08x detail=%x; requests retained until process exit",look->kit,look->family,FIELD(uint8_t,source,0x39));
                    log_line(line);
                }
            }
        }
    }
    uint32_t actors[16]={0};
    if (now>=reverse_nicole.retry_actors) {
        reverse_nicole.retry_actors=now+2000;
        memcpy(actors,reverse_nicole.actors,sizeof(actors));
    }
    ReleaseSRWLockExclusive(&reverse_lock);
    typedef uint8_t *(*Owner)(uint32_t);
    for (unsigned i=0;i<ARRAYSIZE(actors);++i) {
        if (!actors[i]) continue;
        uint8_t *owner=TITLE(Owner,0x50a16e0)(actors[i]);
        uint8_t *ped=owner ? (uint8_t *)(FIELD(uintptr_t,owner,8)&~(uintptr_t)15) : NULL;
        if (!ped || FIELD(uint32_t,ped,0x9c)!=actors[i] || ped_model(ped)!=DONOR_MODEL) {
            AcquireSRWLockExclusive(&reverse_lock);
            if (reverse_nicole.actors[i]==actors[i]) reverse_nicole.actors[i]=0;
            ReleaseSRWLockExclusive(&reverse_lock);
            continue;
        }
        uint8_t *draw=FIELD(uint8_t *,ped,0x28);
        uint8_t *render=draw ? FIELD(uint8_t *,draw,0x150) : NULL;
        bool applied=false;
        AcquireSRWLockShared(&displays_lock);
        for (unsigned j=0;j<ARRAYSIZE(retained);++j)
            if (render && slot_render(j)==render && retained[j].copy.reverse_face && retained[j].copy.ped==ped) applied=true;
        ReleaseSRWLockShared(&displays_lock);
        if (!applied && !FIELD(uint8_t,owner+0xc8,0x288)) redraw(owner);
    }
}
static bool reverse_read_face(uint8_t *source,DonorFace *face)
{
    unsigned ops=FIELD(uint32_t,source,0x350),refs=FIELD(uint32_t,source,0x18c),defs=FIELD(uint32_t,source,0x274);
    uint8_t *kits=FIELD(uint8_t *,source,0x190),*definitions=FIELD(uint8_t *,source,0x278);
    if (!kits || !definitions || !ops || ops>256) return false;
    for (unsigned i=0;i<ops;++i) {
        PartOperation *block=FIELD(PartOperation *,source,0x358+(i/16)*8);
        if (!block) return false;
        PartOperation op=block[i%16];
        if ((op.flags&1) || op.kind!=4 || op.index>=refs || op.index>=defs) continue;
        uint8_t *kit=kits+24*op.index,*def=definitions+128*op.index;
        int slot=category_slot(FIELD(uint32_t,def,0x54));
        int region=FIELD(uint32_t,kit,0)==0x492eee75 ? 1 : FIELD(uint32_t,kit,0)==0x07d27af3 ? 2 : 0;
        if (slot<0 && !region) continue;
        uint8_t *g=stream_value(source,0x1a8,0x68,op.key),*dep=stream_value(source,0x1b8,0x48,op.key);
        if ((region || slot<=Hair || slot>=EyeCaps) && (!g || !FIELD(void *,g,0) || !dep || !FIELD(void *,dep,0) || !FIELD(unsigned,dep,8))) continue;
        RenderPart part={.kit=kit,.definition=def,.geometry=g,.dependencies=dep};
        if (region) face->body[region-1]=part;
        else face->parts[slot]=part;
    }
    unsigned mods=FIELD(uint32_t,source,0x284);
    uint8_t *m=FIELD(uint8_t *,source,0x288);
    for (unsigned i=0;m && mods<=512 && i<mods;++i) {
        uint8_t *record=m+80*i;
        uint32_t id=FIELD(uint32_t,record,0);
        if (id==0x3a30a5f3) face->face_groups[0]=record;
        if (id==0x0bf1ad68) face->face_groups[1]=record;
    }
    memcpy(face->maps,source+0x7c,sizeof(face->maps));
    face->rig=FIELD(uint32_t,source,0x78);
    return face->parts[Head].geometry && face->parts[Hair].geometry && face->parts[Eyes].geometry &&
        face->body[0].geometry && face->body[1].geometry && face->face_groups[0] && face->face_groups[1];
}
static bool reverse_skin_ready(uint8_t *source,const DonorFace *face)
{
    uint64_t keys[256];
    unsigned count=0;
    for (unsigned zone=0;zone<3;++zone) {
        const RenderPart *part=zone ? &face->body[zone-1] : &face->parts[Head];
        for (unsigned ch=0;ch<5;++ch) {
            uint8_t *m=FIELD(uint8_t *,part->geometry,0x10+8*ch);
            if (!m) continue;
            unsigned n=FIELD(uint16_t,m,0x18);
            uint8_t *entries=FIELD(uint8_t *,m,0x10);
            if (n>256 || (n && !entries)) return false;
            for (unsigned i=0;i<(n ? n : 1);++i) {
                uint64_t key=n ? FIELD(uint64_t,entries,16*i+8) : FIELD(uint64_t,m,0);
                if (!key) continue;
                unsigned j=0;
                while (j<count && keys[j]!=key) ++j;
                if (j<count) continue;
                if (count==ARRAYSIZE(keys)) return false;
                keys[count++]=key;
            }
        }
    }
    typedef void *(*Texture)(uint32_t,uint64_t);
    unsigned hits=0;
    uint32_t bank=FIELD(uint32_t,source,0x310);
    for (unsigned i=0;i<count;++i)
        if (TITLE(Texture,0x2e7220)(bank,keys[i]) || ((reverse_nicole.bank&0x1fffffff) && TITLE(Texture,0x2e7220)(reverse_nicole.bank,keys[i]))) ++hits;
    if (count && hits==count) return true;
    if (!(reverse_nicole.bank&0x1fffffff) && count) {
        typedef struct { const uint64_t *keys; uint32_t count,pad; } Keys;
        typedef void (*Request)(uint32_t *,const Keys *,uint8_t,uint8_t,uint8_t);
        memcpy(reverse_nicole.keys,keys,count*sizeof(*keys));
        reverse_nicole.key_count=count;
        Keys request={reverse_nicole.keys,count,0};
        reverse_nicole.bank=0x80000000u;
        TITLE(Request,0x2eaeb0)(&reverse_nicole.bank,&request,0,2,0);
    }
    return false;
}
static bool reverse_copy(DisplayCopy *copy,uint8_t *view,uint8_t *source,const DonorFace *face)
{
    unsigned sources=FIELD(uint32_t,view,0x8c),parts=FIELD(uint32_t,view,0x98),mods=FIELD(uint32_t,view,0x1fc),banks=FIELD(uint32_t,view,0x244);
    uint8_t **list=FIELD(uint8_t **,view,0x90),*detail=FIELD(uint8_t *,view,0x238);
    uint8_t **modlist=FIELD(uint8_t **,view,0x200);
    uint32_t *banklist=FIELD(uint32_t *,view,0x248);
    if (!sources || sources>MaxSources || !list || !detail || !parts || parts>MaxParts || mods>MaxModifiers || (mods && !modlist) || banks>MaxSources || (banks && !banklist)) return false;
    memcpy(copy->view,view,ViewBytes);
    memcpy(copy->sources,list,sources*sizeof(*list));
    memcpy(copy->detail,detail,sources);
    for (unsigned i=0;i<sources;++i) if (!list[i] || detail[i]>3) return false;
    copy->sources[sources]=source;
    copy->detail[sources]=donor_detail(source);
    FIELD(uint8_t **,copy->view,0x90)=copy->sources;
    FIELD(uint8_t *,copy->view,0x238)=copy->detail;
    FIELD(uint32_t,copy->view,0x88)=FIELD(uint32_t,copy->view,0x8c)=sources+1;
    FIELD(uint32_t,copy->view,0x230)=FIELD(uint32_t,copy->view,0x234)=sources+1;
    if (banks) memcpy(copy->banks,banklist,banks*sizeof(*banklist));
    unsigned n=add_bank(copy->banks,banks,FIELD(uint32_t,source,0x310));
    n=add_bank(copy->banks,n,reverse_nicole.bank);
    memcpy(copy->face_banks,copy->banks,n*sizeof(uint32_t));
    copy->face_bank_list.count=copy->face_bank_list.capacity=n;
    copy->face_bank_list.data=copy->face_banks;
    FIELD(uint32_t *,copy->view,0x248)=copy->banks;
    FIELD(uint32_t,copy->view,0x240)=FIELD(uint32_t,copy->view,0x244)=n;
    copy->reverse_face=true;
    copy->face_replaced=copy->hair_replaced=false;
    copy->body_mask=copy->body_meshes=copy->skin_channels=0;
    copy->red_normal_groups=copy->red_normal_reports=0;
    copy->sampler_changes=0;
    copy->groom_mask=copy->makeup_visited=copy->makeup_tags=copy->makeup_layers=0;
    copy->overlay_removed=copy->overlay_applied=0;
    for (unsigned i=0;i<MaxParts;++i) copy->body[i].kit=0;
    memcpy(copy->maps,face->maps,sizeof(copy->maps));
    bool present[SlotCount]={0};
    unsigned out_count=0;
    for (unsigned i=0;i<parts;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group || group[i%3].source>=sources) return false;
        RenderPart input=group[i%3],out=input;
        int slot=worn_slot(&input),region=reverse_region(&input);
        if (slot>=0) {
            if (!face->parts[slot].definition) continue;
            out=face->parts[slot]; out.source=(uint8_t)sources; present[slot]=true;
            if (slot==Head) {
                copy->face_skin=(SkinBinding){input.geometry ? FIELD(uint8_t *,input.geometry,0x10) : NULL,NULL,FIELD(uint8_t *,out.geometry,0x10),input.geometry,out.geometry};
                copy->face_replaced=true;
            }
            if (slot==Hair) copy->hair_replaced=true;
        } else if (region && input.geometry) {
            uint8_t *g=copy->body[i].geometry,*def=copy->body[i].definition;
            const RenderPart *donor=&face->body[region-1];
            memcpy(g,input.geometry,0x60); memcpy(def,input.definition,128);
            for (unsigned ch=0;ch<5;++ch) {
                if (ch<3) FIELD(uint64_t,def,0x18+8*ch)=FIELD(uint64_t,donor->definition,0x18+8*ch);
                FIELD(uint8_t *,g,0x10+8*ch)=FIELD(uint8_t *,donor->geometry,0x10+8*ch);
            }
            copy->body[i].skin=(SkinBinding){FIELD(uint8_t *,input.geometry,0x10),NULL,FIELD(uint8_t *,donor->geometry,0x10),input.geometry,g};
            copy->body[i].kit=FIELD(uint32_t,input.kit,0);
            copy->body_mask|=1u<<(region-1);
            out.geometry=g; out.definition=def;
        }
        copy->groups[out_count/3][out_count%3]=out;
        ++out_count;
    }
    for (int slot=0;slot<SlotCount;++slot) {
        if (present[slot] || !face->parts[slot].definition) continue;
        if (out_count==MaxParts) return false;
        RenderPart out=face->parts[slot]; out.source=(uint8_t)sources;
        copy->groups[out_count/3][out_count%3]=out; ++out_count;
    }
    if (!copy->face_replaced || !copy->hair_replaced) return false;
    for (unsigned i=0;i<(out_count+2)/3;++i) FIELD(RenderPart *,copy->view,0xa0+8*i)=copy->groups[i];
    FIELD(uint32_t,copy->view,0x98)=out_count;
    unsigned m=0;
    for (unsigned i=0;i<mods;++i) {
        uint8_t *mod=modlist[i];
        if (mod) {
            uint32_t id=FIELD(uint32_t,mod,0);
            if (id==0xf170c7b7 || id==0x877467c9) continue;
        }
        copy->modifiers[m++]=mod;
    }
    copy->modifiers[m++]=face->face_groups[0];
    copy->modifiers[m++]=face->face_groups[1];
    FIELD(uint32_t,copy->view,0x1f8)=FIELD(uint32_t,copy->view,0x1fc)=m;
    FIELD(uint8_t **,copy->view,0x200)=copy->modifiers;
    memcpy(copy->decal_view,copy->view,ViewBytes);
    return true;
}
static bool reverse_build(uint8_t *render,uint8_t *ped,uint8_t *view,unsigned flags,uint8_t queued)
{
    reverse_note_actor(ped);
    uint64_t key=0;
    if (FIELD(uint8_t,view,0x288) || !wardrobe_key(view,&key)) return false;
    AcquireSRWLockExclusive(&reverse_lock);
    uint8_t *source=reverse_nicole.source;
    DonorFace face={0};
    bool parts_ready=source && reverse_read_face(source,&face);
    bool skin_ready=parts_ready && reverse_skin_ready(source,&face);
    if (!skin_ready) {
        static ULONGLONG next_report;
        ULONGLONG now=GetTickCount64();
        if (now>=next_report) {
            next_report=now+15000;
            char line[200];
            snprintf(line,sizeof(line),"[Valentina/reverse.wait] handle=%08x source=%u parts=%u skin=%u bank=%08x requestedTextures=%u",FIELD(uint32_t,ped,0x9c),source!=NULL,parts_ready,skin_ready,reverse_nicole.bank,reverse_nicole.key_count);
            log_line(line);
        }
        ReleaseSRWLockExclusive(&reverse_lock); return false;
    }
    AcquireSRWLockExclusive(&displays_lock);
    RetainedDisplay *free_slot=NULL;
    DisplayCopy *latest=NULL;
    for (unsigned i=PlayerSlots;i<ARRAYSIZE(retained);++i) {
        void *owned=slot_render(i);
        if (!owned && !free_slot) free_slot=&retained[i];
        DisplayCopy *c=&retained[i].copy;
        if (owned==render && c->reverse_face && c->ped==ped && c->player_handle==FIELD(uint32_t,ped,0x9c) && c->owner_view==view && c->wardrobe==key && (!latest || c->published>latest->published)) latest=c;
    }
    if (latest) {
        InterlockedIncrement(&CONTAINING_RECORD(latest,RetainedDisplay,copy)->readers);
        ReleaseSRWLockExclusive(&displays_lock); ReleaseSRWLockExclusive(&reverse_lock);
        build_snapshot(render,ped,latest,flags,queued); finish_reading_display(latest); return true;
    }
    if (!free_slot || !reverse_copy(&free_slot->copy,view,source,&face)) { ReleaseSRWLockExclusive(&displays_lock); ReleaseSRWLockExclusive(&reverse_lock); return false; }
    DisplayCopy *copy=&free_slot->copy;
    copy->ped=ped; copy->owner_view=view; copy->draw=FIELD(uint8_t *,ped,0x28);
    copy->player_handle=FIELD(uint32_t,ped,0x9c); copy->local_handle=0; copy->actor_generation=0;
    copy->wardrobe=key; copy->donor_face=face; copy->native_hair=0xc3705dc9;
    hold_banks(copy); InterlockedIncrement(&free_slot->readers); publish_display(free_slot,render);
    ReleaseSRWLockExclusive(&displays_lock); ReleaseSRWLockExclusive(&reverse_lock);
    build_snapshot(render,ped,copy,flags,queued);
    char line[240];
    snprintf(line,sizeof(line),"[Valentina/reverse.applied] handle=%08x head=144e6ee3 hair=c3705dc9 skinRegions=%x bodyMeshReplaced=0 clothing/body-profile/tags=Valentina makeup=Lucia-default-native",copy->player_handle,copy->body_mask);
    log_line(line);
    finish_reading_display(copy);
    return true;
}
