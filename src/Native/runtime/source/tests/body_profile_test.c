/* Offline fixture for the wardrobe boundary. Does not link the game or mod. */
/* Zig's optimized Windows target defines NDEBUG. Keep fixture checks active. */
#undef NDEBUG
#include <assert.h>
#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define FIELD(t,b,o) (*(t *)((uint8_t *)(b)+(o)))
#define JASON_MODEL 2u
enum { MaxParts=128, ViewBytes=0x2a0, DisplaySlots=16 };
typedef struct { uint8_t *definition,*kit; uint8_t source,pad[7]; uint8_t *geometry,*dependencies; } RenderPart;
static _Alignas(32) uint8_t owner_data[0xc8+ViewBytes],ped_data[256];
static bool story;
static unsigned lookups,notifications;
static uint8_t *local_ped(void) { return ped_data; }
static uint64_t ped_model(uint8_t *p) { return p ? *p : 0; }
static bool npc_lucia_identity(uint8_t *p,uint8_t *v) { (void)v; return *p==1; }
static bool verified_scene_actor(uint8_t *p,uint8_t *v) { (void)v; return *p==3 && story; }
static bool cinematic_camera(void) { return story; }
static void log_line(const char *line) { ++notifications; puts(line); }
static uint8_t *owner_for(uint32_t h) { ++lookups;return h==FIELD(uint32_t,ped_data,0x9c) ? owner_data : NULL; }
#define TITLE(type,rva) ((type)owner_for)
static ULONGLONG mock_now=501;
#define GetTickCount64() mock_now
#include "../body_profile.h"

/* Independent fixture from cs_mandy and player_story000_00 outfit metadata. */
static const uint32_t shape[][2]={
    {0xe50b1137,0xb73beee7},{0xe2cf81e3,0xb505c12e},{0x78dbdd55,0x3434799d},
    {0x1959e557,0x6139be3f},{0xa58d2940,0x534e53f9},{0xe98904df,0x192fab3e},
    {0x75d96b01,0x1d61da02},{0xca9a0cef,0xa693fe91},{0xba26c63b,0x232e2674},
    {0xe180d739,0xe71b9547},{0x03ff7512,0x397e3b37},{0x53f9a174,0xd466c01e}
};
static const uint32_t lucia_kits[]={0x9d40f390,0x22a15897,0xedec524e};
static RenderPart native_groups[(MaxParts+2)/3][3];
static struct { uint32_t definition[32],kit[6]; } storage[MaxParts];
static unsigned calls,observed,body_rows,clothes,lucia_rows,modifier_passes;
static bool skip_last;

