/* Offline fixture for the Valentina body diagnostic item selection. */
#undef NDEBUG
#include <assert.h>
#include <windows.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define VALENTINA_BODY
#define FIELD(t,b,o) (*(t *)((uint8_t *)(b)+(o)))
#define JASON_MODEL 2u
enum { MaxParts=128, ViewBytes=0x2a0, DisplaySlots=16 };
typedef struct { uint8_t *definition,*kit; uint8_t source,pad[7]; uint8_t *geometry,*dependencies; } RenderPart;
static _Alignas(32) uint8_t owner_data[0xc8+ViewBytes],ped_data[256];
static unsigned rig_lines,profile_lines;
static uint8_t *local_ped(void) { return ped_data; }
static uint64_t ped_model(uint8_t *p) { return p ? *p : 0; }
static bool npc_lucia_identity(uint8_t *p,uint8_t *v) { (void)v; return *p==1; }
static bool verified_scene_actor(uint8_t *p,uint8_t *v) { (void)p; (void)v; return false; }
static bool cinematic_camera(void) { return false; }
static void log_line(const char *line)
{
    if (strstr(line,"body.rig")) ++rig_lines;
    if (strstr(line,"body.profile")) ++profile_lines;
    puts(line);
}
static uint8_t *owner_for(uint32_t h) { return h==FIELD(uint32_t,ped_data,0x9c) ? owner_data : NULL; }
#define TITLE(type,rva) ((type)owner_for)
static ULONGLONG mock_now=501;
#define GetTickCount64() mock_now
#include "../body_profile.h"

enum { All=(1u<<BodyItemCount)-1 };
static const uint32_t lucia_kits[]={0x9d40f390,0x22a15897,0xedec524e};
static RenderPart native_groups[(MaxParts+2)/3][3];
static struct { uint32_t definition[32],kit[6]; } storage[MaxParts];
static unsigned donor_seen,lucia_seen;

static bool lookup(uint8_t family,uint32_t kit,RigGroups *out)
{
    (void)family;
    out->groups[2].values[out->groups[2].count++]=kit^0x5a5a5a5a;
    return true;
}
static void simulate_engine(uint8_t *owner)
{
    uint8_t *view=owner+0xc8;
    unsigned count=FIELD(uint32_t,view,0x98);
    for (unsigned i=0;i<count;++i) {
        RenderPart *g=FIELD(RenderPart *,view,0xa0+i/3*8), *part=&g[i%3];
        uint32_t id=FIELD(uint32_t,part->definition,0x50);
        uint32_t values[5]={0};
        RigValues sets[5];
        for (unsigned j=0;j<5;++j) sets[j]=(RigValues){1,0,&values[j]};
        RigGroups out={5,5,sets};
        read_profile_groups(1,id,&out);
        for (unsigned j=0;j<BodyItemCount;++j) if (body_items[j].item==id) donor_seen|=1u<<j;
        for (unsigned j=0;j<3;++j) if (lucia_kits[j]==id) ++lucia_seen;
    }
}
static void fixture(void)
{
    memset(owner_data,0,sizeof(owner_data));
    uint8_t *view=owner_data+0xc8;
    FIELD(uintptr_t,owner_data,8)=(uintptr_t)ped_data;
    FIELD(uint32_t,view,0x8c)=1;
    FIELD(void *,view,0x90)=native_groups;
    FIELD(uint32_t,view,0x98)=8;
    for (unsigned i=0;i<8;++i) {
        RenderPart *g=native_groups[i/3];
        uint32_t id=i<3 ? lucia_kits[i] : i;
        storage[i].kit[0]=storage[i].definition[0x50/4]=id;
        g[i%3]=(RenderPart){.definition=(uint8_t *)storage[i].definition,.kit=(uint8_t *)storage[i].kit};
        FIELD(RenderPart *,view,0xa0+i/3*8)=g;
    }
    donor_seen=lucia_seen=0;
}
int main(void)
{
    native_rig_groups=lookup;
    native_apply_body=native_clear_body=simulate_engine;
    assert(BodyItemCount==4);

    fixture();
    assert(run_body_pass(simulate_engine,owner_data,false)==4);
    assert(donor_seen==All && lucia_seen==0);
    assert(rig_lines==4);

    fixture();
    set_body_selection(1u<<2,false);
    assert(body_wanted()==1);
    assert(run_body_pass(simulate_engine,owner_data,false)==1);
    assert(donor_seen==(1u<<2) && lucia_seen==0);

    fixture();
    set_body_selection(All,true);
    assert(run_body_pass(simulate_engine,owner_data,false)==4);
    assert(donor_seen==All && lucia_seen==3);

    /* Clearing strips every donor item and puts Lucia's presets back. */
    fixture();
    set_body_selection(1u<<0,false);
    run_body_pass(simulate_engine,owner_data,true);
    assert(donor_seen==All && lucia_seen==3);

    unsigned before=rig_lines;
    fixture();
    set_body_selection(All,false);
    run_body_pass(simulate_engine,owner_data,false);
    assert(rig_lines==before);

    /* valentina-body.log: the switch was turned on after Lucia spawned, no
       native wardrobe build followed, and nothing was ever applied. Tracking
       the player from the update loop must be enough to apply the body. */
    static _Alignas(16) uint8_t draw[0x160];
    *ped_data=1;
    FIELD(uint32_t,ped_data,0x9c)=0x860000;
    FIELD(uint8_t *,ped_data,0x28)=draw;
    FIELD(uintptr_t,draw,0x150)=1;
    fixture();
    update_body_actors(true);
    assert(donor_seen==0 && profile_lines==0);
    remember_body_actor(ped_data);
    mock_now+=251;
    update_body_actors(true);
    assert(donor_seen==All && body_actors[0].applied && profile_lines==1);

    /* Calling remember every tick must not undo an applied body. */
    remember_body_actor(ped_data);
    assert(body_actors[0].applied);

    /* A switch rebuilds the tracked actor with the new selection. */
    set_body_selection(1u<<3,false);
    assert(!body_actors[0].applied);
    fixture();
    mock_now+=251;
    update_body_actors(true);
    assert(donor_seen==All && lucia_seen==3 && body_actors[0].applied);

    /* Turning the switch off restores Lucia's wardrobe and forgets the actor. */
    fixture();
    mock_now+=251;
    update_body_actors(false);
    assert(!body_actors[0].handle && lucia_seen==6);

    /* The native wardrobe hooks still work once the switch is back on. */
    body_enabled=1;
    set_body_selection(All,false);
    fixture();
    apply_actor_body(owner_data);
    assert(donor_seen==All && body_actors[0].handle);
    fixture();
    clear_actor_body(owner_data);
    assert(donor_seen==All && lucia_seen==3 && !body_actors[0].applied);
    puts("Valentina body selection fixtures passed.");
    return 0;
}
