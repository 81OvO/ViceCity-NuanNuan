#undef NDEBUG
#include <assert.h>
#define CONFIG_WATCH_TEST
#include "../runtime.c"
#include "config_watch_test.h"

enum { SnapshotMuscleMask=0x3df6, FixtureSlots=LuciaMuscles+2 };
static const uint32_t snapshot_muscle_bits[LuciaMuscles]={
    [1]=0x00000000u,
    [2]=0xbe800000u,
    [4]=0x3d4cccd0u,
    [5]=0x00000000u,
    [6]=0x00000000u,
    [7]=0x00000000u,
    [8]=0xbe19999au,
    [10]=0xbf000000u,
    [11]=0xbf000000u,
    [12]=0x00000000u,
    [13]=0xbe4cccccu,
};
static const uint32_t lucia_handle=0x00460001u;
static uint8_t player[0xa0],model[0x68],owner[0x400],draw[0x158],render[1];
static uint8_t entity[0x200],outer[16],object[0x200],component[0x20],holder[0xd0],store[0xea];
static uint8_t definition[0x34],next_definition[0x34];
static MuscleDof dofs[FixtureSlots],next_dofs[FixtureSlots];
static float first_frame[FixtureSlots],second_frame[FixtureSlots];
static const uint32_t double_handle=0x04460083u;
static _Alignas(16) uint8_t scene_double[0xa0],double_owner[0x400];

static uint8_t *fixture_entity(uint32_t handle)
{
    return handle==lucia_handle || handle==double_handle ? entity : NULL;
}

static uint8_t *fixture_owner(uint32_t handle)
{
    return handle==lucia_handle ? owner : handle==double_handle ? double_owner : NULL;
}

static void load_fixture(void)
{
    const size_t globals[]={0xabc3b18,0x99a9fe8,0xa95df30};
    appearance_game=VirtualAlloc(NULL,0xabd0000,MEM_RESERVE,PAGE_NOACCESS);
    assert(appearance_game);
    for (unsigned i=0;i<ARRAYSIZE(globals);++i) {
        uint8_t *address=appearance_game+globals[i];
        assert(VirtualAlloc(address,1,MEM_COMMIT,PAGE_READWRITE));
        *address=0;
    }
    native_muscle_entity=fixture_entity;
    native_muscle_owner=fixture_owner;
    FIELD(uint8_t *,player,0x20)=model;
    FIELD(uint8_t *,player,0x28)=draw;
    FIELD(uint8_t *,draw,0x150)=render;
    FIELD(uint32_t,player,0x9c)=lucia_handle;
    FIELD(uint64_t,model,0x60)=LUCIA_MODEL;
    FIELD(uintptr_t,owner,8)=(uintptr_t)player;
    FIELD(uint8_t *,entity,0xa0)=outer;
    FIELD(uint8_t *,outer,8)=object;
    FIELD(uint8_t *,object,0xa0)=component;
    FIELD(uint8_t *,component,0x18)=holder;
    FIELD(uint8_t *,holder,0x10)=store;
    FIELD(uint16_t,store,0xe8)=0x0101;
    FIELD(float *,store,0x68)=first_frame;
    FIELD(uint8_t *,store,0x70)=definition;
    FIELD(MuscleDof *,definition,0)=dofs;
    FIELD(uint32_t,definition,0x30)=FixtureSlots;
    for (unsigned i=0;i<LuciaMuscles;++i) {
        dofs[i]=(MuscleDof){.key=lucia_visual_ids[i],.type=muscle_dof_type,.slot=(uint16_t)i};
        first_frame[i]=0.875f;
    }
    dofs[LuciaMuscles]=(MuscleDof){.key=0xfbc18785,.type=muscle_dof_type,.slot=LuciaMuscles};
    dofs[LuciaMuscles+1]=(MuscleDof){.key=0x5a502ae2,.type=muscle_dof_type,.slot=LuciaMuscles+1};
    first_frame[LuciaMuscles]=0.375f;
    first_frame[LuciaMuscles+1]=1.25f;
}

static void update(bool on,ULONGLONG now)
{
    update_lucia_muscle(player,owner,lucia_handle,on,true,now);
}

static void check_breast_shape(void)
{
    enum { DofCount=150, SizeSlot=65, HeightSlot=41, FrameWords=177 };
    static uint8_t shape_definition[3][0x34];
    static MuscleDof shape_dofs[3][DofCount];
    static float frames[3][FrameWords];
    const uint16_t native_muscle_slots[]={169,110,61,176,47,124,103,134,57,0,133,53,33,119};
    const uint32_t unmodified_keys[]={0x47164eb7u,0xf9bc636eu,0xf9dc7b4cu,0xc7717edfu,0x8a7d0c78u,0xfbc18785u};
    const uint16_t unmodified_slots[]={58,173,139,56,115,39};
    const unsigned muscle_mask=SnapshotMuscleMask;
    const unsigned shape_mask=(1u<<BreastSizeLess)|(1u<<BreastHeightLess);
    for (unsigned i=0;i<LuciaMuscles;++i) {
        if (i==9) continue; /* Biceps is absent in Lucia's current definition. */
        shape_dofs[0][i]=(MuscleDof){.key=lucia_visual_ids[i],.type=muscle_dof_type,.slot=native_muscle_slots[i]};
        frames[0][native_muscle_slots[i]]=0.5f;
    }
    shape_dofs[0][BreastSizeLess]=(MuscleDof){.key=0x48f90678u,.type=muscle_dof_type,.slot=SizeSlot};
    shape_dofs[0][BreastHeightLess]=(MuscleDof){.key=0x12b6dd5fu,.type=muscle_dof_type,.slot=HeightSlot};
    frames[0][SizeSlot]=0.15f;
    frames[0][HeightSlot]=0.40f;
    assert(lucia_visual_target(BreastSizeLess,0.06f)==0.f && lucia_visual_target(BreastHeightLess,0.12f)==0.f);
    for (unsigned i=0;i<ARRAYSIZE(unmodified_keys);++i) {
        shape_dofs[0][LuciaVisualControls+i]=(MuscleDof){.key=unmodified_keys[i],.type=muscle_dof_type,.slot=unmodified_slots[i]};
        frames[0][unmodified_slots[i]]=0.25f;
    }
    uint16_t slots[LuciaVisualControls];
    assert(find_lucia_visual_slots(shape_dofs[0],DofCount,slots)==(muscle_mask|shape_mask));
    shape_dofs[0][LuciaVisualControls].slot=SizeSlot;
    assert(find_lucia_visual_slots(shape_dofs[0],DofCount,slots)==(muscle_mask|(1u<<BreastHeightLess)));
    shape_dofs[0][LuciaVisualControls].slot=unmodified_slots[0];
    shape_dofs[0][BreastHeightLess].slot=DofCount;
    assert(find_lucia_visual_slots(shape_dofs[0],DofCount,slots)==(muscle_mask|(1u<<BreastSizeLess)));
    shape_dofs[0][BreastHeightLess].slot=HeightSlot;
    for (unsigned i=0;i<ARRAYSIZE(shape_definition);++i) {
        if (i) memcpy(shape_dofs[i],shape_dofs[0],sizeof(shape_dofs[i]));
        FIELD(MuscleDof *,shape_definition[i],0)=shape_dofs[i];
        FIELD(uint32_t,shape_definition[i],0x30)=DofCount;
    }
    FIELD(float *,store,0x68)=frames[0];
    FIELD(uint8_t *,store,0x70)=shape_definition[0];
    FIELD(uint64_t,model,0x60)=LUCIA_MODEL;
    update(true,3400);
    assert(lucia_muscle_edit.present==(muscle_mask|shape_mask) && lucia_muscle_edit.owned==(muscle_mask|shape_mask));
    assert(frames[0][SizeSlot]==0.f && fabsf(frames[0][HeightSlot]-0.20f)<1e-6f);
    for (unsigned i=0;i<ARRAYSIZE(unmodified_slots);++i) assert(frames[0][unmodified_slots[i]]==0.25f);
    assert(frames[0][169]==0.5f && frames[0][176]==0.5f);
    update(true,3700);
    assert(frames[0][SizeSlot]==0.f && fabsf(frames[0][HeightSlot]-0.20f)<1e-6f);

    /* A wardrobe rebuild can carry the muscle edits and one chest channel
       forward while supplying a new native value for the other channel. */
    memcpy(frames[1],frames[0],sizeof(frames[1]));
    frames[1][HeightSlot]=0.45f;
    FIELD(float *,store,0x68)=frames[1];
    FIELD(uint8_t *,store,0x70)=shape_definition[1];
    update(true,4000);
    assert(frames[1][SizeSlot]==0.f && fabsf(frames[1][HeightSlot]-0.25f)<1e-6f);
    assert(lucia_muscle_edit.owned==(muscle_mask|shape_mask));
    update(false,4010);
    assert(frames[1][SizeSlot]==0.15f && frames[1][HeightSlot]==0.45f && frames[1][110]==0.5f);
    assert(!lucia_muscle_edit.native.ped);

    update(true,4300);
    assert(frames[1][SizeSlot]==0.f);
    frames[1][HeightSlot]=0.10f;
    update(true,4600);
    assert(frames[1][HeightSlot]==0.10f && !(lucia_muscle_edit.owned&(1u<<BreastHeightLess)));
    update(false,4610);
    assert(frames[1][SizeSlot]==0.15f && frames[1][HeightSlot]==0.10f && frames[1][110]==0.5f);
    assert(!lucia_muscle_edit.native.ped);

    /* A fresh wardrobe baseline can clamp to zero. A missing channel is skipped. */
    shape_dofs[2][BreastSizeLess].key=0;
    frames[2][SizeSlot]=0.20f;
    frames[2][HeightSlot]=0.08f;
    FIELD(float *,store,0x68)=frames[2];
    FIELD(uint8_t *,store,0x70)=shape_definition[2];
    update(true,4900);
    assert(frames[2][SizeSlot]==0.20f && frames[2][HeightSlot]==0.f);
    assert(lucia_muscle_edit.present==(muscle_mask|(1u<<BreastHeightLess)));
    FIELD(uint8_t,owner,WardrobeViewOffset+0x288)=1;
    update(false,4910);
    assert(frames[2][HeightSlot]==0.f && lucia_muscle_edit.owned);
    FIELD(uint8_t,owner,WardrobeViewOffset+0x288)=0;
    update(false,5200);
    assert(frames[2][SizeSlot]==0.20f && frames[2][HeightSlot]==0.08f && !lucia_muscle_edit.native.ped);
    update(true,5450);
    assert(frames[2][HeightSlot]==0.f);
    frames[2][HeightSlot]=0.07f;
    update(false,5460);
    assert(frames[2][HeightSlot]==0.07f && !lucia_muscle_edit.native.ped);
}

