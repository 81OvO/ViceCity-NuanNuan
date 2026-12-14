#undef NDEBUG
#include <assert.h>
#include "../runtime.c"

enum { FixtureParts=12, GeometryStride=0x68, DependencyStride=0x48 };
static _Alignas(8) uint8_t fixture_source[0x400];
static _Alignas(8) uint8_t fixture_kits[FixtureParts][24], fixture_definitions[FixtureParts][128];
static _Alignas(8) uint8_t fixture_geometry[16+16*GeometryStride], fixture_dependencies[16+16*DependencyStride];
static _Alignas(8) uint8_t fixture_modifiers[2][80];
static PartOperation fixture_operations[FixtureParts];

static void fixture_part(unsigned index,unsigned slot,uint32_t kit,uint32_t state)
{
    uint32_t key=0x10+index;
    fixture_operations[index]=(PartOperation){.kind=4,.index=(uint8_t)index,.key=key};
    FIELD(uint32_t,fixture_kits[index],0)=FIELD(uint32_t,fixture_definitions[index],0x50)=kit;
    FIELD(uint32_t,fixture_definitions[index],0x54)=face_category[slot];
    FIELD(uint32_t,fixture_definitions[index],0x3c)=state;
    uint8_t *geometry=fixture_geometry+16+index*GeometryStride;
    uint8_t *dependencies=fixture_dependencies+16+index*DependencyStride;
    fixture_geometry[index]=fixture_dependencies[index]=(uint8_t)(key&127);
    FIELD(uint32_t,geometry,0)=FIELD(uint32_t,dependencies,0)=key;
    FIELD(void *,geometry,8)=fixture_kits[index];
    FIELD(void *,dependencies,8)=fixture_definitions[index];
    FIELD(unsigned,dependencies,16)=1;
}

static DonorFace test_exact_parts_and_makeup(void)
{
    memset(fixture_geometry,0x80,16);
    memset(fixture_dependencies,0x80,16);
    FIELD(uint32_t,fixture_source,0x350)=FixtureParts;
    FIELD(PartOperation *,fixture_source,0x358)=fixture_operations;
    FIELD(uint32_t,fixture_source,0x18c)=FixtureParts;
    FIELD(uint32_t,fixture_source,0x274)=FixtureParts;
    FIELD(uint8_t *,fixture_source,0x190)=fixture_kits[0];
    FIELD(uint8_t *,fixture_source,0x278)=fixture_definitions[0];
    FIELD(uint32_t,fixture_source,0x1a8)=1;
    FIELD(uint8_t *,fixture_source,0x1b0)=fixture_geometry;
    FIELD(uint32_t,fixture_source,0x1b8)=1;
    FIELD(uint8_t *,fixture_source,0x1c0)=fixture_dependencies;
    FIELD(uint32_t,fixture_source,0x284)=ARRAYSIZE(fixture_modifiers);
    FIELD(uint8_t *,fixture_source,0x288)=fixture_modifiers[0];

    fixture_part(0,Head,0xedd4ee2e,DONOR_STATE);
    fixture_part(1,Eyes,0x0247d7bb,DONOR_STATE);
    fixture_part(2,Brows,0xed030e9a,DONOR_STATE);
    fixture_part(3,Lashes,0xb5d23a86,DONOR_STATE);
    fixture_part(4,Hair,0x64478c1f,DONOR_STATE);
    fixture_part(5,EyeCaps,0xadb206b7,DONOR_STATE);
    fixture_part(6,Teeth,0x9a20772d,DONOR_STATE);
    fixture_operations[7]=(PartOperation){.kind=3,.index=0};
    fixture_operations[8]=(PartOperation){.kind=3,.index=1};
    FIELD(uint32_t,fixture_modifiers[0],0)=0xb5256ed9;
    FIELD(uint32_t,fixture_modifiers[1],0)=0x72c83830;
    fixture_part(9,Blush,0x123,DONOR_STATE);
    fixture_part(10,Blush,0x456,DONOR_STATE);
    fixture_part(11,Lipstick,0x789,DONOR_STATE+1);
    fixture_operations[10].flags=1;

    stream=(AppearanceStream){.preset_name=DONOR_OUTFIT,.look={.kit=DONOR_OUTFIT},
                              .npc038={.items={{DONOR_OUTFIT,0}},.count=1}};
    DonorFace face={0};
    assert(read_donor(fixture_source,&face) && npc038_accept_candidate(&face));
    assert(face.kits[Hair]==0x64478c1f && face.modifiers[HairColour]==fixture_modifiers[0]);
    assert(face.modifiers[LashColour]==fixture_modifiers[1] && !face.kits[BrowColour]);
    assert(face.kits[Blush]==0x123 && face.parts[Blush].definition);
    assert(!face.kits[Lipstick] && !face.kits[EyeShadow] && !face.kits[SkinTone]);
    DonorFace verified=face;

    fixture_operations[10].flags=0;
    face=(DonorFace){0};
    assert(read_donor(fixture_source,&face) && !face.kits[Blush] && !face.parts[Blush].definition);

    fixture_operations[10].flags=1;
    stream.look.kit=0x12341234;
    face=(DonorFace){0};
    assert(read_donor(fixture_source,&face) && !face.kits[Blush] && !face.parts[Blush].definition);

    FIELD(uint32_t,fixture_definitions[4],0x3c)=DONOR_STATE+1;
    face=(DonorFace){0};
    assert(read_donor(fixture_source,&face) && !face.kits[Hair] && !npc038_accept_candidate(&face));
    FIELD(uint32_t,fixture_definitions[4],0x3c)=DONOR_STATE;
    FIELD(uint32_t,fixture_modifiers[0],0)=0x308d35fe;
    stream.npc038.selected=false;
    face=(DonorFace){0};
    assert(read_donor(fixture_source,&face) && !face.modifiers[HairColour] && !npc038_accept_candidate(&face));
    FIELD(uint32_t,fixture_definitions[0],0x50)=0xa392aad2;
    face=(DonorFace){0};
    assert(!read_donor(fixture_source,&face));
    FIELD(uint32_t,fixture_definitions[0],0x50)=0xedd4ee2e;
    FIELD(uint32_t,fixture_modifiers[0],0)=0xb5256ed9;
    return verified;
}

