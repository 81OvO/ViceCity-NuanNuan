#if defined(VALENTINA_BODY) || defined(PRICILLA_VALENTINA_BODY)
/* cs_valentina body items. valentina-body.log (2026-12-11): the engine returns
   rig group 2 for these four; e2cf81e3/53f9a174 give the same controls as
   cs_mandy. 3abddada and 8989f992 returned no rig data and are left out.
   Control 0 accepts any value the engine returns. */
static const struct { uint32_t item, control; } body_items[]={
    {0xe619434a,0}, {0xe2cf81e3,0}, {0x53f9a174,0}, {0x917f47d3,0}
};
#else
/* cs_mandy variation d915aece, profile be32b83a. These wardrobe items have
   no drawable. The engine reads their kit and state to assemble rig presets
   for the actor and the fitted clothing. They never go into a render list. */
static const struct { uint32_t item, control; } body_items[]={
    {0xe50b1137,0xb73beee7}, {0xe2cf81e3,0xb505c12e}, {0x78dbdd55,0x3434799d},
    {0x1959e557,0x6139be3f}, {0xa58d2940,0x534e53f9}, {0xe98904df,0x192fab3e},
    {0x75d96b01,0x1d61da02}, {0xca9a0cef,0xa693fe91}, {0xba26c63b,0x232e2674},
    {0xe180d739,0xe71b9547}, {0x03ff7512,0x397e3b37}, {0x53f9a174,0xd466c01e}
};
#endif
enum { BodyItemCount=ARRAYSIZE(body_items), WardrobeViewOffset=0xc8 };
typedef void (*BodyRigPass)(uint8_t *owner);
static BodyRigPass native_apply_body, native_clear_body;
static volatile LONG body_enabled;
/* Items added by an apply pass. A clear pass always strips every item. */
static volatile LONG body_mask=(1<<BodyItemCount)-1;
/* Keep Lucia's own BodyShapePreset items while applying the donor items. */
static volatile LONG body_keep_lucia;
static unsigned body_wanted(void)
{
    return (unsigned)__builtin_popcount((unsigned)InterlockedCompareExchange(&body_mask,0,0));
}
typedef struct { uint32_t capacity,count; uint32_t *values; } RigValues;
typedef struct { uint32_t capacity,count; RigValues *groups; } RigGroups;
typedef bool (*ReadRigGroups)(uint8_t family,uint32_t kit,RigGroups *out);
static ReadRigGroups native_rig_groups;
static _Thread_local unsigned *profile_reads;

#ifdef VALENTINA_BODY
/* Rig groups the engine returns for donor items and Lucia's own presets. */
static void log_rig_groups(uint32_t kit,const RigGroups *out)
{
    static const uint32_t watched[]={
        0xe619434a,0xe2cf81e3,0x53f9a174,0x3abddada,0x917f47d3,0x8989f992,
        0x9d40f390,0x22a15897,0xedec524e
    };
    static struct { uint32_t kit,sum; } seen[64];
    static LONG lines;
    unsigned w=0;
    while (w<ARRAYSIZE(watched) && watched[w]!=kit) ++w;
    if (w==ARRAYSIZE(watched) || !out->groups || out->count>8) return;
    char text[900];
    size_t k=0;
    uint32_t sum=kit;
    for (unsigned g=0;g<out->count && k+40<sizeof(text);++g) {
        const RigValues *values=&out->groups[g];
        unsigned n=values->values && values->count<=values->capacity ? values->count : 0;
        k+=(size_t)snprintf(text+k,sizeof(text)-k,"g%u(%u)=",g,n);
        for (unsigned j=0;j<n && j<24 && k+12<sizeof(text);++j) {
            k+=(size_t)snprintf(text+k,sizeof(text)-k,"%08x ",values->values[j]);
            sum=sum*31+values->values[j];
        }
        sum=sum*31+n;
    }
    unsigned free_slot=ARRAYSIZE(seen);
    for (unsigned i=0;i<ARRAYSIZE(seen);++i) {
        if (seen[i].kit==kit && seen[i].sum==sum) return;
        if (!seen[i].kit && free_slot==ARRAYSIZE(seen)) free_slot=i;
    }
    if (free_slot<ARRAYSIZE(seen)) seen[free_slot].kit=kit, seen[free_slot].sum=sum;
    if (InterlockedIncrement(&lines)>200) return;
    char line[1000];
    snprintf(line,sizeof(line),"[NuanNuan/body.rig] kit=%08x owner=%s groups=%u %s",kit,
             w<6 ? "瓦伦蒂娜" : "露西亚预设",out->count,text);
    log_line(line);
}
#endif

