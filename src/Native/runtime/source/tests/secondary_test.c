/* Standalone script-entity / wardrobe fixture. No game or mod DLL is loaded. */
/* Zig's optimized Windows target defines NDEBUG. Keep fixture checks active. */
#undef NDEBUG
#include <assert.h>
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define FIELD(t,p,o) (*(t *)((uint8_t *)(p)+(o)))
#define LUCIA_MODEL UINT64_C(1)
#define JASON_MODEL UINT64_C(2)
enum { MaxParts=128 };
typedef struct { uint8_t *kit; } RenderPart;
static _Alignas(32) uint8_t peds[4][0x180],owners[4][0x400],draws[4][0x160];
static uint8_t *viewer;
static bool in_story;
static uint32_t scene_id=1;
static uint32_t current_scene_id(void) { return scene_id; }
static DWORD tick=100;
static void *fiber=(void *)1;
static uint64_t calls,id,cells[2],ref_words[2];
static void log_line(const char *s) { (void)s; }
static uint64_t ped_model(uint8_t *p) { return p ? *p : 0; }
static uint8_t *local_ped(void) { return viewer; }
static uint8_t *lucia_player(uint8_t *p) { return ped_model(p)==LUCIA_MODEL ? p : NULL; }
static bool story_playing(void) { return in_story; }
static bool verified_scene_actor(uint8_t *p,uint8_t *v) { (void)v; return in_story && *p==3; }
static uint8_t *title_owner(uint32_t handle)
{
    for (unsigned i=0;i<4;++i) if (handle==FIELD(uint32_t,peds[i],0x9c)) return owners[i];
    return NULL;
}
#define TITLE(t,rva) ((t)title_owner)
#undef GetCurrentFiber
#define GetCurrentFiber() fiber
#define IsThreadAFiber() (fiber!=NULL)
#define GetTickCount() tick
#include "../story_outfit.h"
#include "../companion_lucia.h"

