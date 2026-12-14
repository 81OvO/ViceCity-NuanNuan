#undef NDEBUG
#include <assert.h>
#include "../runtime.c"

enum { NativeHeadRow, NativeEyesRow, NativeHairRow, NativeBodyRow, NativeClothesRow, NativeMakeupRow, NativeRows };
typedef struct {
    uint8_t kit[24], definition[128], geometry[0x60], dependencies[0x30];
} Item;
typedef struct {
    uint8_t view[ViewBytes], source[0x400], detail[1];
    uint8_t *sources[1], *modifiers[2];
    uint32_t banks[1];
    TagBucket tags;
    RenderPart groups[(MaxParts+2)/3][3];
    Item items[NativeRows];
    uint8_t hair_colour[80], makeup[80];
} NativeWardrobe;

static NativeWardrobe gameplay, mission, untouched;
static DisplayCopy display;
static uint8_t donor_source[0x400], donor_skin[32], donor_normal[32];
static uint8_t donor_dye[80], donor_makeup[80];
static Item donor_items[SlotCount];

static RenderPart item_part(Item *item,uint32_t kit,int slot)
{
    FIELD(uint32_t,item->kit,0)=FIELD(uint32_t,item->definition,0x50)=kit;
    if (slot>=0) FIELD(uint32_t,item->definition,0x54)=face_category[slot];
    FIELD(void *,item->geometry,0)=item->kit;
    FIELD(uint32_t,item->dependencies,8)=1;
    return (RenderPart){.kit=item->kit,.definition=item->definition,
                        .geometry=item->geometry,.dependencies=item->dependencies};
}

static void init_wardrobe(NativeWardrobe *wardrobe,uint32_t hair,uint32_t clothes)
{
    const uint32_t ids[]={0x144e6ee3,0x9b098d4e,hair,0x492eee75,clothes,0x2d7d6123};
    const int slots[]={Head,Eyes,Hair,-1,-1,Blush};
    for (unsigned i=0;i<ARRAYSIZE(ids);++i)
        wardrobe->groups[i/3][i%3]=item_part(&wardrobe->items[i],ids[i],slots[i]);
    for (unsigned i=0;i<ARRAYSIZE(wardrobe->groups);++i)
        FIELD(RenderPart *,wardrobe->view,0xa0+i*8)=wardrobe->groups[i];
    wardrobe->sources[0]=wardrobe->source;
    wardrobe->banks[0]=1;
    FIELD(uint32_t,wardrobe->hair_colour,0)=0xafa8b4c2;
    FIELD(uint32_t,wardrobe->makeup,0)=ids[NativeMakeupRow];
    wardrobe->modifiers[0]=wardrobe->hair_colour;
    wardrobe->modifiers[1]=wardrobe->makeup;
    FIELD(uint32_t,wardrobe->view,0x8c)=FIELD(uint32_t,wardrobe->view,0x234)=1;
    FIELD(uint8_t **,wardrobe->view,0x90)=wardrobe->sources;
    FIELD(uint8_t *,wardrobe->view,0x238)=wardrobe->detail;
    FIELD(uint32_t,wardrobe->view,0x98)=NativeRows;
    FIELD(uint32_t,wardrobe->view,0x1fc)=ARRAYSIZE(wardrobe->modifiers);
    FIELD(uint8_t **,wardrobe->view,0x200)=wardrobe->modifiers;
    FIELD(TagBucket *,wardrobe->view,0x210)=&wardrobe->tags;
    FIELD(uint32_t,wardrobe->view,0x244)=1;
    FIELD(uint32_t *,wardrobe->view,0x248)=wardrobe->banks;
}

static void fixture_rig(unsigned count,uint8_t **sources,uint32_t *rig)
{
    assert(count==1 && (sources[0]==gameplay.source || sources[0]==mission.source));
    *rig=37;
}

static void fixture_map(unsigned count,uint8_t **sources,uint32_t *map,unsigned index)
{
    assert(count==1 && sources[0]==gameplay.source);
    *map=41+index;
}

static void assert_native_row(const NativeWardrobe *wardrobe,unsigned row)
{
    assert(!memcmp(&display.groups[row/3][row%3],&wardrobe->groups[row/3][row%3],sizeof(RenderPart)));
}

static const char *draw_wardrobe(NativeWardrobe *wardrobe,const DonorFace *face)
{
    display.native_look=read_hair(wardrobe->view);
    display.hair_mode=valentina_hair_mode(wardrobe==&mission ? StoryHair : PlayerHair);
    return copy_for_drawing(&display,wardrobe->view,donor_source,face,false);
}