/* Record the values returned to the native rig builder, rather than just
   counting the input parts in the mod's copy of the wardrobe. */
static bool read_profile_groups(uint8_t family,uint32_t kit,RigGroups *out)
{
    bool found=native_rig_groups(family,kit,out);
#ifdef VALENTINA_BODY
    if (found && out) log_rig_groups(kit,out);
#endif
    if (!profile_reads || !found || !out || !out->groups || out->count!=5) return found;
    for (unsigned i=0;i<BodyItemCount;++i) {
        if (body_items[i].item!=kit) continue;
        for (unsigned g=0;g<out->count;++g) {
            const RigValues *values=&out->groups[g];
            if (!values->values || values->count>values->capacity) continue;
            for (unsigned j=0;j<values->count;++j)
                if (!body_items[i].control || values->values[j]==body_items[i].control) *profile_reads|=1u<<i;
        }
        break;
    }
    return found;
}

typedef struct {
    _Alignas(32) uint8_t owner[WardrobeViewOffset+ViewBytes];
    RenderPart groups[(MaxParts+2)/3][3];
    struct { uint32_t kit[6], definition[32]; } items[BodyItemCount];
} RigWardrobe;

static bool builtin_shape_item(uint32_t kit,bool keep_lucia)
{
    for (unsigned i=0;i<BodyItemCount;++i)
        if (body_items[i].item==kit) return true;
    /* The three BodyShapePreset variations in player_story000_00. During
       removal include both sets so a toggle can clear the previous shape. */
    return !keep_lucia && (kit==0x9d40f390 || kit==0x22a15897 || kit==0xedec524e);
}

static void add_rig_part(RigWardrobe *scratch,unsigned index,RenderPart part)
{
    RenderPart *group=scratch->groups[index/3];
    group[index%3]=part;
    FIELD(RenderPart *,scratch->owner,WardrobeViewOffset+0xa0+(index/3)*8)=group;
}

