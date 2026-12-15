/* Read Lucia's persistent outfit through ViceHook on Mandy's script fiber.
   A render or timer callback only reads the most recent complete sample. */
enum StoryWardrobe { OutfitUnknown, OutfitPersonal, OutfitStory };
#ifndef FACE_CORE
static void (*outfit_native_init)(uint64_t);
static void (*outfit_native_push)(uint64_t);
static uint64_t *(*outfit_native_call)(void);
static void *outfit_fiber;
static DWORD next_outfit_poll;
static bool outfit_available,secondary_available;
#define SECONDARY_NATIVE UINT64_C(0xda47d31e9be29968)
typedef struct { uint64_t first,second; } ScriptEntity;
typedef uint8_t *(*ResolveEntity)(const ScriptEntity *ref);
static ResolveEntity resolve_script_entity;
static uint32_t read_companion_handle(const ScriptEntity *ref,uint8_t *viewer);
static uint32_t jason_viewer_handle(uint8_t *viewer);
#endif

/* Publish the actor pair together. The revision records even a brief loss
   between two appearance ticks, including wakeup with a reused handle. */
typedef struct { uint32_t viewer,handle,revision; DWORD sampled; } SecondarySample;
#ifdef FACE_CORE
/* No script fiber in this host. Only the game's observed actors/wardrobes
   may identify a companion. Never synthesize a script handle or outfit. */
static SecondarySample current_secondary(uint32_t viewer,DWORD now)
{
    return (SecondarySample){.viewer=viewer,.sampled=now};
}
static enum StoryWardrobe current_story_wardrobe(void) { return OutfitUnknown; }
#else
static SecondarySample secondary;
static SRWLOCK secondary_lock=SRWLOCK_INIT;
static void publish_secondary(uint32_t viewer,uint32_t handle,DWORD now)
{
    AcquireSRWLockExclusive(&secondary_lock);
    if (secondary.viewer!=viewer || secondary.handle!=handle ||
        (viewer && now-secondary.sampled>1500)) ++secondary.revision;
    secondary.viewer=viewer;
    secondary.handle=handle;
    secondary.sampled=now;
    ReleaseSRWLockExclusive(&secondary_lock);
}
static SecondarySample current_secondary(uint32_t viewer,DWORD now)
{
    AcquireSRWLockShared(&secondary_lock);
    SecondarySample sample=secondary;
    ReleaseSRWLockShared(&secondary_lock);
    if (!viewer || sample.viewer!=viewer || now-sample.sampled>1500) sample.handle=0;
    return sample;
}
static volatile LONG64 outfit_sample;
static uint8_t *local_ped(void);

static void connect_outfit_reader(void)
{
    outfit_fiber=IsThreadAFiber() ? GetCurrentFiber() : NULL;
    secondary_available=outfit_available=false;
    publish_secondary(0,0,GetTickCount());
    InterlockedExchange64(&outfit_sample,0);
    next_outfit_poll=0;
    HMODULE mod=GetModuleHandleW(L"ViceHook.dll");
    if (!mod) return;
    BOOL (*exists)(uint64_t)=(void *)GetProcAddress(mod,"nativeExists");
    if (!exists) return;
    outfit_native_init=(void *)GetProcAddress(mod,"nativeInit");
    outfit_native_push=(void *)GetProcAddress(mod,"nativePush64");
    outfit_native_call=(void *)GetProcAddress(mod,"nativeCall");
    outfit_available=outfit_native_init && outfit_native_push && outfit_native_call && exists(UINT64_C(0x8213fcac2369aa2b));
    secondary_available=outfit_native_init && outfit_native_call && resolve_script_entity && exists(SECONDARY_NATIVE);
    log_line(secondary_available ? "[Mandy/secondary.api] VI_GET_SECONDARY_PLAYER_PED ready" :
                                   "[Mandy/secondary.api] secondary native or entity resolver unavailable");
}

static void sample_story_outfit(void)
{
    if (!outfit_fiber || !IsThreadAFiber() || GetCurrentFiber()!=outfit_fiber) return;
    DWORD now=GetTickCount();
    if (next_outfit_poll && (LONG)(now-next_outfit_poll)<0) return;
    next_outfit_poll=now+250;
    uint8_t *viewer=local_ped();
    uint32_t viewer_handle=jason_viewer_handle(viewer), handle=0;
    if (viewer_handle && secondary_available) {
        outfit_native_init(SECONDARY_NATIVE);
        uint64_t *cells=outfit_native_call();
        if (cells) {
            _Alignas(16) ScriptEntity ref={cells[0],cells[1]};
            if (ref.first) handle=read_companion_handle(&ref,viewer);
        }
    }
    publish_secondary(viewer_handle,handle,now);
    if (!viewer || !outfit_available) {
        InterlockedExchange64(&outfit_sample,0);
        return;
    }
    outfit_native_init(UINT64_C(0x8213fcac2369aa2b));
    outfit_native_push(UINT32_C(0xd058819f)); /* player_lucia */
    uint64_t *result=outfit_native_call();
    uint32_t id=result ? (uint32_t)*result : UINT32_MAX;
    InterlockedExchange64(&outfit_sample,(LONG64)(((uint64_t)now<<32)|id));
}

static enum StoryWardrobe current_story_wardrobe(void)
{
    uint64_t sample=(uint64_t)InterlockedCompareExchange64(&outfit_sample,0,0);
    if (!sample || GetTickCount()-(DWORD)(sample>>32)>1000 || (uint32_t)sample==UINT32_MAX)
        return OutfitUnknown;
    return (uint32_t)sample ? OutfitStory : OutfitPersonal;
}
#endif
