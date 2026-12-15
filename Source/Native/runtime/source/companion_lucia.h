/* Only the handle crosses callbacks. Resolve the current wardrobe owner on
   the appearance timer before using it, including after a save or despawn. */
static volatile LONG active_npc_handle;
static volatile LONG64 observed_scene_lucia;
/* Mission scripts can dress a separate Lucia ped outside any scene, and the
   secondary-player native does not report it. Keep the latest one built. */
static volatile LONG observed_world_lucia;
static SRWLOCK lucia_history_lock=SRWLOCK_INIT;
static uint32_t lucia_history[16];
static void remember_lucia_handle(uint32_t handle)
{
    AcquireSRWLockExclusive(&lucia_history_lock);
    unsigned i=0;
    while (i<ARRAYSIZE(lucia_history)-1 && lucia_history[i]!=handle && lucia_history[i]) ++i;
    memmove(lucia_history+1,lucia_history,i*sizeof(*lucia_history));
    lucia_history[0]=handle;
    ReleaseSRWLockExclusive(&lucia_history_lock);
}
static uint32_t current_scene_id(void);
static bool story_playing(void);
static bool verified_scene_actor(uint8_t *ped,uint8_t *view);

static uint32_t jason_viewer_handle(uint8_t *viewer)
{
    return ped_model(viewer)==JASON_MODEL ? FIELD(uint32_t,viewer,0x9c) : 0;
}
#ifndef FACE_CORE
static uint32_t read_companion_handle(const ScriptEntity *ref,uint8_t *viewer)
{
    /* The entity native returns two 64-bit cells. Use the same resolver and
       ped type check as IS_ENTITY_A_PED on this supported build. */
    uint8_t *ped=resolve_script_entity(ref);
    if (!ped || ped==viewer || FIELD(uint8_t,ped,0x30)!=3 || ped_model(ped)==JASON_MODEL) return 0;
    uint32_t handle=FIELD(uint32_t,ped,0x9c);
    return (handle&0x3e0000u)==0x60000u ? handle : 0;
}
#endif

static bool npc_lucia_identity(uint8_t *ped,uint8_t *view)
{
    uint64_t model=ped_model(ped);
    if (model==LUCIA_MODEL) return true;
    if (!model || model==JASON_MODEL || !view || FIELD(uint8_t,view,0x288)) return false;
    unsigned n=FIELD(uint32_t,view,0x98);
    if (n>MaxParts) return false;
    /* Alternate story actors can wear Lucia's named protagonist head.
       Both kits use player_story000_00_head_fr1_lat_000_m. */
    for (unsigned i=0;i<n;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) continue;
        uint8_t *kit=group[i%3].kit;
        uint32_t id=kit ? FIELD(uint32_t,kit,0) : 0;
        if (id==0x144e6ee3u || id==0xa4ee28a8u) return true;
    }
    return false;
}

static void remember_npc_lucia(uint8_t *ped,uint8_t *view)
{
    if (!ped || !view) return;
    uint32_t handle=FIELD(uint32_t,ped,0x9c);
    if ((handle&0x3e0000u)!=0x60000u) return;
    bool identity=npc_lucia_identity(ped,view);
    if (identity) remember_lucia_handle(handle);
    if (!jason_viewer_handle(local_ped())) return;
    if (identity) InterlockedExchange(&observed_world_lucia,(LONG)handle);
    if (story_playing() && (identity || verified_scene_actor(ped,view)))
        InterlockedExchange64(&observed_scene_lucia,(LONG64)(((uint64_t)current_scene_id()<<32)|handle));
}

static uint8_t *resolve_npc_lucia(uint32_t handle,uint8_t *viewer)
{
    if ((handle&0x3e0000u)!=0x60000u) return NULL;
#ifdef STUDIO_CORE
    uint8_t *owner=face_core_owner(handle);
#else
    uint8_t *owner=TITLE(uint8_t *(*)(uint32_t),0x50a16e0)(handle);
#endif
    if (!owner) return NULL;
    uint8_t *ped=(uint8_t *)(FIELD(uintptr_t,owner,8)&~(uintptr_t)15);
    if (!ped || ped==viewer || FIELD(uint32_t,ped,0x9c)!=handle) return NULL;
    return (npc_lucia_identity(ped,owner+0xc8) || verified_scene_actor(ped,owner+0xc8)) ? ped : NULL;
}

static uint8_t *find_npc_lucia(uint8_t *viewer,SecondarySample sample,bool scene)
{
    uint8_t *npc=resolve_npc_lucia(sample.handle,viewer);
    if (!scene) InterlockedExchange64(&observed_scene_lucia,0);
    if (npc) return npc;
    if (scene) {
        /* A scripted double can be the only Lucia currently streamed. It must
           never displace a ready secondary actor. */
        uint64_t actor=(uint64_t)InterlockedCompareExchange64(&observed_scene_lucia,0,0);
        npc=(uint32_t)(actor>>32)==current_scene_id() ? resolve_npc_lucia((uint32_t)actor,viewer) : NULL;
        if (npc) return npc;
    }
    uint32_t history[ARRAYSIZE(lucia_history)];
    AcquireSRWLockShared(&lucia_history_lock);
    memcpy(history,lucia_history,sizeof(history));
    ReleaseSRWLockShared(&lucia_history_lock);
    for (unsigned i=0;i<ARRAYSIZE(history);++i) {
        npc=resolve_npc_lucia(history[i],viewer);
        if (!npc) continue;
        if (i) {
            static uint32_t reported;
            if (reported!=history[i]) {
                reported=history[i];
                char line[180];
                snprintf(line,sizeof(line),"[NuanNuan/target.fallback] newest=%08x restored=%08x historyIndex=%u",history[0],history[i],i);
                log_line(line);
            }
        }
        return npc;
    }
    return NULL;
}

static uint32_t active_target_handle(void)
{
    uint8_t *viewer=local_ped();
    if (ped_model(viewer)==JASON_MODEL)
        return (uint32_t)InterlockedCompareExchange(&active_npc_handle,0,0);
    return lucia_player(viewer) ? FIELD(uint32_t,viewer,0x9c) : 0;
}

enum CompanionRefresh { CompanionStable, CompanionHandoff, CompanionCheck };
typedef struct {
    uint32_t revision;
    LONG scene;
    bool camera,active;
    uint8_t *owner,*draw;
    ULONGLONG next;
} CompanionWatch;

static enum CompanionRefresh companion_refresh(CompanionWatch *w,bool active,bool changed,uint32_t revision,
                                              bool camera,LONG scene,uint8_t *owner,uint8_t *draw,ULONGLONG now)
{
    if (!active) { *w=(CompanionWatch){0}; return CompanionStable; }
    bool handoff=!w->active || changed || w->revision!=revision || w->scene!=scene ||
                 w->camera!=camera || w->owner!=owner || w->draw!=draw;
    if (!handoff && now<w->next) return CompanionStable;
    /* Some scripted resets keep both pointers and issue no wardrobe event. */
    *w=(CompanionWatch){.revision=revision,.scene=scene,.active=true,.camera=camera,
                        .owner=owner,.draw=draw,.next=now+12000};
    return handoff ? CompanionHandoff : CompanionCheck;
}
static bool companion_face_bound(bool replaced,bool donor_mesh,bool donor_skin)
{
    return replaced && donor_mesh && donor_skin;
}