static void init(uint64_t n) { id=n; }
static uint64_t *call(void)
{
    ++calls;
    assert(id==SECONDARY_NATIVE);
    memcpy(cells,ref_words,sizeof(cells));
    return cells;
}
static uint8_t *decode(const ScriptEntity *ref)
{
    /* Low 32 bits deliberately look like the WRONG valid wardrobe handle. */
    if (ref->first!=UINT64_C(0x2345678900c60000) || ref->second>3) return NULL;
    return peds[ref->second];
}
static uint32_t handle(unsigned i) { return FIELD(uint32_t,peds[i],0x9c); }
static SecondarySample sample(void)
{
    tick+=251;
    sample_story_outfit();
    return current_secondary(jason_viewer_handle(viewer),tick);
}
int main(void)
{
    for (unsigned i=0;i<4;++i) {
        FIELD(uint32_t,peds[i],0x9c)=0x860000+i*0x400000;
        FIELD(uint8_t,peds[i],0x30)=3;
        FIELD(uintptr_t,owners[i],8)=(uintptr_t)peds[i]|3;
        FIELD(uint8_t *,peds[i],0x28)=draws[i];
        FIELD(uint8_t *,draws[i],0x150)=draws[i];
    }
    *peds[0]=2; *peds[1]=3; *peds[2]=1; *peds[3]=1;
    viewer=peds[0];
    outfit_fiber=fiber;
    outfit_native_init=init;
    outfit_native_call=call;
    secondary_available=true;
    resolve_script_entity=decode;
    ref_words[0]=UINT64_C(0x2345678900c60000); ref_words[1]=2;
    SecondarySample first=sample();
    assert(calls==1 && first.viewer==handle(0) && first.handle==handle(2));
    assert(current_story_wardrobe()==OutfitUnknown);
    assert(find_npc_lucia(viewer,first,false)==peds[2]);
    in_story=true;
    remember_npc_lucia(peds[1],owners[1]+0xc8);
    assert(find_npc_lucia(viewer,first,true)==peds[2]);
    ref_words[0]=0;
    SecondarySample gap=sample();
    assert(!gap.handle && gap.revision!=first.revision);
    assert(find_npc_lucia(viewer,gap,true)==peds[1]);
    ++scene_id;
    assert(!find_npc_lucia(viewer,gap,true));
    in_story=false;
    assert(!find_npc_lucia(viewer,gap,false));
    ref_words[0]=UINT64_C(0x2345678900c60000);
    SecondarySample reacquired=sample();
    assert(reacquired.handle==first.handle && reacquired.revision!=first.revision);
    ref_words[1]=3;
    SecondarySample wake=sample();
    assert(wake.handle==handle(3) && find_npc_lucia(viewer,wake,false)==peds[3]);
    FIELD(uintptr_t,owners[3],8)=(uintptr_t)peds[2];
    assert(!find_npc_lucia(viewer,wake,false));
    FIELD(uintptr_t,owners[3],8)=(uintptr_t)peds[3];
    assert(!current_secondary(handle(1),tick).handle && !current_secondary(handle(0),tick+1501).handle);
    ref_words[1]=0; assert(!sample().handle);
    ref_words[1]=3; *peds[3]=2; assert(!sample().handle);
    *peds[3]=1; FIELD(uint8_t,peds[3],0x30)=1; assert(!sample().handle);
    FIELD(uint8_t,peds[3],0x30)=3;
    fiber=(void *)2;
    uint64_t before=calls;
    sample(); assert(calls==before);
    fiber=outfit_fiber;
    assert(sample().handle==handle(3));
    viewer=peds[2]; before=calls;
    assert(!sample().handle && calls==before);
    assert(active_target_handle()==handle(2));
    viewer=NULL; assert(!sample().handle && !active_target_handle());
    /* Mission handoff: no scene, no secondary report, a new Lucia ped is built. */
    viewer=peds[0]; in_story=false;
    SecondarySample none={0};
    assert(!find_npc_lucia(viewer,none,false));
    remember_npc_lucia(peds[2],owners[2]+0xc8);
    assert(find_npc_lucia(viewer,none,false)==peds[2]);
    FIELD(uint8_t *,draws[3],0x150)=NULL;
    remember_npc_lucia(peds[3],owners[3]+0xc8);
    assert(find_npc_lucia(viewer,none,false)==peds[3]);
    FIELD(uint8_t *,peds[3],0x28)=NULL;
    assert(find_npc_lucia(viewer,none,false)==peds[3]);
    FIELD(uint8_t *,peds[3],0x28)=draws[3];
    FIELD(uint8_t *,draws[3],0x150)=draws[3];
    assert(find_npc_lucia(viewer,none,false)==peds[3]);
    remember_npc_lucia(peds[1],owners[1]+0xc8);
    assert(find_npc_lucia(viewer,none,false)==peds[3]);
    uint32_t temporary=handle(3);
    FIELD(uint32_t,peds[3],0x9c)=temporary+0x400000;
    assert(find_npc_lucia(viewer,none,false)==peds[2]);
    FIELD(uintptr_t,owners[2],8)=0;
    assert(!find_npc_lucia(viewer,none,false));
    FIELD(uintptr_t,owners[2],8)=(uintptr_t)peds[2]|3;
    viewer=peds[2];
    memset(lucia_history,0,sizeof(lucia_history));
    remember_npc_lucia(peds[2],owners[2]+0xc8);
    viewer=peds[0];
    assert(find_npc_lucia(viewer,none,false)==peds[2]);
    remember_npc_lucia(peds[3],owners[3]+0xc8);
    assert(find_npc_lucia(viewer,none,false)==peds[3]);
    FIELD(uintptr_t,owners[3],8)=0;
    assert(find_npc_lucia(viewer,none,false)==peds[2]);
    FIELD(uintptr_t,owners[3],8)=(uintptr_t)peds[3]|3;
    viewer=NULL;
    CompanionWatch w={0};
    assert(companion_refresh(&w,true,false,8,false,0,owners[3],draws[3],100)==CompanionHandoff);
    assert(companion_refresh(&w,true,false,8,false,0,owners[3],draws[3],101)==CompanionStable);
    assert(companion_refresh(&w,true,false,8,true,0,owners[3],draws[3],102)==CompanionHandoff);
    assert(companion_refresh(&w,true,false,8,true,7,owners[3],draws[3],103)==CompanionHandoff);
    assert(companion_refresh(&w,true,false,8,true,7,owners[2],draws[3],104)==CompanionHandoff);
    assert(companion_refresh(&w,true,false,8,true,7,owners[2],draws[2],105)==CompanionHandoff);
    assert(companion_refresh(&w,true,false,10,true,7,owners[2],draws[2],106)==CompanionHandoff);
    assert(companion_refresh(&w,true,false,10,true,7,owners[2],draws[2],12105)==CompanionStable);
    assert(companion_refresh(&w,true,false,10,true,7,owners[2],draws[2],12106)==CompanionCheck);
    assert(companion_refresh(&w,false,false,10,true,7,owners[2],draws[2],12107)==CompanionStable);
    assert(!companion_face_bound(true,false,true) && !companion_face_bound(true,true,false));
    assert(!companion_face_bound(false,true,true) && companion_face_bound(true,true,true));
    assert(!outfit_available);
    (void)connect_outfit_reader;
    puts("Secondary-player, wake, scene, stale handle, and face fixtures passed.");
    return 0;
}
