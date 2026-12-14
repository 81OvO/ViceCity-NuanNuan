#undef NDEBUG
#include <assert.h>
#include "../runtime.c"

static const LayerValues *seen_sets, *seen_strengths, *seen_layers, *seen_opacity;
static void *seen_banks, *seen_result;
static uint64_t seen_model;
static void *skin_fixture(const LayerValues *sets,const LayerValues *strengths,const LayerValues *layers,
                          const LayerValues *opacity,void *banks,uint64_t model,void *result)
{
    seen_sets=sets; seen_strengths=strengths; seen_layers=layers; seen_opacity=opacity;
    seen_banks=banks; seen_model=model; seen_result=result;
    return result;
}
static unsigned colour_calls, card_calls;
enum { FixtureCardCache=5 };
static uint32_t palette_entry[]={0xc8f7c3adu,0x09864665u,0x61b50a1fu,0xd38f6249u,0x3a397cfdu,0};
static bool colour_resolves=true;
static void colour_fixture(uint32_t *out,uint32_t colour)
{
    assert(colour==pricilla_hair_palette);
    ++colour_calls;
    if (colour_resolves && !palette_entry[FixtureCardCache]) palette_entry[FixtureCardCache]=0xff798a9au;
    *out=palette_entry[FixtureCardCache];
}

static uint8_t submitted_table[CardTintTableBytes];
static const void *fixture_card_table;
static bool card_used_original;
static void card_fixture(uint32_t index,const void *table)
{
    assert(index==37 || index==UINT32_MAX);
    ++card_calls;
    card_used_original=table==fixture_card_table;
    memcpy(submitted_table,table,sizeof(submitted_table));
}

static unsigned strand_calls;
static void strand_fixture(uint8_t *render,unsigned idx,uint8_t *ped,uint8_t *view,uint8_t *settings)
{
    (void)render; (void)idx; (void)ped; (void)view;
    ++strand_calls;
    FIELD(uint32_t,settings,0)=123;
}
static bool palette_registered;
static unsigned palette_calls;
static const uint8_t *palette_fixture(uint32_t key)
{
    assert(key==0xc8f7c3adu);
    ++palette_calls;
    return palette_registered ? (const uint8_t *)palette_entry : NULL;
}