int main(void)
{
    init_wardrobe(&gameplay,0xc3705dc9,0x10203040);
    init_wardrobe(&mission,0x0279aa58,0x40506070);
    read_native_rig=fixture_rig;
    read_native_map=fixture_map;
    FIELD(uint32_t,donor_source,0x310)=2;
    FIELD(uint8_t,donor_source,0x39)=15;

    const unsigned slots[]={Head,Eyes,Hair,Blush};
    const uint32_t kits[]={0x10001,0x10002,0x10003,0x10004};
    DonorFace face={.skin=donor_skin,.defined_skin=UINT64_C(0x123456789abcdef0),
                    .maps={51,MAP_MASK,53,MAP_MASK},.texture_bank=3};
    for (unsigned i=0;i<ARRAYSIZE(slots);++i) {
        unsigned slot=slots[i];
        face.kits[slot]=kits[i];
        face.parts[slot]=item_part(&donor_items[slot],kits[i],slot);
    }
    FIELD(uint64_t,donor_items[Head].definition,0x18)=face.defined_skin;
    face.surface[0][1]=donor_normal;
    FIELD(uint32_t,donor_dye,0)=0x10005;
    FIELD(uint32_t,donor_makeup,0)=face.kits[Blush];
    face.modifiers[HairColour]=donor_dye;
    face.modifiers[Blush]=donor_makeup;

    untouched=gameplay;
    valentina_makeup=valentina_hair_on=1;
    assert(!draw_wardrobe(&gameplay,&face));
    assert(display.face_replaced && display.hair_replaced && !display.reverse_face);
    assert(display.groups[0][0].kit==donor_items[Head].kit);
    assert(display.groups[0][1].kit==donor_items[Eyes].kit);
    assert(display.groups[0][2].kit==donor_items[Hair].kit);
    assert(display.groups[1][2].kit==donor_items[Blush].kit);
    assert(display.modifiers[0]==donor_dye && display.modifiers[1]==donor_makeup);
    assert(FIELD(uint64_t,display.head_definition,0x18)==face.defined_skin);
    assert(FIELD(void *,display.head_geometry,0x10)==donor_skin);
    assert(FIELD(void *,display.head_geometry,0x18)==donor_normal);
    assert(display.body_mask==0 && display.body_meshes==0);
    assert_native_row(&gameplay,NativeBodyRow);
    assert_native_row(&gameplay,NativeClothesRow);
    assert(FIELD(TagBucket *,display.view,0x210)==&gameplay.tags);
    assert(!memcmp(&gameplay,&untouched,sizeof(gameplay)));
    assert(FIELD(void *,donor_items[Head].geometry,0x10)==NULL);

    building=&display;
    uint32_t map=0;
    choose_face_map(2,display.sources,&map,0);
    assert(map==51);
    choose_face_map(2,display.sources,&map,1);
    assert(map==42);
    building=NULL;

    valentina_hair_on=valentina_makeup=0;
    untouched=mission;
    assert(!draw_wardrobe(&mission,&face));
    assert(display.face_replaced && !display.hair_replaced && display.hair_mode==StoryHair);
    assert(display.groups[0][1].kit==donor_items[Eyes].kit);
    assert_native_row(&mission,NativeHairRow);
    assert_native_row(&mission,NativeBodyRow);
    assert_native_row(&mission,NativeClothesRow);
    assert_native_row(&mission,NativeMakeupRow);
    assert(display.modifiers[0]==mission.hair_colour && display.modifiers[1]==mission.makeup);
    assert(!memcmp(&mission,&untouched,sizeof(mission)));

    valentina_hair_on=1;
    face.parts[Hair]=(RenderPart){0};
    assert(!draw_wardrobe(&mission,&face));
    assert(display.face_replaced && !display.hair_replaced);
    assert_native_row(&mission,NativeHairRow);

    gameplay.groups[0][NativeEyesRow]=(RenderPart){0};
    assert(!draw_wardrobe(&gameplay,&face));
    assert(display.groups[2][0].kit==donor_items[Eyes].kit);
    FIELD(uint32_t,gameplay.view,0x98)=MaxParts;
    untouched=gameplay;
    assert(draw_wardrobe(&gameplay,&face));
    assert(!memcmp(&gameplay,&untouched,sizeof(gameplay)));
    puts("Pricilla display fixtures passed: face, eyes, native outfits, toggle and streamed fallback.");
    return 0;
}