static unsigned run_body_pass(BodyRigPass pass,uint8_t *owner,bool clearing)
{
    uint8_t *view=owner+WardrobeViewOffset;
    unsigned n=FIELD(uint32_t,view,0x98);
    if (!n || n>MaxParts || !FIELD(uint32_t,view,0x8c) || !FIELD(void *,view,0x90)) {
        pass(owner);
        return 0;
    }
    RigWardrobe scratch;
    memcpy(scratch.owner,owner,sizeof(scratch.owner));
    unsigned kept=0;
    for (unsigned i=0;i<n;++i) {
        const RenderPart *group=FIELD(RenderPart *,view,0xa0+(i/3)*8);
        if (!group) { pass(owner); return 0; }
        const RenderPart *part=&group[i%3];
        if (!part->definition) continue;
        if (!part->kit) { pass(owner); return 0; }
        if (!builtin_shape_item(FIELD(uint32_t,part->definition,0x50),clearing || InterlockedCompareExchange(&body_keep_lucia,0,0)))
            add_rig_part(&scratch,kept++,*part);
    }
    uint8_t *rig_view=scratch.owner+WardrobeViewOffset;
    if (kept+BodyItemCount>MaxParts) {
        /* The title stores the group table inline. Keep a full wardrobe's
           clothes and modifiers in the first pass, then apply the body. */
        FIELD(uint32_t,rig_view,0x98)=kept;
        pass(scratch.owner);
        kept=0;
        FIELD(uint32_t,rig_view,0x1fc)=0;
    }
    memset(scratch.items,0,sizeof(scratch.items));
    unsigned mask=(unsigned)InterlockedCompareExchange(&body_mask,0,0);
    for (unsigned i=0;i<BodyItemCount;++i) {
        if (!clearing && !(mask&(1u<<i))) continue;
        uint32_t item=body_items[i].item;
        uint32_t *kit=scratch.items[i].kit,*def=scratch.items[i].definition;
        kit[0]=def[0x50/4]=item;
        kit[2]=def[0x3c/4]=0x44e21c90; /* Equipped default state. */
        add_rig_part(&scratch,kept++,(RenderPart){.definition=(uint8_t *)def,.kit=(uint8_t *)kit});
    }
    FIELD(uint32_t,rig_view,0x98)=kept;
    unsigned read_mask=0;
    unsigned *outer=profile_reads;
    profile_reads=clearing ? NULL : &read_mask;
    pass(scratch.owner);
    profile_reads=outer;
    return (unsigned)__builtin_popcount(read_mask);
}

/* Keep only generation-bearing handles across callbacks. A newly rendered
   mission double may already have a complete wardrobe before the first tick. */
typedef struct {
    uint32_t handle,revision;
    uintptr_t draw,render,owner;
    bool applied;
    ULONGLONG retry;
#ifdef PRICILLA_VALENTINA_BODY
    uint8_t *ped;
    uint64_t model;
    bool touched;
    unsigned last_rig_result;
#endif
} BodyActor;
static BodyActor body_actors[DisplaySlots];
static SRWLOCK body_actors_lock=SRWLOCK_INIT;
#ifdef PRICILLA_VALENTINA_BODY
static uint8_t *volatile pricilla_body_target;
static bool selected_body_actor(uint8_t *ped,uint8_t *view);
static void track_body_previews(void);

static bool body_lucia_identity(uint8_t *ped,uint8_t *view)
{
    uint64_t model=ped_model(ped);
    return model && model!=JASON_MODEL && model!=DONOR_MODEL &&
           (npc_lucia_identity(ped,view) || scene_head(view));
}
#endif

static bool body_actor(uint8_t *ped,uint8_t *view)
{
    if (!ped || !view) return false;
#ifdef PRICILLA_VALENTINA_BODY
    uint8_t *target=InterlockedCompareExchangePointer((void *volatile *)&pricilla_body_target,NULL,NULL);
    if (!target || (FIELD(uint32_t,ped,0x9c)&0x3e0000u)!=0x60000u) return false;
    uint64_t model=ped_model(ped);
    if (!model || model==JASON_MODEL || model==DONOR_MODEL) return false;
    if (ped==target)
        return npc_lucia_identity(ped,view) || verified_scene_actor(ped,view);
    /* Some scripted cameras have no scene id. A second actor still needs
       independent identity evidence or a live, matched preview render. */
    return verified_scene_actor(ped,view) && npc_lucia_identity(ped,view);
#else
    uint64_t model=ped_model(ped);
    return model && model!=JASON_MODEL &&
           (npc_lucia_identity(ped,view) || verified_scene_actor(ped,view));
#endif
}