static void check_card_tint(DisplayCopy *copy)
{
    uint8_t render[0x374]={0}, table[CardTintTableBytes], expected[CardTintTableBytes];
    static uint8_t rows[CardColourRows+1][0x110];
    for (unsigned i=0;i<sizeof(table);++i) table[i]=(uint8_t)i;
    memcpy(expected,table,sizeof(expected));
    const unsigned hair=2;
    const uint8_t tint_bytes[]={0,0x79,0x8a,0x9a};
    memcpy(expected+4*hair,tint_bytes,sizeof(tint_bytes));
    fixture_card_table=table;
    FIELD(uint32_t,render,0x370)=37;
    FIELD(uint32_t,render,0x1c)=ARRAYSIZE(rows);
    FIELD(uint8_t *,render,0x20)=rows[0];
    FIELD(uint32_t,rows[hair],0x10)=pricilla_hair_kit;
    FIELD(uint32_t,rows[hair],0x1c)=face_category[Hair];
    copy->hair_replaced=copy->face_replaced=true;
    copy->donor_slots=1u<<Hair;
    copy->donor_face.kits[Hair]=pricilla_hair_kit;
    building_render=render;
    native_strand_colour=palette_fixture;
    native_lod_colour=colour_fixture;
    native_card_tints=card_fixture;
    palette_entry[FixtureCardCache]=0;
    palette_registered=true;

    submit_pricilla_card_tints(UINT32_MAX,table);
    assert(card_used_original && card_calls==1 && palette_calls==0);
    FIELD(uint32_t,rows[hair],0x1c)=face_category[Brows];
    submit_pricilla_card_tints(37,table);
    assert(card_used_original && card_calls==2 && palette_calls==0);
    FIELD(uint32_t,rows[hair],0x1c)=face_category[Hair];
    memcpy(rows[CardColourRows],rows[hair],sizeof(rows[hair]));
    submit_pricilla_card_tints(37,table);
    assert(card_used_original && card_calls==3 && palette_calls==0);
    FIELD(uint32_t,rows[hair],0x10)=0;
    submit_pricilla_card_tints(37,table);
    assert(card_used_original && card_calls==4 && palette_calls==0);
    FIELD(uint32_t,rows[hair],0x10)=pricilla_hair_kit;
    FIELD(uint32_t,rows[CardColourRows],0x10)=0;
    copy->hair_replaced=false;
    submit_pricilla_card_tints(37,table);
    assert(card_used_original && card_calls==5 && palette_calls==0);
    copy->hair_replaced=true;
    copy->reverse_face=true;
    submit_pricilla_card_tints(37,table);
    assert(card_used_original && card_calls==6 && palette_calls==0);
    copy->reverse_face=false;
    assert(copy->hair_colour_stages==CardTintSeen);
    submit_pricilla_card_tints(37,table);
    assert(!card_used_original && card_calls==7 && colour_calls==1 && palette_calls==1);
    assert(!memcmp(submitted_table,expected,sizeof(expected)));
    assert(palette_entry[FixtureCardCache]==0xff798a9au);
    for (unsigned i=0;i<sizeof(table);++i) assert(table[i]==(uint8_t)i);
    assert(copy->hair_colour_stages==(CardTintSeen|CardTintApplied));

    palette_entry[FixtureCardCache]=0xff76838fu;
    const uint8_t warm_tint_bytes[]={0,0x76,0x83,0x8f};
    memcpy(expected+4*hair,warm_tint_bytes,sizeof(warm_tint_bytes));
    submit_pricilla_card_tints(37,table);
    assert(!card_used_original && card_calls==8 && colour_calls==2 && palette_calls==2);
    assert(!memcmp(submitted_table,expected,sizeof(expected)));

    palette_entry[FixtureCardCache]=0;
    colour_resolves=false;
    copy->hair_colour_stages=0;
    submit_pricilla_card_tints(37,table);
    assert(card_used_original && card_calls==9 && colour_calls==3 && palette_calls==3);
    assert(!memcmp(submitted_table,table,sizeof(table)) && copy->hair_colour_stages==CardTintSeen);
    colour_resolves=true;

    for (unsigned i=0;i<FixtureCardCache;++i) {
        palette_entry[i]^=1;
        submit_pricilla_card_tints(37,table);
        assert(card_used_original && card_calls==10+i && colour_calls==3 && palette_calls==4+i);
        palette_entry[i]^=1;
    }
    palette_registered=false;
    submit_pricilla_card_tints(37,table);
    assert(card_used_original && card_calls==10+FixtureCardCache && colour_calls==3 && palette_calls==4+FixtureCardCache);

    copy->hair_colour_stages=0;
    building_render=NULL;
}