static void test_candidate_fallback(DonorFace verified)
{
    Npc038Catalog catalog={.items={{DONOR_OUTFIT,0},{DONOR_OUTFIT,0x10}},.count=2,.deadline=5000};
    stream=(AppearanceStream){.preset_name=DONOR_OUTFIT,.npc038=catalog};
    DonorFace partial=verified;
    partial.modifiers[HairColour]=NULL;
    partial.parts[EyeCaps]=(RenderPart){0};
    assert(!npc038_accept_candidate(&partial) && stream.npc038.best_score);
    next_look(1000);
    assert(stream.npc038.cursor==1 && npc038_accept_candidate(&verified));

    stream.npc038=catalog;
    assert(!npc038_accept_candidate(&partial));
    next_look(1000);
    partial.parts[EyeCaps]=verified.parts[EyeCaps];
    assert(!npc038_accept_candidate(&partial) && stream.npc038.best==1);
    next_look(1100);
    assert(stream.npc038.face_only && stream.npc038.cursor==1 && npc038_accept_candidate(&partial));
    partial.parts[Lashes]=(RenderPart){0};
    assert(!npc038_accept_candidate(&partial));
}

static void test_native_rig(unsigned count,uint8_t **sources,uint32_t *out)
{
    assert(count==1 && sources[0]);
    *out=37;
}