static void remember_body_actor(uint8_t *ped)
{
    uint32_t handle=FIELD(uint32_t,ped,0x9c);
    uintptr_t draw=FIELD(uintptr_t,ped,0x28);
    if ((handle&0x3e0000u)!=0x60000u || !draw) return;
    uintptr_t render=FIELD(uintptr_t,draw,0x150);
#ifdef PRICILLA_VALENTINA_BODY
    uint64_t model=ped_model(ped);
#endif
    AcquireSRWLockExclusive(&body_actors_lock);
    BodyActor *free_slot=NULL;
    for (unsigned i=0;i<ARRAYSIZE(body_actors);++i) {
        BodyActor *slot=&body_actors[i];
        if (slot->handle==handle) {
#ifdef PRICILLA_VALENTINA_BODY
            bool same_actor=slot->ped==ped && slot->model==model;
            if (!same_actor || slot->draw!=draw || slot->render!=render)
                *slot=(BodyActor){.handle=handle,.draw=draw,.render=render,.revision=slot->revision+1,
                                  .ped=ped,.model=model,.touched=same_actor && slot->touched,
                                  .last_rig_result=same_actor ? slot->last_rig_result : 0};
#else
            if (slot->draw!=draw || slot->render!=render)
                *slot=(BodyActor){.handle=handle,.draw=draw,.render=render,.revision=slot->revision+1};
#endif
            free_slot=NULL;
            break;
        }
        if (!slot->handle && !free_slot) free_slot=slot;
    }
    if (free_slot) {
        *free_slot=(BodyActor){.handle=handle,.draw=draw,.render=render};
#ifdef PRICILLA_VALENTINA_BODY
        free_slot->ped=ped;
        free_slot->model=model;
#endif
    }
    ReleaseSRWLockExclusive(&body_actors_lock);
}

#ifdef PRICILLA_VALENTINA_BODY
static bool note_body_pass(uint8_t *ped)
{
    uint32_t handle=FIELD(uint32_t,ped,0x9c);
    uint64_t model=ped_model(ped);
    bool found=false;
    AcquireSRWLockExclusive(&body_actors_lock);
    for (unsigned i=0;i<ARRAYSIZE(body_actors);++i) {
        BodyActor *slot=&body_actors[i];
        if (slot->handle!=handle || slot->ped!=ped || slot->model!=model) continue;
        slot->touched=true;
        found=true;
        break;
    }
    ReleaseSRWLockExclusive(&body_actors_lock);
    return found;
}
#endif

/* A native clear can reuse the very same ped, wardrobe, draw and render.
   Invalidating after it completes also prevents an older timer result from
   marking that same generation as healthy. */
static void invalidate_body(uint32_t handle)
{
    if (!handle) return;
    AcquireSRWLockExclusive(&body_actors_lock);
    for (unsigned i=0;i<ARRAYSIZE(body_actors);++i) {
        BodyActor *slot=&body_actors[i];
        if (slot->handle!=handle) continue;
        ++slot->revision;
        slot->applied=false;
        slot->retry=0;
        break;
    }
    ReleaseSRWLockExclusive(&body_actors_lock);
}

static void apply_actor_body(uint8_t *owner)
{
#ifdef STUDIO_CORE
    if (!story_ready()) { native_apply_body(owner); return; }
#endif
#ifdef PRICILLA_VALENTINA_BODY
    if (!owner) { native_apply_body(owner); return; }
#endif
    uint8_t *ped=(uint8_t *)(FIELD(uintptr_t,owner,8)&~(uintptr_t)15);
    if (InterlockedCompareExchange(&body_enabled,0,0) && body_actor(ped,owner+WardrobeViewOffset)) {
#ifdef PRICILLA_VALENTINA_BODY
        if (current_owner(ped)!=owner) { native_apply_body(owner); return; }
#endif
        remember_body_actor(ped);
#ifdef PRICILLA_VALENTINA_BODY
        if (!note_body_pass(ped)) { native_apply_body(owner); return; }
#endif
        if (run_body_pass(native_apply_body,owner,false)!=body_wanted())
            invalidate_body(FIELD(uint32_t,ped,0x9c));
    } else native_apply_body(owner);
}

