/* SPDX-License-Identifier: GPL-3.0-or-later
 * Session policy and Xbox layout adapted in C from modpapi/scripthook-vi
 * 0.7.0, src/core/{online_guard,game_ready} and src/games/gta6/gta6_{mode,profile}.
 * Copyright (C) 2026 the ScriptHook VI contributors. Modified 2026-12-15.
 * Accept only the observed Story000 pair, never the inferred launch default.
 * The title input callback supplies the clock. No script natives are called. */
enum {
    StoryModeGlobal=0xAAE3B70, StoryPlayerGlobal=0xAB56E38,
    Story000=0x5B5EEFFE, StorySamples=30, StorySpacingMs=16
};
typedef enum { StoryWaiting,StoryConfirmed,StoryStop } StorySignal;
static SRWLOCK story_lock=SRWLOCK_INIT;
#ifdef NUANNUAN_LIVE
static uint64_t live_epoch=1;
static bool live_paused;
void nnDropPreview(void);
#endif
static struct {
    const uint8_t *image;
    uintptr_t object;
    ULONGLONG last;
    unsigned samples;
    bool stopped;
} story;

static bool story_read(const void *address,void *out,size_t size)
{
    SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),address,out,size,&got) && got==size;
}

static bool different_content(uint32_t id)
{
    return id==0x609ae393u || id==0x62c09cc6u || id==0x8d3a6a32u ||
           id==0xa4f76795u || id==0xc4986fcdu;
}

static StorySignal story_signal(const uint8_t *game,uintptr_t *object)
{
    uintptr_t after,player,model;
    uint32_t modes[3];
    if (!story_read(game+StoryModeGlobal,object,sizeof(*object))) return StoryStop;
    if (!*object) return StoryWaiting;
    if ((*object&7) || *object>UINTPTR_MAX-0x4c ||
        !story_read((void *)(*object+0x40),modes,sizeof(modes))) return StoryStop;
    if (different_content(modes[0]) || different_content(modes[2])) return StoryStop;
    if (modes[0]!=Story000 || modes[2]!=Story000) return StoryWaiting;
    if (!story_read(game+StoryPlayerGlobal,&player,sizeof(player))) return StoryStop;
    if (!player) return StoryWaiting;
    if ((player&7) || player>UINTPTR_MAX-0xa0 ||
        !story_read((void *)(player+0x20),&model,sizeof(model)) ||
        !story_read(game+StoryModeGlobal,&after,sizeof(after))) return StoryStop;
#ifdef NUANNUAN_LIVE
    /* Input may observe a switch away and back between two script callbacks.
       Invalidate the old offer even if the original pointers have returned. */
    static uintptr_t last_player,last_model;
    static uint32_t last_handle;
    uint32_t handle;
    if (!story_read((void *)(player+0x9c),&handle,sizeof(handle))) return StoryWaiting;
    if (player!=last_player || model!=last_model || handle!=last_handle) {
        last_player=player;
        last_model=model;
        last_handle=handle;
        ++live_epoch;
        nnDropPreview();
    }
#endif
    return model && after==*object ? StoryConfirmed : StoryWaiting;
}

/* A query can revoke permission but never accumulate samples. Serialize the
   decision and control-word change, never a call into the game. */
static void guard_set_available(bool available);
static bool story_check_locked(bool tick,ULONGLONG now)
{
    if (!story.image || story.stopped) return false;
    uintptr_t object=0;
    StorySignal signal=story_signal(story.image,&object);
    if (signal!=StoryConfirmed || story.object!=object) {
        if (story.samples==StorySamples) {
#ifdef NUANNUAN_LIVE
            ++live_epoch;
#endif
            guard_set_available(false);
        }
        story.samples=0;
        story.object=object;
        if (signal==StoryStop) {
            story.stopped=true;
            log_line("[StudioCore/story] transition or read fault, stopped until exit");
        }
        if (signal!=StoryConfirmed) return false;
    }
    if (tick && story.samples<StorySamples && (!story.samples || now-story.last>=StorySpacingMs)) {
        story.last=now;
        if (++story.samples==StorySamples) guard_set_available(true);
    }
    return story.samples==StorySamples;
}

static bool story_check(bool tick,ULONGLONG now)
{
    AcquireSRWLockExclusive(&story_lock);
    bool ready=story_check_locked(tick,now);
    ReleaseSRWLockExclusive(&story_lock);
    return ready;
}

static bool story_ready(void) { return story_check(false,0); }