static void check_strands(uint8_t *render,unsigned row,uint8_t *ped,uint8_t *view,
                          uint32_t expected,unsigned expected_lookups)
{
    uint8_t settings[0x14];
    memset(settings,0xa5,sizeof(settings));
    unsigned calls=strand_calls, lookups=palette_calls;
    set_strands(render,row,ped,view,settings);
    assert(strand_calls==calls+1 && palette_calls==lookups+expected_lookups);
    assert(FIELD(uint32_t,settings,0)==expected);
    for (unsigned i=sizeof(uint32_t);i<sizeof(settings);++i) assert(settings[i]==0xa5);
}
static void check_pricilla_palette(DisplayCopy *copy)
{
    static uint8_t render[0x28], rows[4][0x110], ped[1], alternate_view[1];
    FIELD(uint32_t,render,0x1c)=ARRAYSIZE(rows);
    FIELD(uint8_t *,render,0x20)=rows[0];
    const uint32_t kits[]={0x9e2dd625u,0x20eaffa6u,0x048c8473u,0xc3705dc9u};
    const unsigned slots[]={Hair,Brows,Lashes,Hair};
    for (unsigned i=0;i<ARRAYSIZE(rows);++i) {
        FIELD(uint32_t,rows[i],0x10)=kits[i];
        FIELD(uint32_t,rows[i],0x1c)=face_category[slots[i]];
    }
    copy->ped=ped;
    copy->donor_slots=1u<<Hair;
    copy->donor_face.kits[Hair]=kits[0];
    building_render=render;
    native_strand_colour=palette_fixture;

    check_strands(render,0,ped,copy->view,123,1);
    assert(copy->groom_mask==0);
    palette_registered=true;
    palette_entry[FixtureCardCache]=0;
    for (unsigned i=0;i<FixtureCardCache;++i) {
        palette_entry[i]^=1;
        check_strands(render,0,ped,copy->view,123,1);
        palette_entry[i]^=1;
    }
    assert(copy->groom_mask==0 && copy->hair_colour_stages==StrandTintSeen);
    check_strands(render,0,ped,copy->view,0xc8f7c3adu,1);
    assert(palette_entry[FixtureCardCache]==0);
    palette_entry[FixtureCardCache]=0xff76838fu;
    check_strands(render,0,ped,copy->view,0xc8f7c3adu,1);
    assert(copy->groom_mask==(1u<<Hair));
    assert(copy->hair_colour_stages==(StrandTintSeen|StrandTintApplied));

    for (unsigned i=1;i<=ARRAYSIZE(rows);++i) check_strands(render,i,ped,copy->view,123,0);
    FIELD(uint32_t,rows[0],0x1c)=face_category[Brows];
    check_strands(render,0,ped,copy->view,123,0);
    FIELD(uint32_t,rows[0],0x1c)=face_category[Hair];
    check_strands(render,0,alternate_view,copy->view,123,0);
    check_strands(render,0,ped,alternate_view,123,0);
    copy->hair_replaced=false;
    check_strands(render,0,ped,copy->view,123,0);
    copy->hair_replaced=true;
    copy->face_replaced=false;
    check_strands(render,0,ped,copy->view,123,0);
    copy->face_replaced=true;
    copy->reverse_face=true;
    check_strands(render,0,ped,copy->view,123,0);
    copy->reverse_face=false;
    copy->scene_actor=true;
    check_strands(render,0,ped,copy->view,0xc8f7c3adu,1);
    copy->scene_actor=false;
    copy->donor_slots=0;
    check_strands(render,0,ped,copy->view,123,0);
    copy->donor_slots=1u<<Hair;
    native_strand_colour=NULL;
    check_strands(render,0,ped,copy->view,123,0);
    building_render=NULL;
}
static unsigned seen_family;
static uint8_t tags_fixture(unsigned family,uint32_t kit,uint32_t tag,uint8_t *out)
{
    (void)kit; (void)tag; (void)out; seen_family=family; return 7;
}
int main(void)
{
    assert(!strcmp(HOST_MENU_KEY,"Ctrl+F2") && !strcmp(HOST_RESTORE_KEY,"Ctrl+Shift+F2"));
    char config[CONFIG_CAPACITY]={0};
    memcpy(config,default_config,sizeof(default_config));
    assert(take_binding(config,"menu","\"Ctrl+F2\""));
    assert(take_binding(config,"restore_all","\"Ctrl+Shift+F2\""));
    assert(strstr(config,"menu = \"none\"") && strstr(config,"restore_all = \"none\""));
    assert(valentina_makeup==1 && valentina_face_tags==0 && valentina_extra_mods==0);
    assert(valentina_hair_mode(StoryHair)==MandyDefault);
    valentina_hair_on=0;
    assert(valentina_hair_mode(MandyDefault)==PlayerHair && valentina_hair_mode(StoryHair)==StoryHair);

    LayerValues sets={0},strengths={0},layers={0},opacity={0};
    int bank=0, result=0;
    static DisplayCopy copy;
    copy.face_replaced=true; building=&copy; native_skin=skin_fixture;
    assert(compose_skin(&sets,&strengths,&layers,&opacity,&bank,42,&result)==&result);
    assert(seen_sets==&sets && seen_strengths==&strengths && seen_layers==&layers &&
           seen_opacity==&opacity && seen_banks==&bank && seen_model==42 && seen_result==&result);

    check_card_tint(&copy);
    uint8_t settings[8]={0}; native_strands=strand_fixture;
    set_strands(NULL,0,NULL,NULL,settings);
    assert(strand_calls==1 && settings[0]==123);
    check_pricilla_palette(&copy);

    static uint8_t donor_source[0x400], output[32];
    native_tags=tags_fixture; decorating=&copy;
    copy.donor_face.kits[Blush]=0xabc;
    FIELD(uint8_t,donor_source,0x184)=19;
    copy.sources[0]=donor_source; FIELD(uint32_t,copy.view,0x8c)=1;
    valentina_mandy_decal=1;
    assert(read_makeup_tags(3,0xabc,0xd9f1087b,output)==7 && seen_family==19);
    FIELD(uint32_t,copy.view,0x8c)=0;
    assert(read_makeup_tags(3,0xabc,0xd9f1087b,output)==7 && seen_family==3);
    assert(read_makeup_tags(4,0xdef,0xd9f1087b,output)==7 && seen_family==4);
    puts("Pricilla runtime fixtures passed: bindings, native skin, scoped strand and card palettes, donor makeup fallback.");
    return 0;
}