#ifdef VALENTINA_BODY
/* Change which donor items are applied; every tracked actor is rebuilt. */
static void set_body_selection(unsigned mask,bool keep_lucia)
{
    mask&=(1u<<BodyItemCount)-1;
    LONG old_mask=InterlockedExchange(&body_mask,(LONG)mask);
    LONG old_keep=InterlockedExchange(&body_keep_lucia,keep_lucia);
    if (old_mask==(LONG)mask && old_keep==(LONG)keep_lucia) return;
    AcquireSRWLockExclusive(&body_actors_lock);
    for (unsigned i=0;i<ARRAYSIZE(body_actors);++i)
        if (body_actors[i].handle) {
            ++body_actors[i].revision;
            body_actors[i].applied=false;
            body_actors[i].retry=0;
        }
    ReleaseSRWLockExclusive(&body_actors_lock);
}
#endif

static void clear_actor_body(uint8_t *owner)
{
#ifdef STUDIO_CORE
    if (!story_ready()) { native_clear_body(owner); return; }
#endif
#ifdef PRICILLA_VALENTINA_BODY
    if (!owner) { native_clear_body(owner); return; }
#endif
    uint8_t *ped=(uint8_t *)(FIELD(uintptr_t,owner,8)&~(uintptr_t)15);
    bool tracked=ped && InterlockedCompareExchange(&body_enabled,0,0);
#ifdef PRICILLA_VALENTINA_BODY
    if (tracked && body_actor(ped,owner+WardrobeViewOffset) && current_owner(ped)==owner) {
        run_body_pass(native_clear_body,owner,true);
        invalidate_body(FIELD(uint32_t,ped,0x9c));
    } else {
        native_clear_body(owner);
        if (tracked && ped_model(ped)==LUCIA_MODEL) invalidate_body(FIELD(uint32_t,ped,0x9c));
    }
#else
    uint32_t handle=tracked ? FIELD(uint32_t,ped,0x9c) : 0;
    if (tracked && body_actor(ped,owner+WardrobeViewOffset)) run_body_pass(native_clear_body,owner,true);
    else native_clear_body(owner);
    invalidate_body(handle);
#endif
}

/* Native wardrobe changes enter the two hooks above. This title-thread pass
   covers already-spawned actors, menu toggles, and reused mission handles. */