static void check_leg_shape(void)
{
    enum { DofCap=160, ThighSlot=73, CalfSlot=71, MovedThigh=95, MovedCalf=87, FrameWords=177 };
    static uint8_t leg_definition[3][0x34];
    static MuscleDof leg_dofs[3][DofCap];
    static float frames[3][FrameWords];
    const unsigned counts[]={160,150,160};
    const unsigned more_mask=(1u<<ThighFatMore)|(1u<<CalfFatMore);
    leg_dofs[0][ThighFatMore]=(MuscleDof){.key=0x525a6395u,.type=muscle_dof_type,.slot=ThighSlot};
    leg_dofs[0][CalfFatMore]=(MuscleDof){.key=0x4c92b04au,.type=muscle_dof_type,.slot=CalfSlot};
    leg_dofs[0][5]=(MuscleDof){.key=0x9e37dc2eu,.type=muscle_dof_type,.slot=130};
    leg_dofs[0][6]=(MuscleDof){.key=0x798aa11fu,.type=muscle_dof_type,.slot=108};
    leg_dofs[0][BreastSizeLess]=(MuscleDof){.key=0x48f90678u,.type=muscle_dof_type,.slot=65};
    leg_dofs[0][BreastHeightLess]=(MuscleDof){.key=0x12b6dd5fu,.type=muscle_dof_type,.slot=41};
    leg_dofs[0][LuciaVisualControls]=(MuscleDof){.key=0x6c83d62bu,.type=muscle_dof_type,.slot=105};
    leg_dofs[0][LuciaVisualControls+1]=(MuscleDof){.key=0xa64a2b22u,.type=muscle_dof_type,.slot=144};
    leg_dofs[0][LuciaVisualControls+2]=(MuscleDof){.key=0x5a502ae2u,.type=muscle_dof_type,.slot=40};
    frames[0][ThighSlot]=0.20f;
    frames[0][130]=frames[0][108]=0.5f;
    frames[0][65]=0.15f;
    frames[0][41]=0.40f;
    frames[0][105]=0.03f;
    frames[0][144]=0.04f;
    frames[0][40]=0.55f;
    for (unsigned i=0;i<ARRAYSIZE(leg_definition);++i) {
        if (i) memcpy(leg_dofs[i],leg_dofs[0],sizeof(leg_dofs[i]));
        FIELD(MuscleDof *,leg_definition[i],0)=leg_dofs[i];
        FIELD(uint32_t,leg_definition[i],0x30)=counts[i];
    }
    FIELD(float *,store,0x68)=frames[0];
    FIELD(uint8_t *,store,0x70)=leg_definition[0];
    update(true,5500);
    assert(frames[0][CalfSlot]==0.f && !(lucia_muscle_edit.captured&(1u<<CalfFatMore)));
    assert(!(lucia_muscle_edit.owned&(1u<<CalfFatMore)));
    update(false,5510);
    assert(frames[0][CalfSlot]==0.f);
    frames[0][CalfSlot]=0.20f;
    update(true,5800);
    assert(frames[0][ThighSlot]==0.f && frames[0][CalfSlot]==0.f);
    assert(frames[0][130]==0.f && frames[0][108]==0.f);
    assert(frames[0][65]==0.f && fabsf(frames[0][41]-0.20f)<1e-6f);
    assert(frames[0][105]==0.03f && frames[0][144]==0.04f && frames[0][40]==0.55f);
    assert((lucia_muscle_edit.owned&LuciaLegMask)==more_mask);
    update(true,6100);
    assert(frames[0][ThighSlot]==0.f && frames[0][CalfSlot]==0.f);
    update(false,6110);
    assert(frames[0][ThighSlot]==0.20f && frames[0][CalfSlot]==0.20f);
    update(true,6150);

    /* 160 to 150 descriptors, with one carried channel and one native refresh. */
    memcpy(frames[1],frames[0],sizeof(frames[1]));
    frames[1][CalfSlot]=0.65f;
    FIELD(float *,store,0x68)=frames[1];
    FIELD(uint8_t *,store,0x70)=leg_definition[1];
    update(true,6400);
    assert(frames[1][ThighSlot]==0.f && frames[1][CalfSlot]==0.f);
    update(false,6410);
    assert(frames[1][ThighSlot]==0.20f && frames[1][CalfSlot]==0.65f);
    assert(frames[1][130]==0.5f && frames[1][108]==0.5f && frames[1][65]==0.15f && frames[1][41]==0.40f);

    /* 150 to 160 descriptors, with both leg controls moved to different slots. */
    frames[1][CalfSlot]=0.20f;
    update(true,6700);
    memcpy(frames[2],frames[1],sizeof(frames[2]));
    frames[2][MovedThigh]=frames[1][ThighSlot];
    frames[2][MovedCalf]=frames[1][CalfSlot];
    frames[2][ThighSlot]=0.80f;
    frames[2][CalfSlot]=0.75f;
    leg_dofs[2][ThighFatMore].slot=MovedThigh;
    leg_dofs[2][CalfFatMore].slot=MovedCalf;
    FIELD(float *,store,0x68)=frames[2];
    FIELD(uint8_t *,store,0x70)=leg_definition[2];
    update(true,7000);
    assert(frames[2][MovedThigh]==0.f && frames[2][MovedCalf]==0.f);
    assert(!(lucia_muscle_edit.captured&LuciaLegMask));
    assert(!(lucia_muscle_edit.owned&LuciaLegMask));
    update(false,7010);
    assert(frames[2][MovedThigh]==0.f && frames[2][MovedCalf]==0.f);
    assert(frames[2][ThighSlot]==0.80f && frames[2][CalfSlot]==0.75f);

    /* Later positive values provide new native baselines for the moved slots. */
    update(true,7300);
    frames[2][MovedThigh]=0.30f;
    frames[2][MovedCalf]=0.70f;
    update(true,7600);
    assert(frames[2][MovedThigh]==0.f && frames[2][MovedCalf]==0.f);
    update(false,7610);
    assert(frames[2][MovedThigh]==0.30f && frames[2][MovedCalf]==0.70f);

    update(true,7900);
    frames[2][MovedThigh]=0.07f;
    frames[2][MovedCalf]=0.77f;
    update(false,7910);
    assert(frames[2][MovedThigh]==0.07f && frames[2][MovedCalf]==0.77f);

    leg_dofs[2][LuciaVisualControls+2].slot=MovedThigh;
    leg_dofs[2][CalfFatMore].key=0;
    update(true,8200);
    assert(!(lucia_muscle_edit.present&LuciaLegMask));
    assert(frames[2][MovedThigh]==0.07f && frames[2][MovedCalf]==0.77f);
    update(false,8210);
    assert(!lucia_muscle_edit.native.ped);

    /* A reindexed zero could be carried or newly supplied by the game. */
    leg_dofs[2][LuciaVisualControls+2].slot=40;
    leg_dofs[2][CalfFatMore].key=0x4c92b04au;
    frames[2][MovedCalf]=0.04f;
    update(true,8500);
    assert(frames[2][MovedCalf]==0.f && (lucia_muscle_edit.owned&(1u<<CalfFatMore)));
    memcpy(frames[1],frames[2],sizeof(frames[1]));
    frames[1][ThighSlot]=0.22f;
    frames[1][CalfSlot]=0.f;
    FIELD(float *,store,0x68)=frames[1];
    FIELD(uint8_t *,store,0x70)=leg_definition[1];
    update(true,8800);
    assert(frames[1][CalfSlot]==0.f && !(lucia_muscle_edit.owned&(1u<<CalfFatMore)));
    update(false,8810);
    assert(frames[1][CalfSlot]==0.f && !lucia_muscle_edit.native.ped);

    frames[1][CalfSlot]=-0.05f;
    update(true,9100);
    assert(frames[1][CalfSlot]==-0.05f && !(lucia_muscle_edit.captured&(1u<<CalfFatMore)));
    frames[1][CalfSlot]=NAN;
    update(true,9400);
    assert(isnan(frames[1][CalfSlot]) && !(lucia_muscle_edit.captured&(1u<<CalfFatMore)));
    frames[1][CalfSlot]=1.6f;
    update(true,9700);
    assert(frames[1][CalfSlot]==1.6f && !(lucia_muscle_edit.captured&(1u<<CalfFatMore)));
    frames[1][CalfSlot]=1.5f;
    update(true,10000);
    assert(frames[1][CalfSlot]==0.f && (lucia_muscle_edit.owned&(1u<<CalfFatMore)));
    update(false,10010);
    assert(frames[1][CalfSlot]==1.5f && !lucia_muscle_edit.native.ped);
}

static void check_leg_less_shape(void)
{
    enum {
        ThighMore=73, CalfMore=71, ThighLess=105, CalfLess=144, Other=40,
        NewThighMore=82, NewCalfMore=88, NewThighLess=103, NewCalfLess=149,
        DofCap=160
    };
    static uint8_t leg_definition[2][0x34];
    static MuscleDof leg_dofs[2][DofCap];
    static float frames[2][DofCap];
    const unsigned less_mask=(1u<<ThighFatLess)|(1u<<CalfFatLess);
    leg_dofs[0][0]=(MuscleDof){.key=0x525a6395u,.type=muscle_dof_type,.slot=ThighMore};
    leg_dofs[0][1]=(MuscleDof){.key=0x4c92b04au,.type=muscle_dof_type,.slot=CalfMore};
    leg_dofs[0][2]=(MuscleDof){.key=0x7636ca63u,.type=muscle_dof_type,.slot=ThighLess};
    leg_dofs[0][3]=(MuscleDof){.key=0xb3925c52u,.type=muscle_dof_type,.slot=CalfLess};
    leg_dofs[0][4]=(MuscleDof){.key=0x5a502ae2u,.type=muscle_dof_type,.slot=Other};
    memcpy(leg_dofs[1],leg_dofs[0],sizeof(leg_dofs[1]));
    FIELD(MuscleDof *,leg_definition[0],0)=leg_dofs[0];
    FIELD(uint32_t,leg_definition[0],0x30)=150;
    FIELD(MuscleDof *,leg_definition[1],0)=leg_dofs[1];
    FIELD(uint32_t,leg_definition[1],0x30)=DofCap;
    FIELD(float *,store,0x68)=frames[0];
    FIELD(uint8_t *,store,0x70)=leg_definition[0];

    frames[0][ThighMore]=frames[0][CalfMore]=0.20f;
    frames[0][Other]=0.55f;
    update(true,10500);
    assert(frames[0][ThighMore]==0.f && frames[0][CalfMore]==0.f);
    assert(frames[0][ThighLess]==0.25f && frames[0][CalfLess]==0.25f);
    assert(lucia_muscle_edit.owned==LuciaLegMask);
    update(true,10800);
    assert(frames[0][ThighLess]==0.25f && frames[0][CalfLess]==0.25f);
    update(false,10810);
    assert(frames[0][ThighMore]==0.20f && frames[0][CalfMore]==0.20f);
    assert(frames[0][ThighLess]==0.f && frames[0][CalfLess]==0.f && frames[0][Other]==0.55f);

    frames[0][ThighMore]=0.35f;
    frames[0][ThighLess]=0.06f;
    frames[0][CalfLess]=0.35f;
    update(true,11100);
    assert(frames[0][ThighMore]==0.f && frames[0][ThighLess]==0.25f);
    assert(frames[0][CalfMore]==0.f && frames[0][CalfLess]==0.25f);
    assert((lucia_muscle_edit.owned&less_mask)==less_mask);
    frames[0][CalfLess]=0.30f;
    update(true,11400);
    assert(frames[0][CalfLess]==0.25f && lucia_muscle_edit.restore[CalfFatLess]==0.30f);
    frames[0][CalfLess]=0.07f;
    update(true,11700);
    assert(frames[0][CalfLess]==0.25f && (lucia_muscle_edit.owned&(1u<<CalfFatLess)));
    update(false,11710);
    assert(frames[0][ThighLess]==0.06f && frames[0][CalfLess]==0.07f);

    frames[0][ThighMore]=frames[0][CalfMore]=0.20f;
    frames[0][ThighLess]=frames[0][CalfLess]=0.f;
    update(true,12000);
    assert((lucia_muscle_edit.owned&less_mask)==less_mask);
    frames[0][ThighMore]=NAN;
    frames[0][CalfMore]=1.6f;
    update(true,12300);
    assert(isnan(frames[0][ThighMore]) && frames[0][CalfMore]==1.6f);
    assert(frames[0][ThighLess]==0.f && frames[0][CalfLess]==0.f && !(lucia_muscle_edit.owned&less_mask));
    frames[0][ThighMore]=frames[0][CalfMore]=0.20f;
    update(false,12310);

    /* Relocate both pairs. A missing thigh more releases only the carried
       thigh less. The calf pair is still valid in the new layout. */
    update(true,12600);
    leg_dofs[1][0].key=0;
    leg_dofs[1][0].slot=NewThighMore;
    leg_dofs[1][1].slot=NewCalfMore;
    leg_dofs[1][2].slot=NewThighLess;
    leg_dofs[1][3].slot=NewCalfLess;
    frames[1][NewThighLess]=frames[0][ThighLess];
    frames[1][NewCalfLess]=frames[0][CalfLess];
    frames[1][ThighLess]=0.61f;
    frames[1][CalfLess]=0.62f;
    FIELD(float *,store,0x68)=frames[1];
    FIELD(uint8_t *,store,0x70)=leg_definition[1];
    update(true,12900);
    assert(frames[1][NewThighLess]==0.f && frames[1][NewCalfLess]==0.25f);
    assert((lucia_muscle_edit.owned&less_mask)==(1u<<CalfFatLess));
    update(false,12910);
    assert(frames[1][NewCalfLess]==0.f && frames[1][ThighLess]==0.61f && frames[1][CalfLess]==0.62f);

    leg_dofs[1][0].key=0x525a6395u;
    leg_dofs[1][4].slot=NewCalfMore;
    leg_dofs[1][5]=(MuscleDof){.key=0x7636ca63u,.type=muscle_dof_type,.slot=120};
    frames[1][NewThighMore]=frames[1][NewCalfMore]=0.20f;
    frames[1][NewThighLess]=0.09f;
    frames[1][NewCalfLess]=0.04f;
    update(true,13200);
    assert(frames[1][NewThighMore]==0.f && frames[1][NewThighLess]==0.09f);
    assert(frames[1][NewCalfMore]==0.20f && frames[1][NewCalfLess]==0.04f);
    update(false,13210);

    leg_dofs[1][4].slot=Other;
    leg_dofs[1][5]=(MuscleDof){0};
    frames[1][NewThighLess]=-0.05f;
    frames[1][NewCalfLess]=NAN;
    update(true,13500);
    assert(frames[1][NewThighMore]==0.f && frames[1][NewCalfMore]==0.f);
    assert(frames[1][NewThighLess]==-0.05f && isnan(frames[1][NewCalfLess]));
    assert(!(lucia_muscle_edit.captured&less_mask));
    update(false,13510);
    assert(!lucia_muscle_edit.native.ped);

    /* A native refresh can bring back a nonzero more channel in the same layout. */
    frames[1][NewThighMore]=0.35f;
    frames[1][NewThighLess]=0.f;
    frames[1][NewCalfLess]=0.35f;
    update(true,13800);
    assert(frames[1][NewThighMore]==0.f && frames[1][NewThighLess]==0.25f);
    frames[1][NewThighMore]=0.f;
    update(true,14100);
    assert(frames[1][NewThighLess]==0.25f && (lucia_muscle_edit.owned&(1u<<ThighFatLess)));
    frames[1][NewThighMore]=0.28f;
    update(true,14400);
    assert(frames[1][NewThighMore]==0.f && frames[1][NewThighLess]==0.25f);
    assert(lucia_muscle_edit.owned&(1u<<ThighFatLess));
    update(false,14410);
    assert(frames[1][NewThighMore]==0.28f && frames[1][NewThighLess]==0.f && !lucia_muscle_edit.native.ped);
}