static bool lookup(uint8_t family,uint32_t kit,RigGroups *out)
{
    (void)family;
    for (unsigned i=0;i<ARRAYSIZE(shape);++i) {
        if (shape[i][0]!=kit || (skip_last && i==11)) continue;
        RigValues *v=&out->groups[i==6 ? 0 : 2];
        v->values[v->count++]=shape[i][1];
        return true;
    }
    return false;
}
static void simulate_engine(uint8_t *owner)
{
    ++calls;
    uint8_t *view=owner+0xc8;
    if (FIELD(uint32_t,view,0x1fc)) ++modifier_passes;
    unsigned count=FIELD(uint32_t,view,0x98);
    assert(count<=MaxParts);
    for (unsigned i=0;i<count;++i) {
        RenderPart *g=FIELD(RenderPart *,view,0xa0+i/3*8), *part=&g[i%3];
        uint32_t id=FIELD(uint32_t,part->definition,0x50);
        uint32_t values[5]={0};
        RigValues sets[5];
        for (unsigned j=0;j<5;++j) sets[j]=(RigValues){1,0,&values[j]};
        RigGroups out={5,5,sets};
        read_profile_groups(1,id,&out);
        for (unsigned j=0;j<ARRAYSIZE(shape);++j) if (shape[j][0]==id) {
            assert(!part->geometry && FIELD(uint32_t,part->kit,8)==0x44e21c90);
            observed|=1u<<j;
            ++body_rows;
        }
        if (id<MaxParts) { assert(part->geometry==(uint8_t *)&storage[id]); ++clothes; }
        for (unsigned j=0;j<3;++j) if (id==lucia_kits[j]) ++lucia_rows;
    }
}
static void fixture(unsigned count,bool originals)
{
    memset(owner_data,0,sizeof(owner_data));
    memset(native_groups,0,sizeof(native_groups));
    uint8_t *view=owner_data+0xc8;
    FIELD(uintptr_t,owner_data,8)=(uintptr_t)ped_data;
    FIELD(uint32_t,view,0x8c)=FIELD(uint32_t,view,0x1fc)=1;
    FIELD(void *,view,0x90)=native_groups;
    FIELD(uint32_t,view,0x98)=count;
    for (unsigned i=0;i<count;++i) {
        RenderPart *g=native_groups[i/3];
        uint32_t id=originals && i<3 ? lucia_kits[i] : i;
        storage[i].kit[0]=storage[i].definition[0x50/4]=id;
        g[i%3]=(RenderPart){.definition=(uint8_t *)storage[i].definition,.kit=(uint8_t *)storage[i].kit,
                            .geometry=(uint8_t *)&storage[i]};
        FIELD(RenderPart *,view,0xa0+i/3*8)=g;
    }
    calls=observed=body_rows=clothes=lucia_rows=modifier_passes=0;
}
int main(void)
{
    native_rig_groups=lookup;
    native_apply_body=native_clear_body=simulate_engine;
    fixture(32,true);
    uint8_t original[sizeof(owner_data)];
    memcpy(original,owner_data,sizeof(original));
    assert(run_body_pass(simulate_engine,owner_data,false)==12);
    assert(observed==0xfff && body_rows==12 && clothes==29 && lucia_rows==0 && calls==1);
    assert(!memcmp(original,owner_data,sizeof(original)));
    fixture(32,true);
    run_body_pass(simulate_engine,owner_data,true);
    assert(body_rows==12 && clothes==29 && lucia_rows==3);
    fixture(128,false);
    assert(run_body_pass(simulate_engine,owner_data,false)==12);
    assert(calls==2 && clothes==128 && body_rows==12 && modifier_passes==1);
    fixture(1,false);
    skip_last=true;
    assert(run_body_pass(simulate_engine,owner_data,false)==11);
    skip_last=false;
    fixture(32,true);
    FIELD(uint32_t,ped_data,0x9c)=0x860000;
    static _Alignas(16) uint8_t draw[0x160];
    FIELD(uint8_t *,ped_data,0x28)=draw;
    FIELD(uintptr_t,draw,0x150)=1;
    body_enabled=1;
    for (uint8_t model=1;model<=4;++model) {
        story=true; *ped_data=model; body_rows=0;
        apply_actor_body(owner_data);
        assert(body_rows==((model==1 || model==3) ? 12u : 0u));
        body_rows=0;
        clear_actor_body(owner_data);
        assert(body_rows==((model==1 || model==3) ? 12u : 0u));
    }
    *ped_data=1;
    update_body_actors(true);
    assert(lookups && notifications==1 && body_actors[0].applied);
    clear_actor_body(owner_data);
    assert(!body_actors[0].applied);
    mock_now+=251;
    skip_last=true;
    update_body_actors(true);
    assert(!body_actors[0].applied);
    skip_last=false;
    mock_now+=2100;
    update_body_actors(true);
    assert(body_actors[0].applied);
    FIELD(uintptr_t,draw,0x150)=2;
    remember_body_actor(ped_data);
    assert(!body_actors[0].applied);
    mock_now+=251;
    update_body_actors(true);
    assert(body_actors[0].applied && body_actors[0].render==2);
    unsigned before_restore=notifications;
    fixture(32,true);
    update_body_actors(false);
    assert(!body_actors[0].handle && body_rows==12 && lucia_rows==6 && notifications==before_restore+1);
    fixture(0,false);
    assert(run_body_pass(simulate_engine,owner_data,false)==0 && calls==1);
    puts("Mandy body profile fixtures passed.");
    return 0;
}