static void update_body_actors(bool enabled)
{
    static ULONGLONG next;
    LONG previous=InterlockedExchange(&body_enabled,enabled);
    ULONGLONG now=GetTickCount64();
    if (previous==(LONG)enabled && now<next) return;
    next=now+250;
#ifdef PRICILLA_VALENTINA_BODY
    if (enabled && !previous) track_body_previews();
#endif
    for (unsigned i=0;i<ARRAYSIZE(body_actors);++i) {
        AcquireSRWLockShared(&body_actors_lock);
        BodyActor actor=body_actors[i];
        ReleaseSRWLockShared(&body_actors_lock);
        if (!actor.handle) continue;
#ifdef STUDIO_CORE
        uint8_t *owner=face_core_owner(actor.handle);
#else
        uint8_t *owner=TITLE(uint8_t *(*)(uint32_t),0x50a16e0)(actor.handle);
#endif
        uint8_t *ped=owner ? (uint8_t *)(FIELD(uintptr_t,owner,8)&~(uintptr_t)15) : NULL;
#ifdef PRICILLA_VALENTINA_BODY
        uint8_t *view=owner ? owner+WardrobeViewOffset : NULL;
        bool live=ped && ped==actor.ped && FIELD(uint32_t,ped,0x9c)==actor.handle &&
                  ped_model(ped)==actor.model;
        if (live && (FIELD(uint8_t,view,0x288) || !FIELD(uint32_t,view,0x98))) continue;
        live=live && body_lucia_identity(ped,view);
        bool selected=live && enabled && selected_body_actor(ped,view);
        live=live && (selected || actor.touched);
        uintptr_t draw=live ? FIELD(uintptr_t,ped,0x28) : 0;
        uintptr_t render=draw ? FIELD(uintptr_t,draw,0x150) : 0;
#ifdef STUDIO_CORE
        /* The native wardrobe can rebuild while the story gate is closed. */
        if (!previous) { actor.applied=false; actor.retry=0; }
#endif
        if (selected && (!render || (actor.owner==(uintptr_t)owner && actor.draw==draw && actor.render==render &&
            (actor.applied || now<actor.retry)))) continue;
#else
        bool live=ped && FIELD(uint32_t,ped,0x9c)==actor.handle && FIELD(uintptr_t,ped,0x28)==actor.draw;
        uintptr_t render=live ? FIELD(uintptr_t,actor.draw,0x150) : 0;
        bool selected=enabled;
        if (live && enabled && (!render || (actor.owner==(uintptr_t)owner && actor.render==render &&
            (actor.applied || now<actor.retry)))) continue;
        if (live && (FIELD(uint8_t,owner+WardrobeViewOffset,0x288) ||
                     !FIELD(uint32_t,owner+WardrobeViewOffset,0x98))) continue;
        if (live && !body_actor(ped,owner+WardrobeViewOffset)) {
            /* A cinematic alias can outlive its scene. Never give its
               replacement a body on the strength of the cached handle. */
            if (enabled || ped_model(ped)==JASON_MODEL) live=false;
        }
#endif
        unsigned resolved=0, wanted=body_wanted();
        if (live) {
#ifdef PRICILLA_VALENTINA_BODY
            if (selected && !note_body_pass(ped)) continue;
#endif
            run_body_pass(native_clear_body,owner,true);
            if (selected) resolved=run_body_pass(native_apply_body,owner,false);
            else native_apply_body(owner);
#ifdef PRICILLA_VALENTINA_BODY
            if (!selected || actor.last_rig_result!=resolved+1) {
#else
            if (!actor.retry || resolved==wanted || !selected) {
#endif
                char message[220];
#ifdef PRICILLA_VALENTINA_BODY
                snprintf(message,sizeof(message),"[NuanNuan/body.profile] handle=%08x profile=%s rigControls=%u/%u",
                         actor.handle,selected ? "valentina" : "lucia",resolved,selected ? wanted : 0u);
#elif defined(VALENTINA_BODY)
                snprintf(message,sizeof(message),"[NuanNuan/body.profile] handle=%08x role=%s camera=%u profile=%s items=%02lx keepLucia=%ld rigControls=%u/%u",
                         actor.handle,ped==local_ped() ? "player" : "npc",(unsigned)cinematic_camera(),
                         enabled ? "valentina" : "wardrobe",(long)InterlockedCompareExchange(&body_mask,0,0),
                         (long)InterlockedCompareExchange(&body_keep_lucia,0,0),resolved,enabled ? wanted : 0u);
#else
                snprintf(message,sizeof(message),"[NuanNuan/body.profile] handle=%08x role=%s camera=%u profile=%s rigControls=%u/%u",
                         actor.handle,ped==local_ped() ? "player" : "npc",(unsigned)cinematic_camera(),
                         enabled ? "be32b83a" : "wardrobe",resolved,enabled ? wanted : 0u);
#endif
                log_line(message);
            }
        }
        AcquireSRWLockExclusive(&body_actors_lock);
        BodyActor *slot=&body_actors[i];
        if (slot->handle==actor.handle && slot->draw==actor.draw && slot->revision==actor.revision) {
            if (live && selected) {
#ifdef PRICILLA_VALENTINA_BODY
                slot->draw=draw;
                slot->last_rig_result=resolved+1;
#endif
                slot->render=render;
                slot->owner=(uintptr_t)owner;
                slot->applied=resolved==wanted;
                slot->retry=now+2000;
            }
            else *slot=(BodyActor){0};
        }
        ReleaseSRWLockExclusive(&body_actors_lock);
    }
}