static void test_render_copy(DonorFace face)
{
    _Alignas(8) uint8_t view[ViewBytes]={0}, saved[ViewBytes];
    _Alignas(8) uint8_t native_source[0x400]={0}, garment_kit[24]={0}, garment_definition[128]={0};
    _Alignas(8) uint8_t native_makeup[80]={0}, native_dye[80]={0}, garment_geometry[128]={0};
    RenderPart rows[2][3]={0};
    uint8_t *sources[]={native_source}, lod[]={0};
    uint8_t *mods[]={native_makeup,native_dye};
    FIELD(uint32_t,native_makeup,0)=0x444fd895;
    FIELD(uint32_t,native_dye,0)=0xafa8b4c2;
    FIELD(uint32_t,garment_kit,0)=FIELD(uint32_t,garment_definition,0x50)=0x12341234;
    rows[0][0]=face.parts[Head];
    rows[0][1]=face.parts[Eyes];
    rows[0][2]=face.parts[Hair];
    rows[1][0]=(RenderPart){.definition=garment_definition,.kit=garment_kit,.geometry=garment_geometry,
                           .dependencies=face.parts[Hair].dependencies};
    const RenderPart garment=rows[1][0];
    FIELD(uint32_t,view,0x8c)=FIELD(uint32_t,view,0x234)=1;
    FIELD(uint8_t **,view,0x90)=sources;
    FIELD(uint8_t *,view,0x238)=lod;
    FIELD(uint32_t,view,0x98)=4;
    FIELD(RenderPart *,view,0xa0)=rows[0];
    FIELD(RenderPart *,view,0xa8)=rows[1];
    FIELD(uint32_t,view,0x1fc)=ARRAYSIZE(mods);
    FIELD(uint8_t **,view,0x200)=mods;

    memcpy(saved,view,sizeof(saved));
    FIELD(uint8_t,fixture_source,0x39)=15;
    read_native_rig=test_native_rig;
    face.skin=fixture_kits[0];
    DisplayCopy copy={.hair_mode=MandyDefault,.native_look={.kit=0xc3705dc9}};

    assert(!copy_for_drawing(&copy,view,fixture_source,&face,false));
    assert(copy.face_replaced && copy.hair_replaced && !copy.body_mask);
    assert(display_donor_slot(&copy,0x64478c1f)==Hair && display_donor_slot(&copy,0x123)==Blush);
    assert(copy.modifiers[0]==native_makeup && copy.modifiers[1]==face.modifiers[HairColour]);
    assert(!memcmp(&copy.groups[1][0],&garment,sizeof(garment)) && !memcmp(saved,view,sizeof(saved)));
    assert(FIELD(uint32_t,copy.decal_view,0x98)==FIELD(uint32_t,copy.view,0x98));
    assert(!strcmp(copy.tone_fallback,"unverified-donor"));

    face.parts[Blush]=(RenderPart){0};
    face.kits[Blush]=0;
    copy.hair_mode=StoryHair;
    assert(!copy_for_drawing(&copy,view,fixture_source,&face,false));
    assert(copy.face_replaced && !copy.hair_replaced && display_donor_slot(&copy,0x123)<0);
    assert(copy.modifiers[0]==native_makeup && copy.modifiers[1]==native_dye);
    assert(!memcmp(&copy.groups[1][0],&garment,sizeof(garment)) && !memcmp(saved,view,sizeof(saved)));
}

static void fixture_kit_tone(uint32_t *out,unsigned family,uint32_t kit,uint32_t key)
{
    assert(key==Npc038ToneTag);
    *out=0;
    if (family==1 && kit==0xc132b33bu) *out=Npc038NativeTone;
    if (family==2 && kit==0x12345678u) *out=0x93a4f0ef;
}

static void test_pricilla_tone(void)
{
    DonorFace face={0};
    PricillaSkinKit candidate={.family=2,.skin_kit=0x12345678u};
    pricilla_read_kit_tone=fixture_kit_tone;
    assert(calibrated_pricilla_kit_tone(1,&face,&candidate)==0x93a4f0ef);
    assert(!calibrated_pricilla_kit_tone(2,&face,&candidate));
    assert(!face.skin_tone && !face.kits[SkinTone]);
    DisplayCopy copy={.face_replaced=true};
    assert(!strcmp(copy_npc038_tone(&copy),"unverified-donor"));
    assert(!strcmp(npc038_tone_origin(PricillaCachedTone),"pricilla-cached"));
    assert(!strcmp(npc038_tone_origin(Npc038OriginalTone),"player-native"));
}

int main(void)
{
    assert(DONOR_MODEL==UINT64_C(0xa91c77914ab32d95) && DONOR_OUTFIT==0x13b56228 && DONOR_STATE==0x44e21c90);
    DonorFace face=test_exact_parts_and_makeup();
    test_candidate_fallback(face);
    test_render_copy(face);
    test_pricilla_tone();
    assert(valentina_hair_mode(PlayerHair)==MandyDefault &&
           valentina_hair_mode(StoryHair)==StoryHair &&
           valentina_hair_mode(PreviewHair)==PreviewHair);
    puts("Stylist fixtures passed: nine captured kits, exact authored makeup, ambiguity and wrong-state rejection, hair modes, and independent Pricilla tone.");
    return 0;
}