static void check_breast_spacing(void)
{
    enum { Guard=56, Spacing=139, Size=65, Height=41, Other=40, NewGuard=59, NewSpacing=142, DofCap=160 };
    static uint8_t definitions[2][0x34];
    static MuscleDof dofs[2][DofCap];
    static float frames[2][DofCap];
    const unsigned guard_bit=1u<<BreastSpacingLess,spacing_bit=1u<<BreastSpacingMore;
    const MuscleDof guard_dof={.key=0x36c800c8u,.type=muscle_dof_type,.slot=Guard};
    dofs[0][0]=guard_dof;
    dofs[0][1]=(MuscleDof){.key=0xb3e7142fu,.type=muscle_dof_type,.slot=Spacing};
    dofs[0][2]=(MuscleDof){.key=0x48f90678u,.type=muscle_dof_type,.slot=Size};
    dofs[0][3]=(MuscleDof){.key=0x12b6dd5fu,.type=muscle_dof_type,.slot=Height};
    dofs[0][4]=(MuscleDof){.key=0x5a502ae2u,.type=muscle_dof_type,.slot=Other};
    memcpy(dofs[1],dofs[0],sizeof(dofs[1]));
    FIELD(MuscleDof *,definitions[0],0)=dofs[0];
    FIELD(uint32_t,definitions[0],0x30)=150;
    FIELD(MuscleDof *,definitions[1],0)=dofs[1];
    FIELD(uint32_t,definitions[1],0x30)=DofCap;
    FIELD(float *,store,0x68)=frames[0];
    FIELD(uint8_t *,store,0x70)=definitions[0];

    frames[0][Size]=0.15f;
    frames[0][Height]=0.40f;
    frames[0][Other]=0.55f;
    const unsigned spacing_fixture_mask=LuciaBreastMask&~(1u<<BreastSizeMore);
    assert(LuciaLegControls==4 && LuciaBreastControls==4 && !(LuciaLegMask&LuciaBreastMask));
    assert(!(guard_bit&(LuciaBreastMask|LuciaLegMask|LuciaMuscleMask)));
    update(true,14700);
    assert(frames[0][Guard]==0.f && frames[0][Spacing]==0.10f);
    assert(frames[0][Size]==0.f && fabsf(frames[0][Height]-0.20f)<1e-6f && frames[0][Other]==0.55f);
    assert(lucia_muscle_edit.present==(spacing_fixture_mask|guard_bit));
    assert(lucia_muscle_edit.owned==spacing_fixture_mask && !(lucia_muscle_edit.captured&guard_bit));
    assert(apply_lucia_visual_frame(&lucia_muscle_edit,true)==spacing_fixture_mask);
    update(false,14710);
    assert(frames[0][Guard]==0.f && frames[0][Spacing]==0.f && frames[0][Size]==0.15f && frames[0][Height]==0.40f);

    frames[0][Guard]=0.30f;
    frames[0][Spacing]=0.03f;
    update(true,15000);
    assert(frames[0][Guard]==0.30f && frames[0][Spacing]==0.03f && !(lucia_muscle_edit.owned&spacing_bit));
    frames[0][Guard]=0.f;
    frames[0][Spacing]=0.35f;
    update(true,15300);
    assert(frames[0][Spacing]==0.35f && !(lucia_muscle_edit.owned&spacing_bit));
    frames[0][Spacing]=0.02f;
    update(true,15600);
    assert(frames[0][Spacing]==0.10f && (lucia_muscle_edit.owned&spacing_bit));
    frames[0][Guard]=0.22f;
    update(true,15900);
    assert(frames[0][Guard]==0.22f && frames[0][Spacing]==0.02f && !(lucia_muscle_edit.owned&spacing_bit));
    assert(frames[0][Size]==0.f && fabsf(frames[0][Height]-0.20f)<1e-6f);
    update(false,15910);
    assert(frames[0][Guard]==0.22f && frames[0][Spacing]==0.02f);

    frames[0][Guard]=frames[0][Spacing]=0.f;
    dofs[0][0].key=0;
    update(true,16200);
    assert(!(lucia_muscle_edit.present&guard_bit) && frames[0][Spacing]==0.f);
    update(false,16210);
    dofs[0][0]=guard_dof;
    dofs[0][5]=guard_dof;
    dofs[0][5].slot=140;
    update(true,16500);
    assert(!(lucia_muscle_edit.present&guard_bit) && frames[0][Spacing]==0.f);
    update(false,16510);
    dofs[0][5]=(MuscleDof){0};
    dofs[0][4].slot=Guard;
    update(true,16800);
    assert(!(lucia_muscle_edit.present&guard_bit) && frames[0][Spacing]==0.f);
    update(false,16810);
    dofs[0][4].slot=Other;
    frames[0][Guard]=-0.05f;
    update(true,17100);
    assert(frames[0][Guard]==-0.05f && frames[0][Spacing]==0.f);
    frames[0][Guard]=NAN;
    update(true,17400);
    assert(isnan(frames[0][Guard]) && frames[0][Spacing]==0.f && !(lucia_muscle_edit.owned&spacing_bit));
    frames[0][Guard]=0.f;
    frames[0][Spacing]=1.6f;
    update(true,17700);
    assert(frames[0][Spacing]==1.6f && !(lucia_muscle_edit.owned&spacing_bit));
    update(false,17710);

    frames[0][Spacing]=0.f;
    update(true,18000);
    assert(frames[0][Spacing]==0.10f);
    memcpy(frames[1],frames[0],sizeof(frames[1]));
    frames[1][NewGuard]=frames[0][Guard];
    frames[1][NewSpacing]=frames[0][Spacing];
    frames[1][Guard]=0.27f;
    frames[1][Spacing]=0.57f;
    dofs[1][0].slot=NewGuard;
    dofs[1][1].slot=NewSpacing;
    FIELD(float *,store,0x68)=frames[1];
    FIELD(uint8_t *,store,0x70)=definitions[1];
    update(true,18300);
    assert(frames[1][NewGuard]==0.f && frames[1][NewSpacing]==0.10f && (lucia_muscle_edit.owned&spacing_bit));
    update(false,18310);
    assert(frames[1][NewGuard]==0.f && frames[1][NewSpacing]==0.f);
    assert(frames[1][Guard]==0.27f && frames[1][Spacing]==0.57f);
    update(true,18600);
    assert(frames[1][NewSpacing]==0.10f);
    frames[1][NewGuard]=0.21f;
    frames[1][NewSpacing]=0.44f;
    update(false,18610);
    assert(frames[1][NewGuard]==0.21f && frames[1][NewSpacing]==0.44f && !lucia_muscle_edit.native.ped);

    /* The guard only needs to be readable. The active channel also needs
       a writable slot before applying or restoring our value. */
    SYSTEM_INFO system_info;
    GetSystemInfo(&system_info);
    size_t page_size=system_info.dwPageSize;
    assert(page_size>DofCap*sizeof(float));
    uint8_t *pages=VirtualAlloc(NULL,2*page_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(pages);
    uint8_t *next_page=pages+page_size;
    float *frame=(float *)(next_page-Spacing*sizeof(float));
    FIELD(float *,store,0x68)=frame;
    FIELD(uint8_t *,store,0x70)=definitions[0];
    DWORD previous_protection;
    assert(VirtualProtect(pages,page_size,PAGE_NOACCESS,&previous_protection));
    update(true,18621);
    assert(frame[Spacing]==0.f && !(lucia_muscle_edit.owned&spacing_bit));
    update(false,18622);
    assert(VirtualProtect(pages,page_size,PAGE_READONLY,&previous_protection));
    update(true,18630);
    assert(frame[Guard]==0.f && frame[Spacing]==0.10f && (lucia_muscle_edit.owned&spacing_bit));
    update(false,18640);
    assert(frame[Guard]==0.f && frame[Spacing]==0.f);

    assert(VirtualProtect(next_page,page_size,PAGE_READONLY,&previous_protection));
    update(true,18650);
    assert(frame[Guard]==0.f && frame[Spacing]==0.f && !(lucia_muscle_edit.owned&spacing_bit));
    update(false,18660);
    assert(VirtualProtect(next_page,page_size,PAGE_READWRITE,&previous_protection));
    update(true,18670);
    assert(frame[Spacing]==0.10f && (lucia_muscle_edit.owned&spacing_bit));
    assert(VirtualProtect(next_page,page_size,PAGE_READONLY,&previous_protection));
    update(false,18680);
    assert(frame[Spacing]==0.10f && (lucia_muscle_edit.owned&spacing_bit));
    assert(VirtualProtect(next_page,page_size,PAGE_READWRITE,&previous_protection));
    update(false,18930);
    assert(frame[Guard]==0.f && frame[Spacing]==0.f && !lucia_muscle_edit.native.ped);
    assert(VirtualFree(pages,0,MEM_RELEASE));
}

static void check_breast_size_more(void)
{
    enum { More=58, Less=65, Height=41, Other=39, NewMore=57, NewLess=64, DofCap=160 };
    static uint8_t definitions[2][0x34];
    static MuscleDof dofs[2][DofCap];
    static float frames[2][DofCap];
    const unsigned more_bit=1u<<BreastSizeMore,less_bit=1u<<BreastSizeLess;
    const MuscleDof less_dof={.key=0x48f90678u,.type=muscle_dof_type,.slot=Less};
    dofs[0][0]=less_dof;
    dofs[0][1]=(MuscleDof){.key=0x377b0101u,.type=muscle_dof_type,.slot=More};
    dofs[0][2]=(MuscleDof){.key=0x12b6dd5fu,.type=muscle_dof_type,.slot=Height};
    dofs[0][3]=(MuscleDof){.key=0xfbc18785u,.type=muscle_dof_type,.slot=Other};
    memcpy(dofs[1],dofs[0],sizeof(dofs[1]));
    FIELD(MuscleDof *,definitions[0],0)=dofs[0];
    FIELD(uint32_t,definitions[0],0x30)=150;
    FIELD(MuscleDof *,definitions[1],0)=dofs[1];
    FIELD(uint32_t,definitions[1],0x30)=DofCap;
    FIELD(float *,store,0x68)=frames[0];
    FIELD(uint8_t *,store,0x70)=definitions[0];

    frames[0][Less]=0.15f;
    frames[0][Height]=0.40f;
    frames[0][Other]=0.55f;
    update(true,19000);
    assert(frames[0][Less]==0.f && frames[0][More]==0.10f);
    assert(fabsf(frames[0][Height]-0.20f)<1e-6f && frames[0][Other]==0.55f);
    assert(lucia_muscle_edit.owned==(less_bit|more_bit|(1u<<BreastHeightLess)));
    update(true,19300);
    assert(frames[0][Less]==0.f && frames[0][More]==0.10f);
    update(false,19310);
    assert(frames[0][Less]==0.15f && frames[0][More]==0.f && frames[0][Height]==0.40f);

    frames[0][Less]=0.30f;
    update(true,19600);
    assert(fabsf(frames[0][Less]-0.15f)<1e-6f && frames[0][More]==0.f);
    frames[0][Less]=0.f;
    update(true,19900);
    assert(frames[0][More]==0.10f && (lucia_muscle_edit.owned&more_bit));
    frames[0][Less]=0.25f;
    update(true,20200);
    assert(fabsf(frames[0][Less]-0.15f)<1e-6f && frames[0][More]==0.f && !(lucia_muscle_edit.owned&more_bit));
    update(false,20210);
    assert(frames[0][Less]==0.25f && frames[0][More]==0.f);

    frames[0][Less]=0.15f;
    frames[0][More]=0.30f;
    update(true,20500);
    assert(frames[0][Less]==0.f && frames[0][More]==0.30f && !(lucia_muscle_edit.owned&more_bit));
    frames[0][More]=0.03f;
    update(true,20800);
    assert(frames[0][More]==0.10f && (lucia_muscle_edit.owned&more_bit));
    frames[0][More]=0.07f;
    update(false,20810);
    assert(frames[0][Less]==0.15f && frames[0][More]==0.07f);

    frames[0][More]=0.f;
    dofs[0][0].key=0;
    update(true,21100);
    assert(!(lucia_muscle_edit.present&less_bit) && frames[0][More]==0.f);
    update(false,21110);
    dofs[0][0]=less_dof;
    dofs[0][4]=less_dof;
    dofs[0][4].slot=66;
    update(true,21400);
    assert(!(lucia_muscle_edit.present&less_bit) && frames[0][More]==0.f);
    update(false,21410);
    dofs[0][4]=(MuscleDof){0};
    dofs[0][3].slot=Less;
    update(true,21700);
    assert(!(lucia_muscle_edit.present&less_bit) && frames[0][More]==0.f);
    update(false,21710);
    dofs[0][3].slot=Other;
    frames[0][Less]=-0.05f;
    update(true,22000);
    assert(frames[0][Less]==-0.05f && frames[0][More]==0.f);
    frames[0][Less]=NAN;
    update(true,22300);
    assert(isnan(frames[0][Less]) && frames[0][More]==0.f);
    frames[0][Less]=1.6f;
    update(true,22600);
    assert(frames[0][Less]==1.6f && frames[0][More]==0.f && !(lucia_muscle_edit.owned&more_bit));
    update(false,22610);

    frames[0][Less]=0.15f;
    update(true,22900);
    assert(frames[0][More]==0.10f);
    memcpy(frames[1],frames[0],sizeof(frames[1]));
    frames[1][NewLess]=frames[0][Less];
    frames[1][NewMore]=frames[0][More];
    frames[1][Less]=0.61f;
    frames[1][More]=0.62f;
    dofs[1][0].slot=NewLess;
    dofs[1][1].slot=NewMore;
    FIELD(float *,store,0x68)=frames[1];
    FIELD(uint8_t *,store,0x70)=definitions[1];
    update(true,23200);
    assert(frames[1][NewLess]==0.f && frames[1][NewMore]==0.10f && (lucia_muscle_edit.owned&more_bit));
    update(false,23210);
    assert(frames[1][NewMore]==0.f && frames[1][Less]==0.61f && frames[1][More]==0.62f);

    /* Make size less readable but unwritable and keep size more writable. */
    SYSTEM_INFO system_info;
    GetSystemInfo(&system_info);
    size_t page_size=system_info.dwPageSize;
    assert(page_size>DofCap*sizeof(float));
    uint8_t *pages=VirtualAlloc(NULL,2*page_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(pages);
    uint8_t *protected_page=pages+page_size;
    float *frame=(float *)(protected_page-Less*sizeof(float));
    frame[Less]=0.15f;
    FIELD(float *,store,0x68)=frame;
    FIELD(uint8_t *,store,0x70)=definitions[0];
    DWORD previous_protection;
    assert(VirtualProtect(protected_page,page_size,PAGE_READONLY,&previous_protection));
    update(true,23500);
    assert(frame[Less]==0.15f && frame[More]==0.f && !(lucia_muscle_edit.owned&more_bit));
    assert(VirtualProtect(protected_page,page_size,PAGE_READWRITE,&previous_protection));
    update(true,23800);
    assert(frame[Less]==0.f && frame[More]==0.10f && (lucia_muscle_edit.owned&more_bit));
    frame[Less]=0.15f;
    assert(VirtualProtect(protected_page,page_size,PAGE_READONLY,&previous_protection));
    update(true,24100);
    assert(frame[Less]==0.15f && frame[More]==0.f && !(lucia_muscle_edit.owned&more_bit));
    update(false,24110);
    assert(!lucia_muscle_edit.native.ped && VirtualFree(pages,0,MEM_RELEASE));
}

static void check_muscle_lock_wardrobe(void)
{
    enum { Belly=110, Buttocks=47, Thighs=124, Neck=119, MovedBelly=112, MovedButtocks=59, MovedThighs=130, DofCap=160 };
    static uint8_t layouts[2][0x34];
    static MuscleDof descriptors[2][DofCap];
    static float frames[2][DofCap];
    descriptors[0][0]=(MuscleDof){.key=0x860a629au,.type=muscle_dof_type,.slot=Belly};
    descriptors[0][1]=(MuscleDof){.key=0x2267feebu,.type=muscle_dof_type,.slot=Buttocks};
    descriptors[0][2]=(MuscleDof){.key=0x9e37dc2eu,.type=muscle_dof_type,.slot=Thighs};
    descriptors[0][3]=(MuscleDof){.key=0x97d111cfu,.type=muscle_dof_type,.slot=Neck};
    memcpy(descriptors[1],descriptors[0],sizeof(descriptors[1]));
    descriptors[1][0].slot=MovedBelly;
    descriptors[1][1].slot=MovedButtocks;
    descriptors[1][2].slot=MovedThighs;
    FIELD(MuscleDof *,layouts[0],0)=descriptors[0];
    FIELD(uint32_t,layouts[0],0x30)=150;
    FIELD(MuscleDof *,layouts[1],0)=descriptors[1];
    FIELD(uint32_t,layouts[1],0x30)=DofCap;
    FIELD(float *,store,0x68)=frames[0];
    FIELD(uint8_t *,store,0x70)=layouts[0];
    frames[0][Belly]=0.5f;
    frames[0][Buttocks]=0.55f;
    frames[0][Thighs]=0.7f;
    frames[0][Neck]=0.3f;
    update(true,24500);
    assert(frames[0][Belly]==0.f && frames[0][Buttocks]==0.050000012f && frames[0][Thighs]==0.f && frames[0][Neck]==-0.19999999f);
    frames[0][Buttocks]=0.82f;
    update(true,24800);
    assert(frames[0][Buttocks]==0.050000012f);

    /* Some values carried into the new layout, while the title refreshed another. */
    frames[1][MovedBelly]=frames[0][Belly];
    frames[1][MovedButtocks]=frames[0][Buttocks];
    frames[1][MovedThighs]=0.65f;
    frames[1][Neck]=frames[0][Neck];
    frames[1][Belly]=0.71f;
    frames[1][Buttocks]=0.72f;
    frames[1][Thighs]=0.73f;
    FIELD(float *,store,0x68)=frames[1];
    FIELD(uint8_t *,store,0x70)=layouts[1];
    update(true,25100);
    assert(frames[1][MovedBelly]==0.f && frames[1][MovedButtocks]==0.050000012f && frames[1][MovedThighs]==0.f);
    update(false,25110);
    assert(frames[1][MovedBelly]==0.f && frames[1][MovedButtocks]==0.82f && frames[1][MovedThighs]==0.65f && frames[1][Neck]==0.3f);
    assert(frames[1][Belly]==0.71f && frames[1][Buttocks]==0.72f && frames[1][Thighs]==0.73f);

    /* Return to the earlier layout with new native values. Reselect while
       the appearance is dormant and let the next ready frame resume. */
    FIELD(float *,store,0x68)=frames[0];
    FIELD(uint8_t *,store,0x70)=layouts[0];
    frames[0][Belly]=0.35f;
    frames[0][Buttocks]=0.49f;
    frames[0][Thighs]=0.95f;
    frames[0][Neck]=-0.1f;
    update(true,25400);
    assert(frames[0][Belly]==0.f && frames[0][Buttocks]==0.050000012f && frames[0][Thighs]==0.f && frames[0][Neck]==-0.19999999f);
    FIELD(uint8_t,owner,WardrobeViewOffset+0x288)=1;
    frames[0][Thighs]=1.05f;
    update(false,25410);
    update(true,25420);
    assert(frames[0][Thighs]==1.05f && lucia_muscle_edit.native.ped);
    FIELD(uint8_t,owner,WardrobeViewOffset+0x288)=0;
    update(true,25700);
    assert(frames[0][Thighs]==0.f);
    update(false,25710);
    assert(frames[0][Belly]==0.35f && frames[0][Buttocks]==0.49f && frames[0][Thighs]==1.05f && frames[0][Neck]==-0.1f);
}

static void check_muscle_lock_read_only(void)
{
    SYSTEM_INFO system_info;
    GetSystemInfo(&system_info);
    size_t page_size=system_info.dwPageSize;
    assert(page_size>FixtureSlots*sizeof(float));
    float *frame=VirtualAlloc(NULL,page_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(frame);
    for (unsigned i=0;i<LuciaMuscles;++i) memcpy(&frame[i],&snapshot_muscle_bits[i],sizeof(frame[i]));
    frame[1]=0.75f;
    FIELD(float *,store,0x68)=frame;
    FIELD(uint8_t *,store,0x70)=definition;
    const unsigned belly=1u<<1;
    DWORD previous_protection;

    assert(VirtualProtect(frame,page_size,PAGE_READONLY,&previous_protection));
    update(true,26000);
    assert(frame[1]==0.75f && !(lucia_muscle_edit.owned&belly));
    update(false,26010);
    assert(!lucia_muscle_edit.native.ped);

    assert(VirtualProtect(frame,page_size,PAGE_READWRITE,&previous_protection));
    update(true,26300);
    assert(frame[1]==0.f && (lucia_muscle_edit.owned&belly));
    assert(VirtualProtect(frame,page_size,PAGE_READONLY,&previous_protection));
    update(false,26310);
    assert(frame[1]==0.f && (lucia_muscle_edit.owned&belly));
    assert(VirtualProtect(frame,page_size,PAGE_READWRITE,&previous_protection));
    update(false,26600);
    assert(frame[1]==0.75f && !lucia_muscle_edit.native.ped);

    update(true,26900);
    assert(frame[1]==0.f && (lucia_muscle_edit.owned&belly));
    frame[1]=0.90f;
    assert(VirtualProtect(frame,page_size,PAGE_READONLY,&previous_protection));
    update(true,27200);
    assert(frame[1]==0.90f && !(lucia_muscle_edit.owned&belly));
    assert(VirtualProtect(frame,page_size,PAGE_READWRITE,&previous_protection));
    frame[1]=0.f;
    update(false,27210);
    assert(frame[1]==0.f && !lucia_muscle_edit.native.ped);

    frame[1]=0.4f;
    update(true,27500);
    assert(frame[1]==0.f && (lucia_muscle_edit.owned&belly));
    update(false,27510);
    assert(frame[1]==0.4f && !lucia_muscle_edit.native.ped && VirtualFree(frame,0,MEM_RELEASE));
}

static void write_shape_fixture_file(const wchar_t *path,const char *text,DWORD size)
{
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    DWORD written;
    assert(file!=INVALID_HANDLE_VALUE && WriteFile(file,text,size,&written,NULL) && written==size);
    assert(CloseHandle(file));
}

static void check_shape_config_protocol(void)
{
    static const char sample[]="PRICE1 -25 -25 10 10 20 0 -25 5 0 0 0 -15 -50 -50 0 -20\r\n";
    static const char defaults[]="PRICE1 x x x x x x x x x x x x x x x x";
    static const char disabled[]="PRICE2 0 x x x x x x x x x x x x x x x x";
    static const char enabled[]="PRICE2 1 x x x x x x x x x x x x x x x x";
    static const char invalid_switch[]="PRICE2 2 x x x x x x x x x x x x x x x x";
    const int16_t expected[]={-25,-25,10,10,20,0,-25,5,0,0,0,-15,-50,-50,0,-20};
    ShapeConfig cfg={0};
    assert(parse_lucia_shape_config(sample,sizeof(sample)-1,&cfg));
    assert(cfg.specified==(1u<<ShapeFieldCount)-1 && !memcmp(cfg.weight,expected,sizeof(expected)) && !cfg.muscle_disabled);
    assert(parse_lucia_shape_config(defaults,sizeof(defaults)-1,&cfg) && !cfg.specified);
    assert(parse_lucia_shape_config(disabled,sizeof(disabled)-1,&cfg) && !cfg.specified && cfg.muscle_disabled);
    assert(!parse_lucia_shape_config(invalid_switch,sizeof(invalid_switch)-1,&cfg) && cfg.muscle_disabled);
    assert(parse_lucia_shape_config(enabled,sizeof(enabled)-1,&cfg) && !cfg.specified && !cfg.muscle_disabled);

    for (unsigned field=0;field<ShapeFieldCount;++field) {
        int low=field<ShapeHeight ? -100 : -50;
        int high=field==ShapeHeight ? 50 : 150;
        const int boundaries[]={low,high,low-1,high+1};
        for (unsigned b=0;b<ARRAYSIZE(boundaries);++b) {
            char text[128]="PRICE1";
            size_t used=6;
            for (unsigned i=0;i<ShapeFieldCount;++i) {
                int n=i==field ? snprintf(text+used,sizeof(text)-used," %d",boundaries[b]) :
                    snprintf(text+used,sizeof(text)-used," x");
                assert(n>0 && (size_t)n<sizeof(text)-used);
                used+=(size_t)n;
            }
            bool valid=parse_lucia_shape_config(text,used,&cfg);
            assert(valid==(b<2));
            if (valid) assert(cfg.specified==(1u<<field) && cfg.weight[field]==boundaries[b]);
        }
    }
    assert(!parse_lucia_shape_config(sample,18,&cfg));
    assert(!parse_lucia_shape_config(sample,sizeof(sample),&cfg));
    static const char bad_bom[]="\xef\xbb\xbf" "PRICE1 x x x x x x x x x x x x x x x x";
    static const char bad_tab[]="PRICE1\tx x x x x x x x x x x x x x x x";
    static const char bad_overflow[]="PRICE1 214748364700 x x x x x x x x x x x x x x x";
    static const char bad_extra[]="PRICE1 x x x x x x x x x x x x x x x x 0";
    assert(!parse_lucia_shape_config(bad_bom,sizeof(bad_bom)-1,&cfg));
    assert(!parse_lucia_shape_config(bad_tab,sizeof(bad_tab)-1,&cfg));
    assert(!parse_lucia_shape_config(bad_overflow,sizeof(bad_overflow)-1,&cfg));
    assert(!parse_lucia_shape_config(bad_extra,sizeof(bad_extra)-1,&cfg));

    wchar_t directory[PATH_CAPACITY],path[PATH_CAPACITY];
    DWORD length=GetTempPathW(ARRAYSIZE(directory),directory);
    assert(length && length<ARRAYSIZE(directory));
    assert(GetTempFileNameW(directory,L"prs",0,path));
    assert(wcslen(path)<ARRAYSIZE(lucia_shape_config_path));
    wcscpy(lucia_shape_config_path,path);
    write_shape_fixture_file(path,sample,sizeof(sample)-1);
    poll_lucia_shape_config(28000);
    for(unsigned i=0;i<10000;++i) poll_lucia_shape_config(28000+i*500);
    assert(config_watch.file[ShapeFile].attempts==1);
    assert(lucia_shape_requested.specified==(1u<<ShapeFieldCount)-1 &&
           !memcmp(lucia_shape_requested.weight,expected,sizeof(expected)));
    write_shape_fixture_file(path,bad_extra,sizeof(bad_extra)-1);
    deliver_change(ShapeFile,path,28500);
    poll_lucia_shape_config(28500);
    assert(lucia_shape_requested.specified==(1u<<ShapeFieldCount)-1);
    char oversized[256];
    memset(oversized,' ',sizeof(oversized));
    memcpy(oversized,defaults,sizeof(defaults)-1);
    write_shape_fixture_file(path,oversized,sizeof(oversized));
    deliver_change(ShapeFile,path,29000);
    poll_lucia_shape_config(29000);
    assert(lucia_shape_requested.specified==(1u<<ShapeFieldCount)-1);
    write_shape_fixture_file(path,defaults,sizeof(defaults)-1);
    HANDLE writer=CreateFileW(path,GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(writer!=INVALID_HANDLE_VALUE);
    deliver_change(ShapeFile,path,29500);
    poll_lucia_shape_config(29500);
    for (unsigned i=1;i<=160;++i) poll_lucia_shape_config(29500+i*100);
    assert(config_watch.file[ShapeFile].attempts>=8 && config_watch.file[ShapeFile].attempts<=10);
    assert(lucia_shape_requested.specified==(1u<<ShapeFieldCount)-1 && CloseHandle(writer));
    poll_lucia_shape_config(56000);
    assert(!lucia_shape_requested.specified);
    puts("shape: startup 1, 10000 idle ticks 0 extra reads, 16s exclusive lock recovered without a second write");
    write_shape_fixture_file(path,sample,sizeof(sample)-1);
    deliver_change(ShapeFile,path,56500);
    poll_lucia_shape_config(56500);
    assert(lucia_shape_requested.specified==(1u<<ShapeFieldCount)-1);
    assert(DeleteFileW(path));
    deliver_change(ShapeFile,path,57000);
    poll_lucia_shape_config(57000);
    assert(!lucia_shape_requested.specified);
    write_shape_fixture_file(path,disabled,sizeof(disabled)-1);
    deliver_change(ShapeFile,path,57500);
    poll_lucia_shape_config(57500);
    assert(lucia_shape_requested.muscle_disabled);
    assert(DeleteFileW(path));
    deliver_change(ShapeFile,path,58000);
    poll_lucia_shape_config(58000);
    assert(!lucia_shape_requested.specified && !lucia_shape_requested.muscle_disabled);
    close_test_watch();
    lucia_shape_config_path[0]=L'\0';
}

static void request_shape_fixture(const char *text)
{
    assert(parse_lucia_shape_config(text,strlen(text),&lucia_shape_requested));
}

static void check_configured_appearance(void)
{
    enum {
        ThighMore=73, ThighLess=105, CalfMore=71, CalfLess=144, SizeMore=58, SizeLess=65,
        SpacingMore=139, SpacingLess=56, Height=41, Belly=110, ThighMuscle=124,
        NewSizeMore=61, NewSizeLess=69, DofCap=160
    };
    static uint8_t defs[2][0x34];
    static MuscleDof channels[2][DofCap];
    static float frames[2][DofCap];
    const uint32_t keys[]={0x525a6395u,0x7636ca63u,0x4c92b04au,0xb3925c52u,0x377b0101u,0x48f90678u,
        0xb3e7142fu,0x36c800c8u,0x12b6dd5fu,0x860a629au,0x9e37dc2eu};
    const uint16_t positions[]={ThighMore,ThighLess,CalfMore,CalfLess,SizeMore,SizeLess,
        SpacingMore,SpacingLess,Height,Belly,ThighMuscle};
    const float native[]={0.20f,0.04f,0.20f,0.06f,0.01f,0.15f,0.06f,0.02f,0.40f,0.70f,0.55f};
    for (unsigned i=0;i<ARRAYSIZE(keys);++i) {
        channels[0][i]=(MuscleDof){.key=keys[i],.type=muscle_dof_type,.slot=positions[i]};
        frames[0][positions[i]]=native[i];
    }
    memcpy(channels[1],channels[0],sizeof(channels[1]));
    channels[1][4].slot=NewSizeMore;
    channels[1][5].slot=NewSizeLess;
    FIELD(MuscleDof *,defs[0],0)=channels[0];
    FIELD(uint32_t,defs[0],0x30)=150;
    FIELD(MuscleDof *,defs[1],0)=channels[1];
    FIELD(uint32_t,defs[1],0x30)=DofCap;
    FIELD(float *,store,0x68)=frames[0];
    FIELD(uint8_t *,store,0x70)=defs[0];

    request_shape_fixture("PRICE1 -25 15 10 10 20 5 x x x x x x x x x x");
    update(true,31300);
    assert(frames[0][ThighMore]==0.f && frames[0][ThighLess]==0.25f);
    assert(frames[0][CalfMore]==0.15f && frames[0][CalfLess]==0.f);
    assert(frames[0][SizeMore]==0.10f && frames[0][SizeLess]==0.f);
    assert(frames[0][SpacingMore]==0.10f && frames[0][SpacingLess]==0.f);
    assert(fabsf(frames[0][Height]-0.20f)<1e-6f && frames[0][Belly]==0.05f && frames[0][ThighMuscle]==0.f);
    update(true,31600);
    assert(frames[0][ThighLess]==0.25f && frames[0][SpacingMore]==0.10f);

    request_shape_fixture("PRICE1 30 -20 -10 -15 -10 35 x x x x x x x x x x");
    update(true,31900);
    assert(frames[0][ThighMore]==0.30f && frames[0][ThighLess]==0.f);
    assert(frames[0][CalfMore]==0.f && frames[0][CalfLess]==0.20f);
    assert(frames[0][SizeMore]==0.f && frames[0][SizeLess]==0.10f);
    assert(frames[0][SpacingMore]==0.f && frames[0][SpacingLess]==0.15f);
    assert(fabsf(frames[0][Height]-0.50f)<1e-6f && frames[0][Belly]==0.35f);
    assert(lucia_muscle_edit.restore[ThighFatMore]==0.20f && lucia_muscle_edit.restore[ThighFatLess]==0.04f);
    assert(lucia_muscle_edit.restore[CalfFatMore]==0.20f && lucia_muscle_edit.restore[CalfFatLess]==0.06f);

    memcpy(frames[1],frames[0],sizeof(frames[1]));
    frames[1][NewSizeMore]=frames[0][SizeMore];
    frames[1][NewSizeLess]=frames[0][SizeLess];
    frames[1][SizeMore]=0.61f;
    frames[1][SizeLess]=0.62f;
    FIELD(float *,store,0x68)=frames[1];
    FIELD(uint8_t *,store,0x70)=defs[1];
    update(true,32200);
    assert(frames[1][NewSizeMore]==0.f && frames[1][NewSizeLess]==0.10f);
    assert(frames[1][SizeMore]==0.61f && frames[1][SizeLess]==0.62f);

    request_shape_fixture("PRICE1 0 x x x 0 x x x x x x x x x x x");
    update(true,32500);
    assert(frames[1][ThighMore]==0.f && frames[1][ThighLess]==0.f);
    assert(frames[1][CalfMore]==0.f && frames[1][CalfLess]==0.25f);
    assert(frames[1][NewSizeMore]==0.10f && frames[1][NewSizeLess]==0.f);
    assert(frames[1][SpacingMore]==0.06f && frames[1][SpacingLess]==0.02f);
    assert(frames[1][Height]==0.40f && frames[1][Belly]==0.f && frames[1][ThighMuscle]==0.f);
    update(false,32510);
    assert(frames[1][ThighMore]==0.20f && frames[1][ThighLess]==0.04f);
    assert(frames[1][CalfMore]==0.20f && frames[1][CalfLess]==0.06f);
    assert(frames[1][NewSizeMore]==0.f && frames[1][NewSizeLess]==0.15f && frames[1][Height]==0.40f);
    assert(frames[1][Belly]==0.70f && frames[1][ThighMuscle]==0.55f);

    request_shape_fixture("PRICE1 x x x x x x x x x x x x x x x x");
    update(true,32800);
    assert(!lucia_shape_active.specified);
    assert(frames[1][ThighMore]==0.f && frames[1][ThighLess]==0.25f);
    assert(frames[1][CalfMore]==0.f && frames[1][CalfLess]==0.25f);
    assert(frames[1][NewSizeMore]==0.10f && frames[1][NewSizeLess]==0.f);
    assert(frames[1][SpacingMore]==0.06f && frames[1][SpacingLess]==0.02f);
    assert(fabsf(frames[1][Height]-0.20f)<1e-6f && frames[1][Belly]==0.f);
    update(false,32810);
    assert(!lucia_muscle_edit.native.ped);
}

static void check_configured_pair_protection(void)
{
    enum { More=58, Less=65, Count=80 };
    static uint8_t def[0x34];
    static MuscleDof channels[Count];
    channels[0]=(MuscleDof){.key=0x377b0101u,.type=muscle_dof_type,.slot=More};
    channels[1]=(MuscleDof){.key=0x48f90678u,.type=muscle_dof_type,.slot=Less};
    FIELD(MuscleDof *,def,0)=channels;
    FIELD(uint32_t,def,0x30)=Count;
    SYSTEM_INFO system_info;
    GetSystemInfo(&system_info);
    size_t page_size=system_info.dwPageSize;
    assert(page_size>Count*sizeof(float));
    uint8_t *pages=VirtualAlloc(NULL,2*page_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(pages);
    uint8_t *next_page=pages+page_size;
    float *frame=(float *)(next_page-Less*sizeof(float));
    frame[Less]=0.15f;
    FIELD(float *,store,0x68)=frame;
    FIELD(uint8_t *,store,0x70)=def;
    DWORD old_protection;
    request_shape_fixture("PRICE1 x x 10 x x x x x x x x x x x x x");
    assert(VirtualProtect(next_page,page_size,PAGE_READONLY,&old_protection));
    update(true,33100);
    assert(frame[More]==0.f && frame[Less]==0.15f && !lucia_muscle_edit.owned);
    assert(VirtualProtect(next_page,page_size,PAGE_READWRITE,&old_protection));
    update(true,33400);
    assert(frame[More]==0.10f && frame[Less]==0.f);

    request_shape_fixture("PRICE1 x x -20 x x x x x x x x x x x x x");
    assert(VirtualProtect(pages,page_size,PAGE_READONLY,&old_protection));
    update(true,33700);
    assert(frame[More]==0.10f && frame[Less]==0.f && lucia_shape_active.weight[ShapeSize]==10);
    assert(VirtualProtect(pages,page_size,PAGE_READWRITE,&old_protection));
    update(true,34000);
    assert(frame[More]==0.f && frame[Less]==0.20f && lucia_shape_active.weight[ShapeSize]==-20);
    update(false,34010);
    assert(frame[More]==0.f && frame[Less]==0.15f);

    request_shape_fixture("PRICE1 x x 10 x x x x x x x x x x x x x");
    assert(VirtualProtect(pages,page_size,PAGE_READONLY,&old_protection));
    update(true,34300);
    assert(frame[More]==0.f && frame[Less]==0.15f && !lucia_muscle_edit.owned);
    update(false,34310);
    assert(VirtualProtect(pages,page_size,PAGE_READWRITE,&old_protection));
    frame[More]=0.12f;
    assert(VirtualProtect(pages,page_size,PAGE_READONLY,&old_protection));
    update(true,34600);
    assert(frame[More]==0.12f && frame[Less]==0.f && lucia_muscle_edit.owned==(1u<<BreastSizeLess));
    update(false,34610);
    assert(frame[More]==0.12f && frame[Less]==0.15f && !lucia_muscle_edit.native.ped);

    assert(VirtualProtect(pages,page_size,PAGE_READWRITE,&old_protection));
    channels[0].key=0;
    update(true,34900);
    assert(frame[More]==0.12f && frame[Less]==0.15f && !lucia_muscle_edit.owned);
    update(false,34910);
    channels[0].key=0x377b0101u;
    channels[2]=(MuscleDof){.key=0x5a502ae2u,.type=muscle_dof_type,.slot=Less};
    update(true,35200);
    assert(frame[More]==0.12f && frame[Less]==0.15f && !lucia_muscle_edit.owned);
    update(false,35210);
    channels[2]=(MuscleDof){0};
    frame[Less]=NAN;
    update(true,35500);
    assert(frame[More]==0.12f && isnan(frame[Less]) && !lucia_muscle_edit.owned);
    update(false,35510);
    assert(VirtualFree(pages,0,MEM_RELEASE));
}

static void check_live_muscle_switch(void)
{
    enum { More=58, Less=65, Height=41, Belly=110, Count=120 };
    static uint8_t def[0x34];
    static MuscleDof channels[Count];
    channels[0]=(MuscleDof){.key=0x377b0101u,.type=muscle_dof_type,.slot=More};
    channels[1]=(MuscleDof){.key=0x48f90678u,.type=muscle_dof_type,.slot=Less};
    channels[2]=(MuscleDof){.key=0x12b6dd5fu,.type=muscle_dof_type,.slot=Height};
    channels[3]=(MuscleDof){.key=0x860a629au,.type=muscle_dof_type,.slot=Belly};
    FIELD(MuscleDof *,def,0)=channels;
    FIELD(uint32_t,def,0x30)=Count;
    SYSTEM_INFO system_info;
    GetSystemInfo(&system_info);
    size_t page_size=system_info.dwPageSize;
    assert(page_size>Count*sizeof(float));
    uint8_t *pages=VirtualAlloc(NULL,2*page_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(pages);
    uint8_t *muscle_page=pages+page_size;
    float *frame=(float *)(muscle_page-Belly*sizeof(float));
    frame[Less]=0.15f;
    frame[Height]=0.40f;
    frame[Belly]=0.60f;
    FIELD(float *,store,0x68)=frame;
    FIELD(uint8_t *,store,0x70)=def;
    request_shape_fixture("PRICE1 x x 10 x 20 0 x x x x x x x x x x");
    update(true,35800);
    assert(frame[More]==0.10f && frame[Less]==0.f && frame[Belly]==0.f);
    DWORD old_protection;
    assert(VirtualProtect(muscle_page,page_size,PAGE_READONLY,&old_protection));
    request_shape_fixture("PRICE2 0 x x 10 x 20 0 x x x x x x x x x x");
    update(true,36100);
    LONG reply[ShapeSnapshotWords];
    capture_shape_snapshot(player,owner,lucia_handle,true,reply);
    assert(reply[ShapeSnapshotResult]==ShapeSnapshotConfigWaiting && !reply[ShapeSnapshotFixed] &&
           reply[ShapeSnapshotFirst+ShapeBelly]==INT32_MIN && (lucia_muscle_edit.owned&(1u<<1)));

    assert(VirtualProtect(muscle_page,page_size,PAGE_READWRITE,&old_protection));
    assert(VirtualProtect(pages,page_size,PAGE_READONLY,&old_protection));
    update(true,36400);
    assert(frame[Belly]==0.60f && frame[More]==0.10f && frame[Less]==0.f);
    assert(lucia_shape_active.muscle_disabled && !(lucia_muscle_edit.owned&LuciaMuscleMask));
    frame[Belly]=0.85f;
    update(true,36700);
    assert(frame[Belly]==0.85f && frame[More]==0.10f);
    capture_shape_snapshot(player,owner,lucia_handle,true,reply);
    assert(reply[ShapeSnapshotResult]==ShapeSnapshotReady && !reply[ShapeSnapshotFixed] &&
           reply[ShapeSnapshotFirst+ShapeBelly]==85 && reply[ShapeSnapshotFirst+ShapeSize]==10 &&
           reply[ShapeSnapshotFirst+ShapeHeight]==20 && reply[ShapeSnapshotHeightRaw]==20);
    request_shape_fixture("PRICE2 1 x x 10 x 20 0 x x x x x x x x x x");
    update(true,37000);
    assert(frame[Belly]==0.f && frame[More]==0.10f && !lucia_shape_active.muscle_disabled);
    assert(VirtualProtect(pages,page_size,PAGE_READWRITE,&old_protection));
    update(false,37010);
    assert(frame[Belly]==0.85f && frame[More]==0.f && frame[Less]==0.15f && frame[Height]==0.40f);
    assert(!lucia_muscle_edit.native.ped && VirtualFree(pages,0,MEM_RELEASE));
}

static HANDLE create_snapshot_fixture_mapping(DWORD pid,volatile LONG **words)
{
    wchar_t name[64];
    assert(swprintf(name,ARRAYSIZE(name),L"Local\\NuanNuanShapeV2_%lu",(unsigned long)pid)>0);
    HANDLE handle=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,128,name);
    assert(handle && GetLastError()!=ERROR_ALREADY_EXISTS);
    *words=MapViewOfFile(handle,FILE_MAP_READ|FILE_MAP_WRITE,0,0,128);
    assert(*words);
    return handle;
}

static void close_snapshot_fixture_mapping(HANDLE handle,volatile LONG *words)
{
    assert(UnmapViewOfFile((const void *)words) && CloseHandle(handle));
}

static int await_shape_ipc_reply(DWORD pid)
{
    /* Test-client fields are deliberately indexed per the wire protocol. */
    volatile LONG *words;
    HANDLE mapping=create_snapshot_fixture_mapping(pid,&words);
    words[0]=0x32524350;
    words[2]=(LONG)pid;
    words[31]=991;
    InterlockedExchange(words+1,1);
    ULONGLONG end=GetTickCount64()+5000;
    while (InterlockedCompareExchange(words+1,2,2)!=2 && GetTickCount64()<end) Sleep(5);
    assert(words[1]==2 && words[3]==0 && words[4]==1 && words[5]==23 && words[6]==-25);
    assert(words[7]==INT32_MIN && words[8]==INT32_MIN && words[9]==INT32_MIN && words[10]==70);
    assert(words[21]==34 && words[22]==(LONG)lucia_handle && words[31]==991);
    close_snapshot_fixture_mapping(mapping,words);
    return 0;
}

static unsigned snapshot_entity_reads;

static uint8_t *snapshot_entity_changing_frame(uint32_t handle)
{
    if (++snapshot_entity_reads==2) FIELD(uint16_t,store,0xe8)=0x0001;
    return fixture_entity(handle);
}

static void check_requested_shape_snapshot(void)
{
    enum { Count=150, ThighMore=73, ThighLess=105, CalfMore=71, CalfLess=144,
        SizeMore=58, SizeLess=65, SpacingMore=139, SpacingLess=56, Height=41, Belly=110 };
    static uint8_t def[0x34];
    static MuscleDof channels[Count];
    static float frame[Count];
    const uint32_t keys[]={0x525a6395u,0x7636ca63u,0x4c92b04au,0xb3925c52u,0x377b0101u,
        0x48f90678u,0xb3e7142fu,0x36c800c8u,0x12b6dd5fu,0x860a629au};
    const uint16_t positions[]={ThighMore,ThighLess,CalfMore,CalfLess,SizeMore,SizeLess,SpacingMore,SpacingLess,Height,Belly};
    for (unsigned i=0;i<ARRAYSIZE(keys);++i)
        channels[i]=(MuscleDof){.key=keys[i],.type=muscle_dof_type,.slot=positions[i]};
    frame[ThighMore]=0.23f;
    frame[CalfLess]=0.25f;
    frame[SizeMore]=0.12f;
    frame[SizeLess]=0.03f;
    frame[SpacingLess]=1.2f;
    frame[Height]=0.34f;
    frame[Belly]=0.70f;
    FIELD(MuscleDof *,def,0)=channels;
    FIELD(uint32_t,def,0x30)=Count;
    FIELD(float *,store,0x68)=frame;
    FIELD(uint8_t *,store,0x70)=def;

    LONG snapshot[ShapeSnapshotWords];
    native_muscle_entity=snapshot_entity_changing_frame;
    capture_shape_snapshot(player,owner,lucia_handle,true,snapshot);
    assert(snapshot_entity_reads==2 && snapshot[ShapeSnapshotResult]==ShapeSnapshotActorWaiting &&
           snapshot[ShapeSnapshotFirst]==INT32_MIN && snapshot[ShapeSnapshotHeightRaw]==INT32_MIN);
    native_muscle_entity=fixture_entity;
    FIELD(uint16_t,store,0xe8)=0x0101;

    DWORD pid=GetCurrentProcessId();
    ULONGLONG tick=37500;
    poll_lucia_shape_snapshot(player,owner,lucia_handle,true,tick);
    volatile LONG *words;
    HANDLE mapping=create_snapshot_fixture_mapping(pid,&words);
    words[0]=123;
    words[2]=(LONG)pid;
    words[3]=456;
    InterlockedExchange(words+1,1);
    poll_lucia_shape_snapshot(player,owner,lucia_handle,true,tick+=500);
    assert(words[1]==1 && words[3]==456);
    words[0]=ShapeSnapshotMagic;
    words[2]=(LONG)(pid+1);
    poll_lucia_shape_snapshot(player,owner,lucia_handle,true,tick+=500);
    assert(words[1]==1 && words[3]==456);
    words[2]=(LONG)pid;
    InterlockedExchange(words+1,0);
    poll_lucia_shape_snapshot(player,owner,lucia_handle,true,tick+=500);
    assert(words[1]==0 && words[3]==456);
    InterlockedExchange(words+1,1);
    poll_lucia_shape_snapshot(player,owner,lucia_handle,false,tick+=500);
    assert(words[1]==2 && words[3]==ShapeSnapshotBodyOff && words[5]==INT32_MIN && words[22]==0);
    words[3]=456;
    poll_lucia_shape_snapshot(player,owner,lucia_handle,true,tick+=500);
    assert(words[1]==2 && words[3]==456);
    InterlockedExchange(words+1,1);
    poll_lucia_shape_snapshot(NULL,owner,lucia_handle,true,tick+=500);
    assert(words[1]==2 && words[3]==ShapeSnapshotActorWaiting && words[5]==INT32_MIN && words[21]==INT32_MIN);
    close_snapshot_fixture_mapping(mapping,words);

    /* Run the GUI side in another process against this fixture's mapping name. */
    wchar_t executable[PATH_CAPACITY],command[PATH_CAPACITY+80];
    DWORD length=GetModuleFileNameW(NULL,executable,ARRAYSIZE(executable));
    assert(length && length<ARRAYSIZE(executable));
    assert(swprintf(command,ARRAYSIZE(command),L"\"%ls\" --shape-ipc-request %lu",executable,(unsigned long)pid)>0);
    STARTUPINFOW startup={.cb=sizeof(startup)};
    PROCESS_INFORMATION process;
    assert(CreateProcessW(executable,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&startup,&process));
    CloseHandle(process.hThread);
    ULONGLONG end=GetTickCount64()+5000;
    while (WaitForSingleObject(process.hProcess,0)==WAIT_TIMEOUT && GetTickCount64()<end) {
        poll_lucia_shape_snapshot(player,owner,lucia_handle,true,tick+=500);
        Sleep(5);
    }
    DWORD exit_code;
    assert(GetExitCodeProcess(process.hProcess,&exit_code) && exit_code==0);
    CloseHandle(process.hProcess);
}

static void check_persistent_fitness_reference(void)
{
    enum { ChestMore=7, ChestLess=119, BellyMore=9, BellyLess=10, BackMore=11,
           Height=12, ThighMore=13, ThighLess=14, Other=15, Count=120 };
    static uint8_t definitions[2][0x34],respawned[sizeof(player)];
    static MuscleDof channels[2][Count];
    static float respawn_frame[Count];
    const uint32_t keys[]={0xfbc18785,0x47164eb7,0xefc858c0,0x74a5940e,0x722b3991,
                          0x12b6dd5f,0x525a6395,0x7636ca63,0x5a502ae2};
    const unsigned positions[]={ChestMore,ChestLess,BellyMore,BellyLess,BackMore,
                                Height,ThighMore,ThighLess,Other};
    for (unsigned i=0;i<ARRAYSIZE(keys);++i)
        channels[0][i]=(MuscleDof){.key=keys[i],.type=muscle_dof_type,.slot=positions[i]};
    memcpy(channels[1],channels[0],sizeof(channels[1]));
    for (unsigned i=0;i<ARRAYSIZE(definitions);++i) {
        FIELD(MuscleDof *,definitions[i],0)=channels[i];
        FIELD(uint32_t,definitions[i],0x30)=Count;
    }
    SYSTEM_INFO system_info;
    GetSystemInfo(&system_info);
    size_t page_size=system_info.dwPageSize;
    uint8_t *pages=VirtualAlloc(NULL,2*page_size,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(pages && page_size>Count*sizeof(float));
    uint8_t *second_page=pages+page_size;
    float *frame=(float *)(second_page-ChestLess*sizeof(float));
    FIELD(float *,store,0x68)=frame;
    FIELD(uint8_t *,store,0x70)=definitions[0];
    frame[ChestMore]=0.20f;
    frame[BellyMore]=0.30f;
    frame[BellyLess]=-0.125f;
    frame[BackMore]=0.80f;
    frame[Height]=0.40f;
    frame[ThighMore]=0.20f;
    frame[Other]=0.95f;

    wchar_t directory[MAX_PATH];
    DWORD length=GetTempPathW(ARRAYSIZE(directory),directory);
    assert(length && length<ARRAYSIZE(directory));
    assert(GetTempFileNameW(directory,L"prf",0,lucia_fitness_reference_path));
    assert(DeleteFileW(lucia_fitness_reference_path));
    request_shape_fixture("PRICE2 1 x x x x 20 x x x x x x x x x x x");
    wchar_t body_log[MAX_PATH];
    assert(GetTempFileNameW(directory,L"log",0,body_log));
    log_file=CreateFileW(body_log,GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_FLAG_DELETE_ON_CLOSE,NULL);
    assert(log_file!=INVALID_HANDLE_VALUE);
    update_lucia_muscle(player,owner,lucia_handle,true,false,49100);
    DWORD log_size=GetFileSize(log_file,NULL);
    assert(log_size && log_size<2048);
    FIELD(uint8_t *,store,0x70)=definitions[1];
    update_lucia_muscle(player,owner,lucia_handle,true,false,49400);
    FIELD(uint8_t *,store,0x70)=definitions[0];
    update_lucia_muscle(player,owner,lucia_handle,true,false,49700);
    assert(GetFileSize(log_file,NULL)==log_size);
    char lines[2048]={0};
    DWORD read=0;
    assert(SetFilePointer(log_file,0,NULL,FILE_BEGIN)==0);
    assert(ReadFile(log_file,lines,sizeof(lines),&read,NULL) && read==log_size);
    assert(strstr(lines,"body.fitness] handle=") && strstr(lines,"body.muscle] handle="));
    assert(CloseHandle(log_file));
    log_file=INVALID_HANDLE_VALUE;
    puts("body: initial fitness and muscle messages, 2 equivalent layout replacements, 0 extra log bytes");
    update(true,50000);
    assert(frame[Height]==0.20f && frame[ThighMore]==0.f && frame[ThighLess]==0.25f);
    assert(GetFileAttributesW(lucia_fitness_reference_path)==INVALID_FILE_ATTRIBUTES);
    frame[ChestMore]=0.25f;
    update(true,50300);
    assert(GetFileAttributesW(lucia_fitness_reference_path)==INVALID_FILE_ATTRIBUTES);
    update(true,50600);
    assert(lucia_fitness_reference.groups==(2u|(1u<<FitnessHeightReference)));
    assert(lucia_fitness_reference.value[FitnessHeightReference][0]==0.40f);
    update(true,50900);
    assert(lucia_fitness_reference.groups==(3u|(1u<<FitnessHeightReference)));
    FitnessReference persisted;
    assert(read_fitness_reference(&persisted) && persisted.value[0][0]==0.25f && persisted.value[0][1]==0.f);
    assert(persisted.value[1][0]==0.30f && persisted.value[1][1]==-0.125f);

    frame[ChestMore]=0.70f;
    frame[ChestLess]=-0.125f;
    frame[BellyLess]=0.60f;
    frame[Height]=0.70f;
    frame[ThighLess]=0.90f;
    DWORD old_protection;
    assert(VirtualProtect(second_page,page_size,PAGE_READONLY,&old_protection));
    update(true,51200);
    assert(frame[ChestMore]==0.70f && frame[ChestLess]==-0.125f);
    assert(frame[BellyLess]==-0.125f && frame[Height]==0.20f && frame[ThighLess]==0.25f);
    assert(VirtualProtect(second_page,page_size,PAGE_READWRITE,&old_protection));
    update(true,51500);
    assert(frame[ChestMore]==0.25f && frame[ChestLess]==0.f && frame[BackMore]==0.80f && frame[Other]==0.95f);

    request_shape_fixture("PRICE2 0 x x x x 20 x x x x x x x x x x x");
    update(true,51800);
    assert(frame[ChestMore]==0.70f && frame[ChestLess]==-0.125f && frame[BellyLess]==0.60f);
    assert(fabsf(frame[Height]-0.50f)<1e-6f && frame[ThighMore]==0.20f && frame[ThighLess]==0.90f);
    assert(!lucia_fitness_edit.owned);
    frame[ChestMore]=0.95f;
    frame[ThighMore]=0.90f;
    update(true,52100);
    assert(frame[ChestMore]==0.95f && frame[ThighMore]==0.90f);

    /* A fresh runtime and replacement actor load the same saved reference. */
    update(false,52110);
    lucia_fitness_edit=(FitnessEdit){0};
    lucia_fitness_reference=(FitnessReference){0};
    memcpy(respawned,player,sizeof(player));
    FIELD(uintptr_t,owner,8)=(uintptr_t)respawned;
    FIELD(uint8_t *,store,0x70)=definitions[1];
    FIELD(float *,store,0x68)=respawn_frame;
    respawn_frame[ChestMore]=0.85f;
    respawn_frame[BellyMore]=0.77f;
    respawn_frame[BellyLess]=0.12f;
    respawn_frame[Height]=0.80f;
    respawn_frame[ThighMore]=0.70f;
    request_shape_fixture("PRICE2 1 40 x x x 10 x x x x x x x x x x x");
    update_lucia_muscle(respawned,owner,lucia_handle,true,true,52400);
    assert(respawn_frame[ChestMore]==0.25f && respawn_frame[BellyMore]==0.30f);
    assert(respawn_frame[ThighMore]==0.40f && respawn_frame[ThighLess]==0.f);
    assert(fabsf(respawn_frame[Height]-0.30f)<1e-6f);
    assert(read_fitness_reference(&persisted) && persisted.groups==(3u|(1u<<FitnessHeightReference)));
    LONG snapshot[ShapeSnapshotWords];
    capture_shape_snapshot(respawned,owner,lucia_handle,true,snapshot);
    assert(snapshot[ShapeSnapshotResult]==ShapeSnapshotReady && snapshot[ShapeSnapshotFirst+ShapeHeight]==10);
    request_shape_fixture("PRICE2 0 40 x x x 10 x x x x x x x x x x x");
    update_lucia_muscle(respawned,owner,lucia_handle,true,true,52700);
    assert(respawn_frame[ChestMore]==0.85f && respawn_frame[ThighMore]==0.40f);

    update_lucia_muscle(respawned,owner,lucia_handle,false,true,52710);
    FIELD(uintptr_t,owner,8)=(uintptr_t)player;
    assert(DeleteFileW(lucia_fitness_reference_path));
    static const char invalid_reference[]="invalid fitness reference";
    write_shape_fixture_file(lucia_fitness_reference_path,invalid_reference,sizeof(invalid_reference)-1);
    lucia_fitness_edit=(FitnessEdit){0};
    lucia_fitness_reference=(FitnessReference){0};
    request_shape_fixture("PRICE2 1 x x x x x x x x x x x x x x x x");
    update(true,53000);
    update(true,53600);
    update(true,54200);
    assert(respawn_frame[ChestMore]==0.85f && !lucia_fitness_reference.magic);
    assert(!read_fitness_reference(&persisted));
    update(false,54210);
    assert(DeleteFileW(lucia_fitness_reference_path));
    lucia_fitness_reference_path[0]=L'\0';
    assert(VirtualFree(pages,0,MEM_RELEASE));
}

static void check_scene_shape(void)
{
    enum { Count=160, Height=41, Belly=110, NewHeight=42, NewBelly=111, Thigh=73, Minus=74 };
    static MuscleDof channels[Count];
    static float frame[Count];
    FIELD(uint64_t,model,0x60)=LUCIA_MODEL;
    FIELD(uintptr_t,owner,8)=(uintptr_t)player;
    FIELD(float *,store,0x68)=frame;
    FIELD(uint8_t *,store,0x70)=definition;
    FIELD(MuscleDof *,definition,0)=channels;
    FIELD(uint32_t,definition,0x30)=Count;
    channels[0]=(MuscleDof){.key=lucia_visual_ids[BreastHeightLess],.type=muscle_dof_type,.slot=Height};
    channels[1]=(MuscleDof){.key=lucia_visual_ids[1],.type=muscle_dof_type,.slot=Belly};
    channels[2]=(MuscleDof){.key=lucia_visual_ids[ThighFatMore],.type=muscle_dof_type,.slot=Thigh};
    channels[3]=(MuscleDof){.key=lucia_visual_ids[ThighFatLess],.type=muscle_dof_type,.slot=Minus};
    frame[Height]=0.75f;
    frame[Belly]=0.22f;
    frame[Thigh]=0.35f;
    frame[Minus]=0.f;
    request_shape_fixture("PRICE1 -7 -1 31 107 20 150 -50 35 -50 -50 x x x x x x");
    update(true,60000);
    assert(frame[Height]==0.55f && frame[Belly]==1.50f && frame[Thigh]==0.f && frame[Minus]==0.07f);
    frame[Belly]=0.80f;
    update_lucia_muscle(player,owner,lucia_handle,true,false,60100);
    assert(frame[Belly]==0.80f);
    update_lucia_muscle(player,owner,lucia_handle,true,false,60300);
    assert(frame[Belly]==1.50f && frame[Height]==0.55f);

    /* A borrowed store has one writer, even when the camera changes target. */
    memcpy(scene_double,player,sizeof(player));
    FIELD(uint32_t,scene_double,0x9c)=double_handle;
    FIELD(uintptr_t,double_owner,8)=(uintptr_t)scene_double;
    update_lucia_muscle(scene_double,double_owner,double_handle,true,false,60600);
    assert(frame[Height]==0.55f && frame[Belly]==1.50f);
    update(true,60900);
    assert(frame[Height]==0.55f && frame[Belly]==1.50f);

    /* The title can rewrite the slot map without replacing any pointers. */
    channels[0].slot=NewHeight;
    channels[1].slot=NewBelly;
    channels[2].slot=Thigh+2;
    channels[3].slot=Minus+2;
    frame[NewHeight]=frame[Height];
    frame[NewBelly]=0.44f;
    frame[Thigh+2]=frame[Thigh];
    frame[Minus+2]=frame[Minus];
    frame[Height]=frame[Belly]=frame[Thigh]=frame[Minus]=0.88f;
    update(true,61200);
    assert(frame[NewHeight]==0.55f && frame[NewBelly]==1.50f);
    assert(frame[Height]==0.88f && frame[Belly]==0.88f && frame[Thigh]==0.88f && frame[Minus]==0.88f);
    LARGE_INTEGER start,end,hz;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&start);
    for (unsigned i=1;i<=1000;++i) update(true,61200+250*i);
    QueryPerformanceCounter(&end);
    update(false,312000);
    assert(frame[NewHeight]==0.75f && frame[NewBelly]==0.44f && frame[Thigh+2]==0.35f && frame[Minus+2]==0.f);
    printf("Scene shape: shared frame handoff, in-place remap, 250ms cadence, paired restore passed. "
           "160 descriptors: %.2f us/tick (1000 stable ticks).\n",1000.0*(double)(end.QuadPart-start.QuadPart)/hz.QuadPart);
}

int main(int argc,char **argv)
{
    if (argc==3 && !strcmp(argv[1],"--shape-ipc-request"))
        return await_shape_ipc_reply(strtoul(argv[2],NULL,10));
    load_fixture();
    uint16_t slots[LuciaVisualControls];
    assert(find_lucia_visual_slots(dofs,FixtureSlots,slots)==SnapshotMuscleMask);
    MuscleDof original_belly=dofs[1];
    dofs[1].slot=UINT16_MAX;
    assert(find_lucia_visual_slots(dofs,FixtureSlots,slots)==(SnapshotMuscleMask&~(1u<<1)));
    dofs[1]=original_belly;
    dofs[LuciaMuscles].slot=1;
    assert(find_lucia_visual_slots(dofs,FixtureSlots,slots)==(SnapshotMuscleMask&~(1u<<1)));
    dofs[LuciaMuscles].slot=LuciaMuscles;

    FIELD(uint64_t,model,0x60)=JASON_MODEL;
    update(true,1000);
    assert(first_frame[1]==0.875f && !lucia_muscle_edit.native.ped);
    FIELD(uint64_t,model,0x60)=LUCIA_MODEL;
    FIELD(uint16_t,store,0xe8)=0x0001;
    update(true,1300);
    assert(first_frame[1]==0.875f && !lucia_muscle_edit.native.ped);
    FIELD(uint16_t,store,0xe8)=0x0101;
    update(true,1600);
    for (unsigned i=0;i<LuciaMuscles;++i) {
        if (SnapshotMuscleMask&(1u<<i)) {
            uint32_t bits;
            memcpy(&bits,&first_frame[i],sizeof(bits));
            assert(bits==snapshot_muscle_bits[i]);
        } else assert(first_frame[i]==0.875f);
    }
    assert(first_frame[LuciaMuscles]==0.375f && first_frame[LuciaMuscles+1]==1.25f);
    assert(lucia_muscle_edit.owned==SnapshotMuscleMask);
    update(true,1900);
    assert(first_frame[1]==0.f);
    first_frame[1]=1.125f;
    update(true,2200);
    assert(first_frame[1]==0.f && lucia_muscle_edit.restore[1]==1.125f);

    memcpy(second_frame,first_frame,sizeof(first_frame));
    FIELD(float *,store,0x68)=second_frame;
    update(true,2500);
    assert(second_frame[1]==0.f && lucia_muscle_edit.owned==SnapshotMuscleMask);
    memcpy(next_dofs,dofs,sizeof(dofs));
    FIELD(MuscleDof *,next_definition,0)=next_dofs;
    FIELD(uint32_t,next_definition,0x30)=FixtureSlots;
    FIELD(uint8_t *,store,0x70)=next_definition;
    update(false,2510);
    assert(second_frame[1]==1.125f && second_frame[2]==0.875f && first_frame[1]==0.f);
    assert(second_frame[LuciaMuscles]==0.375f && second_frame[LuciaMuscles+1]==1.25f && !lucia_muscle_edit.native.ped);

    for (unsigned i=0;i<LuciaMuscles;++i)
        if (SnapshotMuscleMask&(1u<<i)) memcpy(&second_frame[i],&snapshot_muscle_bits[i],sizeof(second_frame[i]));
    update(true,2600);
    assert(!lucia_muscle_edit.owned && lucia_muscle_edit.captured==SnapshotMuscleMask);
    update(false,2610);
    assert(!lucia_muscle_edit.captured);
    for (unsigned i=0;i<LuciaMuscles;++i) second_frame[i]=0.75f;
    second_frame[2]=NAN;
    update(true,2650);
    assert(second_frame[1]==0.f && isnan(second_frame[2]));
    second_frame[1]=1.f;
    FIELD(uint8_t,owner,WardrobeViewOffset+0x288)=1;
    update(false,2660);
    assert(second_frame[1]==1.f && lucia_muscle_edit.owned);
    FIELD(uint8_t,owner,WardrobeViewOffset+0x288)=0;
    update(false,2950);
    assert(second_frame[1]==1.f && second_frame[4]==0.75f && !lucia_muscle_edit.native.ped);

    update(true,3000);
    assert(second_frame[1]==0.f);
    FIELD(uint64_t,model,0x60)=JASON_MODEL;
    second_frame[1]=0.875f;
    update(false,3010);
    assert(second_frame[1]==0.875f && !lucia_muscle_edit.native.ped);
    check_breast_shape();
    check_leg_shape();
    check_leg_less_shape();
    check_breast_spacing();
    check_breast_size_more();
    check_muscle_lock_wardrobe();
    check_muscle_lock_read_only();
    check_shape_config_protocol();
    check_configured_appearance();
    check_configured_pair_protection();
    check_live_muscle_switch();
    check_requested_shape_snapshot();
    check_persistent_fitness_reference();
    check_scene_shape();
    assert(VirtualFree(appearance_game,0,MEM_RELEASE));
    puts("Pricilla visual fixtures passed: hot config, paired controls, fitness reference and cross-process snapshot.");
    return 0;
}
