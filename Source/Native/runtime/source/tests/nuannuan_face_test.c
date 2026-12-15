#undef NDEBUG
#include <assert.h>
#define CONFIG_WATCH_TEST
#include "../runtime.c"
#include "config_watch_test.h"

#ifdef STUDIO_CORE
static void arm_test_story(uint8_t *image)
{
    static _Alignas(8) uint32_t mode[19]={ [16]=Story000,[18]=Story000 };
    assert(VirtualAlloc(image+StoryModeGlobal,8,MEM_COMMIT,PAGE_READWRITE));
    FIELD(uint32_t *,image,StoryModeGlobal)=mode;
    story.image=image;
    assert(!story_check(true,100));
    for (unsigned i=1;i<StorySamples;++i)
        assert(story_check(true,100+i*StorySpacingMs)==(i+1==StorySamples));
}
#endif

static const char sample_038[]=
    "model=8050969BEB47098F\nstate=44E21C90\npreset=E6B50A84\nhead=A392AAD2\neyes=9489247F\n"
    "brows=A6506F23\nlashes=DA4D2C04\nhair=9B192BF8\nbrowColor=534012C7\nhairColor=308D35FE\n"
    "lashColor=72C83830\nskinKit=C132B33B\nteeth=9A20772D\neyeMask=ADB206B7\n";
static const char sample_stylist[]=
    "model=A91C77914AB32D95\nstate=44E21C90\npreset=13B56228\nhead=EDD4EE2E\neyes=0247D7BB\n"
    "brows=ED030E9A\nlashes=B5D23A86\nhair=64478C1F\nbrowColor=00000000\nhairColor=B5256ED9\n"
    "lashColor=72C83830\nskinKit=00000000\nteeth=9A20772D\neyeMask=ADB206B7\n";
static const char sample_minimum[]=
    "model=8765432112345678\nstate=44E21C90\npreset=13B56228\nhead=EDD4EE2E\neyes=0247D7BB\n"
    "brows=00000000\nlashes=00000000\nhair=00000000\nbrowColor=00000000\nhairColor=00000000\n"
    "lashColor=00000000\nskinKit=00000000\nteeth=00000000\neyeMask=00000000\n";
static const char sample_pricilla[]=
    "model=60C2ED33168CA0AB\nstate=44E21C90\npreset=FBC7C9A2\nhead=E4BD82D4\neyes=E56F0FF0\n"
    "brows=00000000\nlashes=00000000\nhair=9E2DD625\nbrowColor=00000000\nhairColor=00000000\n"
    "lashColor=00000000\nskinKit=00000000\nteeth=00000000\neyeMask=00000000\n";

static void parse_sample(const char *sample)
{
    assert(parse_nuannuan_face(sample,strlen(sample),&nuannuan_face));
}

static void test_config(void)
{
    parse_sample(sample_038);
    assert(nuannuan_face.model==UINT64_C(0x8050969beb47098f) && nuannuan_face.kits[Head]==0xa392aad2u);
    assert(nuannuan_face.kits[HairColour]==0x308d35feu && nuannuan_face.kits[SkinTone]==0xc132b33bu);
    parse_sample(sample_stylist);
    assert(nuannuan_face.outfit==0x13b56228u && nuannuan_face.model==UINT64_C(0xa91c77914ab32d95));
    assert(!nuannuan_face.kits[BrowColour] && !nuannuan_face.kits[SkinTone]);
    parse_sample(sample_minimum);
    assert(!nuannuan_face.kits[Hair]);

    NuanNuanFaceConfig invalid=nuannuan_face;
    size_t length=strlen(sample_038);
    assert(!parse_nuannuan_face(sample_038,length-1,&invalid) && !invalid.model && !invalid.kits[Head]);
    assert(!parse_nuannuan_face(sample_038,length+1,&invalid));
    assert(!parse_nuannuan_face(sample_038,22,&invalid));
    char changed[sizeof(sample_038)+3];
    memcpy(changed,"\xef\xbb\xbf",3);
    memcpy(changed+3,sample_038,length);
    assert(!parse_nuannuan_face(changed,length+3,&invalid));
    const struct { const char *field,*bad; } rejected[]={
        {"8050969BEB47098F","6B13B6B43F959856"},
        {"44E21C90","44E21C91"},
        {"E6B50A84","00000000"},
        {"9489247F","00000000"},
        {"9489247F","9489247f"},
        {"9489247F","A392AAD2"},
        {"9489247F","0X89247F"},
        {"eyeMask","headKit"},
    };
    for (size_t i=0;i<ARRAYSIZE(rejected);++i) {
        strcpy(changed,sample_038);
        char *value=strstr(changed,rejected[i].field);
        assert(value && strlen(rejected[i].field)==strlen(rejected[i].bad));
        memcpy(value,rejected[i].bad,strlen(rejected[i].bad));
        assert(!parse_nuannuan_face(changed,length,&invalid));
    }
    strcpy(changed,sample_038);
    changed[22]='\r';
    assert(!parse_nuannuan_face(changed,length,&invalid));
}

static void test_makeup_config(void)
{
    static const char extra[]=
        "blush=ACAC0101:0000000000000011:10101010\n"
        "eyeShadow=ACAC0202:0000000000000000:00000000\n"
        "lipstick=00000000:0000000000000000:00000000\n";
    char input[sizeof(sample_038)+sizeof(extra)];
    snprintf(input,sizeof(input),"%s%s",sample_038,extra);
    parse_sample(input);
    assert(nuannuan_face.makeup[0].kit==0xacac0101u && nuannuan_face.makeup[0].model==0x11u &&
           nuannuan_face.makeup[0].preset==0x10101010u);
    assert(nuannuan_face.makeup[1].kit==0xacac0202u && !nuannuan_face.makeup[1].model && !nuannuan_face.makeup[1].preset);
    assert(!nuannuan_face.makeup[2].kit);
    NuanNuanFaceConfig invalid;
    assert(!parse_nuannuan_face(input,strlen(input)-1,&invalid));
    char *preset=strstr(input,"10101010");
    memset(preset,'0',8);
    assert(!parse_nuannuan_face(input,strlen(input),&invalid));
    snprintf(input,sizeof(input),"%s%s",sample_038,extra);
    char *kit=strstr(input,"ACAC0101");
    memset(kit,'0',8);
    assert(!parse_nuannuan_face(input,strlen(input),&invalid));
    snprintf(input,sizeof(input),"%s%s",sample_038,extra);
    memcpy(strstr(input,"ACAC0202"),"ACAC0101",8);
    assert(!parse_nuannuan_face(input,strlen(input),&invalid));
    parse_sample(sample_038);
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) assert(!nuannuan_face.makeup[i].kit);
}

static void test_catalog(void)
{
    parse_sample(sample_038);
    _Alignas(8) uint8_t header[16]={0},rows[4][32]={0};
    uint32_t direct[]={0x333,DONOR_OUTFIT,0x444};
    uint32_t group[]={0x222,0x555};
    FIELD(uint32_t,header,4)=ARRAYSIZE(rows);
    FIELD(void *,header,8)=rows;
    FIELD(uint32_t,rows[0],0)=0x123;
    FIELD(uint32_t,rows[0],12)=ARRAYSIZE(direct);
    FIELD(void *,rows[0],16)=direct;
    FIELD(uint32_t,rows[1],0)=DONOR_OUTFIT;
    FIELD(uint32_t,rows[1],4)=group[0];
    FIELD(uint32_t,rows[1],12)=ARRAYSIZE(group);
    FIELD(void *,rows[1],16)=group;
    FIELD(uint32_t,rows[2],0)=0x456;
    FIELD(uint32_t,rows[2],4)=group[0];
    FIELD(uint32_t,rows[2],12)=ARRAYSIZE(group);
    FIELD(void *,rows[2],16)=group;
    Npc038Catalog catalog=find_npc038_candidates(header);
    assert(catalog.count==4 && !catalog.capped);
    assert(catalog.items[0].preset==0x123 && catalog.items[0].variant==DONOR_OUTFIT);
    assert(catalog.items[1].preset==DONOR_OUTFIT && catalog.items[1].variant==group[0]);
    assert(catalog.items[2].preset==DONOR_OUTFIT && !catalog.items[2].variant);
    assert(catalog.items[3].preset==DONOR_OUTFIT && catalog.items[3].variant==group[1]);
    assert(!find_npc038_candidates(NULL).count);
}

enum { Count=SlotCount, GeometryStride=0x68, DependencyStride=0x48 };
static _Alignas(8) uint8_t source[0x400], kits[Count][24], definitions[Count][128];
static _Alignas(8) uint8_t geometry[16+16*GeometryStride], dependencies[16+16*DependencyStride];
static _Alignas(8) uint8_t modifiers[Count][80];
static PartOperation operations[Count];

static void fill_fixture(void)
{
    memset(operations,0,sizeof(operations));
    memset(geometry,0x80,16);
    memset(dependencies,0x80,16);
    FIELD(uint8_t,source,0x39)=15;
    FIELD(uint32_t,source,0x350)=Count;
    FIELD(PartOperation *,source,0x358)=operations;
    FIELD(uint32_t,source,0x18c)=FIELD(uint32_t,source,0x274)=Count;
    FIELD(uint8_t *,source,0x190)=kits[0];
    FIELD(uint8_t *,source,0x278)=definitions[0];
    FIELD(uint32_t,source,0x1a8)=FIELD(uint32_t,source,0x1b8)=1;
    FIELD(uint8_t *,source,0x1b0)=geometry;
    FIELD(uint8_t *,source,0x1c0)=dependencies;
    FIELD(uint32_t,source,0x284)=Count;
    FIELD(uint8_t *,source,0x288)=modifiers[0];
    for (unsigned i=0;i<Count;++i) {
        uint32_t id=nuannuan_face.kits[i];
        if (!id) continue;
        if (i>=BrowColour && i<=HairColour) {
            operations[i]=(PartOperation){.kind=3,.index=(uint8_t)i};
            FIELD(uint32_t,modifiers[i],0)=id;
            continue;
        }
        uint32_t key=0x10+i;
        operations[i]=(PartOperation){.kind=4,.index=(uint8_t)i,.key=key};
        FIELD(uint32_t,kits[i],0)=FIELD(uint32_t,definitions[i],0x50)=id;
        FIELD(uint32_t,definitions[i],0x54)=face_category[i];
        FIELD(uint32_t,definitions[i],0x3c)=nuannuan_face.state;
        uint8_t *g=geometry+16+i*GeometryStride,*d=dependencies+16+i*DependencyStride;
        geometry[i]=dependencies[i]=(uint8_t)(key&127);
        FIELD(uint32_t,g,0)=FIELD(uint32_t,d,0)=key;
        FIELD(void *,g,8)=kits[i];
        FIELD(void *,d,8)=definitions[i];
        FIELD(unsigned,d,16)=1;
    }
    stream=(AppearanceStream){.preset_name=DONOR_OUTFIT,.look={.kit=DONOR_OUTFIT},
                              .npc038={.items={{DONOR_OUTFIT,0}},.count=1,.deadline=10000}};
}

static LookRequest pricilla_result;
static unsigned pricilla_calls;
static LookRequest *mock_model_default(LookRequest *out,uint64_t model,void *reserved)
{
    assert(model==UINT64_C(0x60c2ed33168ca0ab) && !reserved);
    ++pricilla_calls;
    return *out=pricilla_result,out;
}
static void test_pricilla_template(void)
{
    parse_sample(sample_pricilla);
    stream=(AppearanceStream){0};
    assert(studio_pricilla_template());
    assert(!resolve_studio_pricilla(mock_model_default).kit && !pricilla_calls);
    studio_pricilla_default_ready=true;
    pricilla_result=(LookRequest){.kit=0xfbc7c9a2u,.family=0x12bfefadu,.detail=3};
    ++pricilla_result.family;
    assert(!resolve_studio_pricilla(mock_model_default).kit && !stream.npc038.count);
    --pricilla_result.family;
    ++pricilla_result.kit;
    assert(!resolve_studio_pricilla(mock_model_default).kit && !stream.npc038.count);
    --pricilla_result.kit;
    for (unsigned i=0;i<3;++i) {
        const unsigned slots[]={Head,Eyes,Hair};
        ++nuannuan_face.kits[slots[i]];
        assert(!resolve_studio_pricilla(mock_model_default).kit && !stream.npc038.count);
        --nuannuan_face.kits[slots[i]];
    }
    assert(pricilla_calls==2);
    /* These synthetic details only come from the loaded source. */
    nuannuan_face.kits[Brows]=0xdead0011u;
    nuannuan_face.kits[Teeth]=0xdead0012u;
    nuannuan_face.kits[SkinTone]=0xdead0013u;
    fill_fixture();
    parse_sample(sample_pricilla);
    stream=(AppearanceStream){0};
    stream.look=resolve_studio_pricilla(mock_model_default);
    assert(pricilla_calls==3 && nuannuan_face_candidate_identity() && !stream.preset_name);
    assert(!strcmp(stream_route_name(),"cs_pricilla_pace/model-default"));
    assert(nuannuan_face_female_route(source,NULL));
    ++stream.look.family;
    assert(!nuannuan_face_candidate_identity());
    --stream.look.family;
    DonorFace face={0};
    assert(!read_donor(source,&face)); /* Material unconfirmed */
    FIELD(uint64_t,definitions[Head],0x18)=UINT64_C(0x020847eaa89941f5);
    ++FIELD(uint32_t,definitions[Hair],0x50);
    assert(!read_donor(source,&face));
    --FIELD(uint32_t,definitions[Hair],0x50);
    face=(DonorFace){0};
    assert(read_donor(source,&face) && npc038_accept_candidate(&face));
    assert(face.kits[Head]==0xe4bd82d4u && face.kits[Eyes]==0xe56f0ff0u && face.kits[Hair]==0x9e2dd625u);
    assert(face.kits[Brows]==0xdead0011u && face.kits[Teeth]==0xdead0012u && !face.kits[SkinTone]);
    face.kits[Hair]=0;
    assert(!npc038_accept_candidate(&face));
    face.kits[Hair]=0x9e2dd625u;
    DisplayCopy copy={.face_replaced=true,.hair_replaced=true,.donor_slots=1u<<Hair,.donor_face=face};
    building_render=source;
    assert(pricilla_hair_display(&copy,source));
    copy.native_makeup=true;
    assert(!display_makeup_enabled(&copy,Blush,true));
    char extended[512];
    snprintf(extended,sizeof extended,"%sblush=AA001122:0000000000000000:00000000\n"
             "eyeShadow=00000000:0000000000000000:00000000\nlipstick=00000000:0000000000000000:00000000\n",
             sample_pricilla);
    parse_sample(extended);
    assert(nuannuan_face_candidate_identity() && !display_makeup_enabled(&copy,Blush,false));
    copy.native_makeup=false;
    assert(display_makeup_enabled(&copy,Blush,false));
    parse_sample(sample_stylist);
    assert(!studio_pricilla_template() && !pricilla_hair_display(&copy,source));
    assert(!resolve_studio_pricilla(mock_model_default).kit && pricilla_calls==3);
    studio_pricilla_default_ready=false;
    building_render=NULL;
    FIELD(uint64_t,definitions[Head],0x18)=0;
}

static void test_parts(const char *sample)
{
    parse_sample(sample);
    fill_fixture();
    DonorFace face={0};
    assert(read_donor(source,&face) && npc038_accept_candidate(&face));
    assert(face.kits[Head]==nuannuan_face.kits[Head] && face.kits[Eyes]==nuannuan_face.kits[Eyes]);
    assert(face.kits[Hair]==nuannuan_face.kits[Hair] && face.kits[SkinTone]==nuannuan_face.kits[SkinTone]);
    assert(!face.skin_tone);

    uint32_t held=nuannuan_face.kits[Eyes];
    nuannuan_face.kits[Eyes]=0x12341234;
    face=(DonorFace){0};
    assert(!read_donor(source,&face) && !npc038_accept_candidate(&face));
    nuannuan_face.kits[Eyes]=held;

    FIELD(uint32_t,definitions[Eyes],0x3c)=DONOR_STATE+1;
    face=(DonorFace){0};
    assert(!read_donor(source,&face));
    FIELD(uint32_t,definitions[Eyes],0x3c)=DONOR_STATE;
    FIELD(uint32_t,definitions[Head],0x54)=face_category[Brows];
    face=(DonorFace){0};
    assert(!read_donor(source,&face));
    FIELD(uint32_t,definitions[Head],0x54)=face_category[Head];

    stream.npc038.items[0]=(Npc038Candidate){0x222,0x333};
    stream.preset_name=0x222;
    face=(DonorFace){0};
    assert(!read_donor(source,&face));
    stream.npc038.items[0].variant=DONOR_OUTFIT;
    assert(read_donor(source,&face) && npc038_accept_candidate(&face));

    if (!nuannuan_face.kits[Hair]) return;
    stream.npc038.selected=false;
    operations[HairColour].flags=1;
    face=(DonorFace){0};
    assert(read_donor(source,&face) && !npc038_accept_candidate(&face));
    assert(!face.modifiers[HairColour] && stream.npc038.best_score);
    /* The replay only follows a completed search. Missing colour stays native. */
    stream.npc038.face_only=true;
    assert(npc038_accept_candidate(&face));
    nuannuan_face.kits[Hair]=0xbadfaceu;
    face=(DonorFace){0};
    assert(read_donor(source,&face) && !npc038_accept_candidate(&face));
}

static void test_native_rig(unsigned count,uint8_t **sources,uint32_t *out)
{
    assert(count==1 && sources[0]);
    *out=37;
}

typedef struct {
    _Alignas(8) uint8_t look[0x400],kits[3][24],defs[3][128],modifiers[3][80];
    _Alignas(8) uint8_t catalog[16],row[32];
    PartOperation ops[6];
} MakeupFixture;
static MakeupFixture makeup_fixtures[4];
static const uint32_t makeup_ids[]={0xacac0101u,0xacac0202u,0xacac0303u};
static NuanNuanMakeupChoice makeup_choice(unsigned slot,unsigned source_index)
{
    return (NuanNuanMakeupChoice){.model=source_index+1,.preset=0x100u+source_index,.kit=makeup_ids[slot]};
}
static void setup_makeup_fixture(MakeupFixture *fixture,unsigned source_index)
{
    memset(fixture,0,sizeof(*fixture));
    unsigned slots=NuanNuanMakeupSlots;
    FIELD(uint8_t,fixture->look,0x39)=15;
    FIELD(uint8_t,fixture->look,0x184)=(uint8_t)(source_index+1);
    FIELD(uint32_t,fixture->look,0x310)=0x200u+source_index;
    FIELD(uint32_t,fixture->look,0x350)=slots*2;
    FIELD(PartOperation *,fixture->look,0x358)=fixture->ops;
    FIELD(uint32_t,fixture->look,0x18c)=FIELD(uint32_t,fixture->look,0x274)=slots;
    FIELD(uint8_t *,fixture->look,0x190)=fixture->kits[0];
    FIELD(uint8_t *,fixture->look,0x278)=fixture->defs[0];
    FIELD(uint32_t,fixture->look,0x284)=slots;
    FIELD(uint8_t *,fixture->look,0x288)=fixture->modifiers[0];
    for (unsigned i=0;i<slots;++i) {
        fixture->ops[i]=(PartOperation){.kind=3,.index=(uint8_t)i};
        fixture->ops[slots+i]=(PartOperation){.kind=4,.index=(uint8_t)i};
        FIELD(uint32_t,fixture->modifiers[i],0)=makeup_ids[i];
        FIELD(uint32_t,fixture->kits[i],0)=FIELD(uint32_t,fixture->defs[i],0x50)=makeup_ids[i];
        FIELD(uint32_t,fixture->defs[i],0x54)=face_category[Blush+i];
        FIELD(uint32_t,fixture->defs[i],0x3c)=DONOR_STATE;
    }
    FIELD(uint32_t,fixture->catalog,4)=1;
    FIELD(uint8_t *,fixture->catalog,8)=fixture->row;
    FIELD(uint32_t,fixture->row,0)=0x100u+source_index;
}

static bool mock_loaded, mock_available, mock_model_exists;
static unsigned released_looks,released_models;
static uint8_t *mock_sources[3];
static bool mock_lookup_model(uint64_t model,uint32_t *id)
{
    *id=(uint32_t)model;
    return mock_model_exists && model>0 && model<=ARRAYSIZE(mock_sources);
}
static bool mock_request_model(const uint32_t *id,uint16_t *word)
{
    *word=(uint16_t)*id;
    return true;
}
static bool mock_model_ready(uint32_t id) { return id && mock_loaded; }
static uint8_t *mock_catalog(uint64_t model) { return makeup_fixtures[model-1].catalog; }
static LookRequest mock_resolve(uint64_t model,uint32_t id,Npc038Candidate item)
{
    assert(model==id && !item.variant);
    return (LookRequest){.kit=item.preset,.family=id,.detail=15};
}
static LookRequest mock_request(LookRequest wanted) { return wanted; }
static uint8_t *mock_ready_source(LookRequest *look)
{
    return look->kit && mock_available ? mock_sources[look->family-1] : NULL;
}
static void mock_drop_look(LookRequest *look) { assert(look->kit); ++released_looks; look->kit=0; }
static void mock_drop_model(uint16_t *word) { assert(*word); ++released_models; *word=0; }
static const NuanNuanMakeupEngine mock_makeup_engine={
    mock_lookup_model,mock_request_model,mock_model_ready,mock_catalog,mock_resolve,mock_request,
    mock_ready_source,mock_drop_look,mock_drop_model,
};

static void test_external_makeup(void)
{
    for (unsigned i=0;i<ARRAYSIZE(makeup_fixtures);++i) setup_makeup_fixture(&makeup_fixtures[i],i);
    for (unsigned i=0;i<ARRAYSIZE(mock_sources);++i) mock_sources[i]=makeup_fixtures[i].look;
    mock_loaded=mock_available=mock_model_exists=true;
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        NuanNuanMakeupChoice choice=makeup_choice(i,i);
        NuanNuanMakeupPart result=poll_makeup_stream(&nuannuan_makeup_streams[i],i,choice,&mock_makeup_engine,1000);
        assert(result.source==mock_sources[i] && result.part.definition==makeup_fixtures[i].defs[i]);
        assert(result.modifier==makeup_fixtures[i].modifiers[i]);
    }
    NuanNuanMakeupChoice choice=makeup_choice(0,0);
    NuanNuanMakeupStream *first=&nuannuan_makeup_streams[0];
    mock_available=false;
    assert(!poll_makeup_stream(first,0,choice,&mock_makeup_engine,2000).source && first->pinned);
    assert(first->status==MakeupLoadingPreset && !released_looks && !released_models);
    mock_available=true;
    mock_sources[0]=makeup_fixtures[3].look;
    NuanNuanMakeupPart changed=poll_makeup_stream(first,0,choice,&mock_makeup_engine,2001);
    assert(changed.source==makeup_fixtures[3].look && changed.part.definition==makeup_fixtures[3].defs[0]);
    FIELD(uint32_t,makeup_fixtures[3].defs[0],0x3c)=DONOR_STATE+1;
    assert(!poll_makeup_stream(first,0,choice,&mock_makeup_engine,2002).source && first->pinned);
    assert(first->status==MakeupKitAbsent);
    mandy_render_slots[0]=(void *)(uintptr_t)42;
    retire_nuannuan_makeup(false,&mock_makeup_engine);
    assert(!released_looks && !released_models);
    mandy_render_slots[0]=RETIRED_RENDER;
    retire_nuannuan_makeup(false,&mock_makeup_engine);
    assert(!released_looks && !released_models);
    mandy_render_slots[0]=NULL;
    retire_nuannuan_makeup(true,&mock_makeup_engine);
    assert(!released_looks && !released_models);
    retire_nuannuan_makeup(false,&mock_makeup_engine);
    assert(released_looks==3 && released_models==3 && !first->pinned);

    mock_sources[0]=makeup_fixtures[0].look;
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        NuanNuanMakeupStream shared={0};
        assert(poll_makeup_stream(&shared,i,makeup_choice(i,0),&mock_makeup_engine,3000).source==mock_sources[0]);
        reset_makeup_stream(&shared,&mock_makeup_engine);
    }

    NuanNuanMakeupStream missing={0};
    choice=makeup_choice(0,0);
    FIELD(uint32_t,makeup_fixtures[0].defs[0],0x54)=face_category[EyeShadow];
    assert(!poll_makeup_stream(&missing,0,choice,&mock_makeup_engine,4000).source);
    assert(!poll_makeup_stream(&missing,0,choice,&mock_makeup_engine,4251).source);
    assert(missing.status==MakeupKitAbsent && !missing.look.kit && !missing.word);
    FIELD(uint32_t,makeup_fixtures[0].defs[0],0x54)=face_category[Blush];
    assert(!read_requested_makeup(mock_sources[0],Blush,makeup_ids[1]).source);

    NuanNuanMakeupStream offline={0};
    mock_model_exists=false;
    assert(!poll_makeup_stream(&offline,0,choice,&mock_makeup_engine,5000).source);
    assert(offline.status==MakeupModelUnavailable && !offline.word);
    mock_model_exists=true;
    mock_loaded=false;
    offline=(NuanNuanMakeupStream){0};
    assert(!poll_makeup_stream(&offline,0,choice,&mock_makeup_engine,5000).source);
    assert(offline.status==MakeupLoadingModel && offline.word);
    assert(!poll_makeup_stream(&offline,0,choice,&mock_makeup_engine,20001).source);
    assert(offline.status==MakeupModelUnavailable && !offline.word);
    mock_loaded=true;
    mock_available=false;
    offline=(NuanNuanMakeupStream){0};
    assert(!poll_makeup_stream(&offline,0,choice,&mock_makeup_engine,23000).source);
    assert(offline.status==MakeupLoadingPreset);
    assert(!poll_makeup_stream(&offline,0,choice,&mock_makeup_engine,29001).source);
    assert(!poll_makeup_stream(&offline,0,choice,&mock_makeup_engine,29300).source);
    assert(offline.status==MakeupPresetUnavailable && !offline.word);
    offline=(NuanNuanMakeupStream){0};
    choice.preset+=100;
    assert(!poll_makeup_stream(&offline,0,choice,&mock_makeup_engine,30000).source);
    assert(offline.status==MakeupPresetAbsent);
}

static unsigned actual_tag_family;
static uint8_t test_makeup_tags(unsigned family,uint32_t kit,uint32_t tag,uint8_t *out)
{
    (void)kit;
    (void)tag;
    (void)out;
    actual_tag_family=family;
    return 1;
}

static void configure_makeup_copy(DonorFace *face,bool shared)
{
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        unsigned source_index=shared ? 0 : i, slot=Blush+i;
        nuannuan_face.makeup[i]=makeup_choice(i,source_index);
        NuanNuanMakeupPart part=read_requested_makeup(makeup_fixtures[source_index].look,slot,makeup_ids[i]);
        assert(part.source && part.part.definition);
        face->kits[slot]=makeup_ids[i];
        face->parts[slot]=part.part;
        face->modifiers[slot]=part.modifier;
        face->makeup_sources[i]=part.source;
    }
}

static void test_local_makeup(void)
{
    parse_sample(sample_minimum);
    nuannuan_face.kits[Blush]=makeup_ids[0];
    fill_fixture();
    nuannuan_face.kits[Blush]=0;
    DonorFace face={0};
    assert(read_donor(source,&face) && face.kits[Blush]==makeup_ids[0]);
    DisplayCopy legacy={0};
    assert(!display_makeup_enabled(&legacy,Blush,false) && display_makeup_enabled(&legacy,Blush,true));
    nuannuan_face.makeup[0]=(NuanNuanMakeupChoice){.kit=makeup_ids[0]};
    assert(display_makeup_enabled(&legacy,Blush,false));
    face=(DonorFace){0};
    assert(read_donor(source,&face) && npc038_accept_candidate(&face) && face.kits[Blush]==makeup_ids[0]);
    nuannuan_face.makeup[0].kit=makeup_ids[1];
    stream.npc038.selected=false;
    face=(DonorFace){0};
    assert(read_donor(source,&face) && !face.kits[Blush] && !npc038_accept_candidate(&face));
    assert(stream.npc038.best_score);
    stream.npc038.face_only=true;
    assert(npc038_accept_candidate(&face));
    nuannuan_face.makeup[0]=makeup_choice(0,0);
    face=(DonorFace){0};
    assert(read_donor(source,&face) && !face.kits[Blush] && !face.modifiers[Blush]);
}

static void test_render(void)
{
    parse_sample(sample_minimum);
    fill_fixture();
    DonorFace face={0};
    assert(read_donor(source,&face) && npc038_accept_candidate(&face));
    _Alignas(8) uint8_t view[ViewBytes]={0}, saved[ViewBytes];
    _Alignas(8) uint8_t native_source[0x400]={0}, shirt_kit[24]={0}, shirt_definition[128]={0};
    _Alignas(8) uint8_t native_makeup[80]={0}, shirt_geometry[128]={0};
    RenderPart rows[3]={face.parts[Head],face.parts[Eyes],
        {.definition=shirt_definition,.kit=shirt_kit,.geometry=shirt_geometry,.dependencies=face.parts[Eyes].dependencies}};
    uint8_t *sources[]={native_source},lod[]={0},*native_mods[]={native_makeup};
    FIELD(uint32_t,native_makeup,0)=0x444fd895;
    FIELD(uint32_t,shirt_definition,0x50)=FIELD(uint32_t,shirt_kit,0)=0x12341234;
    FIELD(uint32_t,view,0x8c)=FIELD(uint32_t,view,0x234)=1;
    FIELD(uint8_t **,view,0x90)=sources;
    FIELD(uint8_t *,view,0x238)=lod;
    FIELD(uint32_t,view,0x98)=ARRAYSIZE(rows);
    FIELD(RenderPart *,view,0xa0)=rows;
    FIELD(uint32_t,view,0x1fc)=ARRAYSIZE(native_mods);
    FIELD(uint8_t **,view,0x200)=native_mods;
    memcpy(saved,view,sizeof(saved));

    FIELD(uint8_t,source,0x184)=1;
    FIELD(uint8_t,native_source,0x184)=0;
    assert(!nuannuan_face_female_route(source,view));
    FIELD(uint8_t,native_source,0x184)=1;
    assert(nuannuan_face_female_route(source,view));
    FIELD(uint8_t,source,0x184)=255;
    FIELD(uint8_t,native_source,0x184)=255;
    assert(!nuannuan_face_female_route(source,view));

    read_native_rig=test_native_rig;
    face.skin=kits[Head];
    DisplayCopy copy={.hair_mode=MandyDefault,.native_look={.kit=0xc3705dc9}};
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(copy.face_replaced && !copy.hair_replaced && !copy.body_mask);
    assert(copy.modifiers[0]==native_makeup && !copy.donor_face.skin_tone);
    assert(!memcmp(&copy.groups[0][2],&rows[2],sizeof(rows[2])) && !memcmp(saved,view,sizeof(saved)));

    /* Cross-source items use their own dictionary and banks, preserving
       the face dictionary and native rig inputs. Explicit wins over default. */
    configure_makeup_copy(&face,false);
    InterlockedExchange(&valentina_makeup,0);
    TagBucket tags, original_tags;
    memset(&tags,0,sizeof(tags));
    memset(tags.ctrl,0x80,sizeof(tags.ctrl));
    unsigned tag_count=0;
    assert(insert_tag(&tags,1,Npc038ToneTag,0x12345678u,&tag_count));
    assert(insert_tag(&tags,1,0xabcd1234u,0x77,&tag_count));
    original_tags=tags;
    FIELD(uint32_t,view,0x208)=1;
    FIELD(uint32_t,view,0x20c)=tag_count;
    FIELD(TagBucket *,view,0x210)=&tags;
    memcpy(saved,view,sizeof(saved));
    face.skin_tone=studio_tones[StudioWarmTone].tone;
    face.skin_tone_origin=StudioWarmTone;
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(effective_studio_tone(&copy)==0xb26c42a5u && copy.original_tone_found && copy.original_tone==0x12345678u);
    assert(FIELD(TagBucket *,copy.view,0x210)==copy.tags && FIELD(TagBucket *,copy.decal_view,0x210)==copy.tags);
    assert(copy.tags[0].entry[copy.tone_slot].value==0xb26c42a5u && copy.tags[0].entry[1].value==0x77);
    assert(!memcmp(&original_tags,&tags,sizeof(tags)));
    _Alignas(8) uint8_t render[Npc038RenderColours+sizeof(Npc038RenderSkin)]={0};
    FIELD(uint32_t,render,Npc038RenderColours+12)=face.skin_tone;
    char tone_message[208];
    describe_npc038_tone(&copy,render,tone_message,sizeof(tone_message));
    assert(strstr(tone_message,"toneView=b26c42a5 toneRender=b26c42a5") && strstr(tone_message,"toneStatus=verified-native-view"));
    assert(FIELD(uint32_t,copy.view,0x8c)==5 && native_display_source_count(&copy)==1);
    assert(copy.sources[0]==native_source && copy.sources[1]==source);
    native_tags=test_makeup_tags;
    decorating=&copy;
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) {
        assert(copy.donor_slots&(1u<<(Blush+i)));
        assert(copy.sources[2+i]==makeup_fixtures[i].look && copy.makeup_source[i]==2+i);
        assert(copy.groups[1][i].source==2+i && copy.groups[1][i].definition==makeup_fixtures[i].defs[i]);
        assert(has_layer(copy.banks,FIELD(uint32_t,copy.view,0x244),0x200u+i));
        assert(read_makeup_tags(7,makeup_ids[i],0xd9f1087b,NULL)==1 && actual_tag_family==i+1);
    }
    decorating=NULL;
    assert(!memcmp(saved,view,sizeof(saved)) && copy.face_replaced && !copy.hair_replaced);
    publish_makeup_sources(&face);
    assert(saved_makeup_current(&copy.donor_face));
    publish_makeup_sources(NULL);
    assert(!saved_makeup_current(&copy.donor_face));
    DonorFace preview=copy.donor_face;
    inherit_studio_tone(&preview,&copy);
    assert(preview.skin_tone==face.skin_tone && preview.skin_tone_origin==StudioWarmTone);
    refresh_preview_makeup(&preview);
    assert(!preview.parts[Blush].definition && !preview.kits[Blush] && preview.kits[Head]==face.kits[Head]);

    configure_makeup_copy(&face,true);
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(FIELD(uint32_t,copy.view,0x8c)==3 && FIELD(uint32_t,copy.view,0x244)==1);
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) assert(copy.makeup_source[i]==2);

    unsigned bank_count=0, face_bank_count=0;
    copy.sources[MaxSources]=source;
    assert(append_makeup_sources(&copy,&face,MaxSources,&bank_count,&face_bank_count)==ARRAYSIZE(copy.sources));
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i)
        assert(!face.parts[Blush+i].definition && !face.makeup_sources[i] && copy.makeup_source[i]==MaxSources);
    assert(!bank_count && !face_bank_count);
    configure_makeup_copy(&face,false);
    memset(copy.banks,0,sizeof(copy.banks));
    bank_count=MaxViewBanks;
    assert(append_makeup_sources(&copy,&face,1,&bank_count,&face_bank_count)==2);
    for (unsigned i=0;i<NuanNuanMakeupSlots;++i) assert(!face.parts[Blush+i].definition);
    assert(bank_count==MaxViewBanks);
    InterlockedExchange(&valentina_makeup,1);

    /* A live application uses the native kit and modifier exclusively. An empty
       native slot stays empty even when its explicit template is still loaded. */
    configure_makeup_copy(&face,false);
    _Alignas(8) uint8_t blush_kit[24]={0}, blush_definition[128]={0};
    FIELD(uint32_t,blush_kit,0)=FIELD(uint32_t,blush_definition,0x50)=FIELD(uint32_t,native_makeup,0);
    FIELD(uint32_t,blush_definition,0x54)=face_category[Blush];
    RenderPart blush={.definition=blush_definition,.kit=blush_kit};
    FIELD(RenderPart *,view,0xa8)=&blush;
    FIELD(uint32_t,view,0x98)=4;
    copy.native_makeup=true;
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(effective_studio_tone(&copy)==0xb26c42a5u);
    assert(FIELD(uint32_t,copy.view,0x8c)==2 && FIELD(uint32_t,copy.view,0x98)==4);
    assert(!memcmp(&copy.groups[1][0],&blush,sizeof(blush)));
    assert(copy.modifiers[0]==native_makeup && FIELD(uint32_t,copy.view,0x1fc)==1);
    assert(copy.face_replaced && copy.groups[0][0].kit==face.parts[Head].kit);
    assert(!memcmp(&copy.groups[0][2],&rows[2],sizeof(rows[2])));
    assert(!(copy.donor_slots&((1u<<Blush)|(1u<<EyeShadow)|(1u<<Lipstick))));
    assert(nuannuan_face.makeup[0].kit && nuannuan_face.makeup[1].kit && nuannuan_face.makeup[2].kit);
    decorating=&copy;
    assert(read_makeup_tags(7,makeup_ids[0],0xd9f1087b,NULL)==1 && actual_tag_family==7);
    decorating=NULL;

    FIELD(uint32_t,view,0x98)=3;
    FIELD(uint32_t,view,0x1fc)=0;
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(FIELD(uint32_t,copy.view,0x98)==3 && FIELD(uint32_t,copy.view,0x1fc)==0);
    copy.native_makeup=false;
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(FIELD(uint32_t,copy.view,0x98)==6 && FIELD(uint32_t,copy.view,0x1fc)==3);

    /* Restore the player's implicit or explicit old tone with the native
       view, and keep tags untouched when a new view cannot be validated. */
    unsigned old_tone_slot=copy.tone_slot;
    face.skin_tone=0;
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(!effective_studio_tone(&copy) && FIELD(TagBucket *,copy.view,0x210)==&tags);
    assert(tags.entry[old_tone_slot].value==0x12345678u);
    face.skin_tone=0x1fd86488;
    tags.ctrl[old_tone_slot]=0x80;
    tags.entry[old_tone_slot].key=0;
    tags.entry[old_tone_slot].value=0;
    FIELD(uint32_t,view,0x20c)=tag_count-1;
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(!copy.original_tone_found && effective_studio_tone(&copy)==0x1fd86488u);
    assert(FIELD(uint32_t,copy.view,0x20c)==tag_count && FIELD(uint32_t,view,0x20c)==tag_count-1);
    FIELD(uint32_t,view,0x20c)=0;
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(!effective_studio_tone(&copy) && !strcmp(copy.tone_fallback,"invalid-native-tags"));
    assert(FIELD(TagBucket *,copy.view,0x210)==&tags);
    inherit_studio_tone(&preview,&copy);
    assert(!preview.skin_tone && preview.skin_tone_origin==Npc038OriginalTone);
    _aligned_free(copy.tags);
}

static void put_palette_fixture(const char *text)
{
    DWORD written=0;
    HANDLE file=CreateFileW(studio_palette_path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(file!=INVALID_HANDLE_VALUE);
    assert(WriteFile(file,text,(DWORD)strlen(text),&written,NULL) && written==strlen(text));
    assert(CloseHandle(file));
}

static void test_studio_hair(const char *sample)
{
    parse_sample(sample);
    fill_fixture();
    DonorFace face={0};
    assert(read_donor(source,&face) && npc038_accept_candidate(&face));
    assert(studio_groom_ready(&face));
    read_native_rig=test_native_rig;
    face.skin=kits[Head];
    _Alignas(8) uint8_t view[ViewBytes]={0},saved[ViewBytes],native_source[0x400]={0};
    _Alignas(8) uint8_t cut[24]={0},cut_def[128]={0},colour[80]={0},colour_def[128]={0},makeup[80]={0};
    FIELD(uint32_t,cut,0)=FIELD(uint32_t,cut_def,0x50)=0xe5b081a3u;
    FIELD(uint32_t,cut_def,0x54)=face_category[Hair];
    FIELD(uint32_t,cut_def,0x3c)=0x44e21c90u;
    FIELD(uint32_t,colour,0)=FIELD(uint32_t,colour_def,0x50)=0x6478eda0u;
    FIELD(uint32_t,colour_def,0x54)=face_category[HairColour];
    FIELD(uint32_t,makeup,0)=0x444fd895u;
    RenderPart rows[3]={face.parts[Head],face.parts[Eyes],face.parts[Hair]};
    rows[2].kit=cut;
    rows[2].definition=cut_def;
    RenderPart tint={.kit=colour,.definition=colour_def};
    uint8_t *sources[]={native_source},lod[]={0},*native_mods[]={colour,makeup};
    FIELD(uint32_t,view,0x8c)=FIELD(uint32_t,view,0x234)=1;
    FIELD(uint8_t **,view,0x90)=sources;
    FIELD(uint8_t *,view,0x238)=lod;
    FIELD(uint32_t,view,0x98)=4;
    FIELD(RenderPart *,view,0xa0)=rows;
    FIELD(RenderPart *,view,0xa8)=&tint;
    FIELD(uint32_t,view,0x1fc)=ARRAYSIZE(native_mods);
    FIELD(uint8_t **,view,0x200)=native_mods;
    memcpy(saved,view,sizeof(saved));
    const HairLook native=read_hair(view);
    assert(native.kit==0xe5b081a3u && native.colour==0x6478eda0u && selected_hair(native));
    DisplayCopy anchor={.native_look=native,.hair_mode=PreviewHair};
    DisplayCopy copy={.native_look=native,.native_makeup=true};
    InterlockedExchange(&valentina_hair_on,1);
    assert(valentina_hair_mode(StoryHair)==MandyDefault);
    assert(studio_shop_hair(&anchor,native,true,false,false,true)==MandyDefault);
    HairLook trial=native;
    trial.kit=stock_kit;
    assert(studio_shop_hair(&anchor,trial,true,false,false,true)==PreviewHair);
    assert(studio_shop_hair(&anchor,trial,true,true,false,true)==MandyDefault);
    assert(studio_shop_hair(&anchor,trial,true,false,true,true)==MandyDefault);
    assert(studio_shop_hair(&anchor,trial,false,false,false,true)==MandyDefault);
    trial=native;
    trial.colour=stock_dye;
    assert(studio_shop_hair(&anchor,trial,true,false,false,true)==PreviewHair);
    assert(studio_shop_hair(&anchor,trial,true,false,false,false)==MandyDefault);
    trial.state=0xc9da2588u;
    assert(studio_shop_hair(&anchor,trial,true,false,false,true)==MandyDefault);
    copy.hair_mode=studio_shop_hair(&anchor,native,true,false,false,true);
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(copy.face_replaced && copy.hair_replaced && copy.groups[0][2].kit==face.parts[Hair].kit);
    assert(copy.modifiers[0]==face.modifiers[HairColour] && copy.modifiers[1]==makeup);
    assert(!memcmp(saved,view,sizeof(saved)) && rows[2].kit==cut && native_mods[0]==colour);
    copy.hair_mode=PreviewHair;
    assert(!copy_for_drawing(&copy,view,source,&face,false));
    assert(!copy.hair_replaced && copy.groups[0][2].kit==cut && copy.modifiers[0]==colour);
    InterlockedExchange(&valentina_hair_on,0);
    assert(valentina_hair_mode(StoryHair)==PlayerHair);
    copy.hair_mode=studio_shop_hair(&anchor,native,true,false,false,true);
    assert(copy.hair_mode==PlayerHair && !copy_for_drawing(&copy,view,source,&face,false) && !copy.hair_replaced);
    InterlockedExchange(&valentina_hair_on,1);
    copy.hair_mode=valentina_hair_mode(StoryHair);
    assert(!copy_for_drawing(&copy,view,source,&face,false) && copy.hair_replaced);
    FIELD(uint32_t,view,0x98)=3;
    bool seen=true;
    assert(read_hair_with_colour(view,&seen).colour==stock_dye && !seen);
    FIELD(uint32_t,view,0x98)=4;
    rows[2].geometry=NULL;
    copy.native_look=read_hair(view);
    assert(!copy.native_look.kit && !copy_for_drawing(&copy,view,source,&face,false) && !copy.hair_replaced);
    rows[2].geometry=face.parts[Hair].geometry;
    copy.native_look=native;
    face.parts[Hair].dependencies=NULL;
    assert(!studio_groom_ready(&face) && !copy_for_drawing(&copy,view,source,&face,false));
    assert(!copy.hair_replaced && copy.modifiers[0]==colour && copy.modifiers[1]==makeup);
    parse_sample(sample_minimum);
    assert(valentina_hair_mode(StoryHair)==PlayerHair && valentina_hair_mode(PreviewHair)==PlayerHair);
    puts("Hair fixture passed: story and wardrobe clone, true cut and dye, absent dye, Home, hidden hair, unavailable resources.");
}

static void test_studio_palette(void)
{
    enum { ToneRegistryRva=0xa9d61e0, ToneBucketCount=31 };
    uint8_t *image=VirtualAlloc(NULL,ToneRegistryRva+16,MEM_RESERVE,PAGE_READWRITE);
    assert(image && VirtualAlloc(image+ToneRegistryRva,16,MEM_COMMIT,PAGE_READWRITE));
    appearance_game=image;
    StudioToneEntry entries[StudioToneCount]={0};
    const StudioToneEntry *buckets[ToneBucketCount]={0};
    const uint32_t expected[]={0,0xc9575610u,0x93a4f0efu,0xa08e070bu,0xb26c42a5u,0xd9bacea1u,0x1fd86488u};
    const uint32_t indices[]={0,27,28,59,117,18,100};
    _Static_assert(ARRAYSIZE(expected)==StudioToneCount && ARRAYSIZE(indices)==StudioToneCount,"palette test count");
    for (unsigned i=1;i<StudioToneCount;++i) {
        unsigned bucket=expected[i]%ToneBucketCount;
        entries[i]=(StudioToneEntry){.name=expected[i],.index=indices[i],.next=buckets[bucket]};
        buckets[bucket]=&entries[i];
        assert(studio_tones[i].tone==expected[i] && studio_tones[i].index==indices[i]);
    }
    FIELD(const StudioToneEntry **,image,ToneRegistryRva)=buckets;
    FIELD(unsigned,image,ToneRegistryRva+8)=ToneBucketCount;
    assert(registered_studio_tone(&studio_tones[StudioWarmTone]));
    assert(!registered_studio_tone(&studio_tones[Npc038OriginalTone]));
    assert(!exact_studio_tone(&studio_tones[StudioWarmTone],buckets,0));
    assert(parse_studio_palette("preset=mandy\r\n",14)==StudioMandyTone);
    assert(parse_studio_palette("preset=light\0x",14)==StudioPaletteInvalid);
    assert(parse_studio_palette("preset=1ED4AB90",15)==StudioPaletteInvalid);
    assert(parse_studio_palette("preset=legacy-mandy\n",20)==StudioPaletteLegacy);

    wchar_t temp[MAX_PATH];
    DWORD len=GetTempPathW(ARRAYSIZE(temp),temp);
    assert(len && len<ARRAYSIZE(temp) && GetTempFileNameW(temp,L"vsp",0,studio_palette_path));
    assert(DeleteFileW(studio_palette_path));
    assert(read_studio_palette(studio_palette_path,&(bool){false})==StudioPaletteMissing);
    DonorFace face={.skin_tone=Npc038NativeTone};
    assert(!strcmp(select_studio_tone(&face,StudioWarmTone,false,registered_studio_tone),"fallback-layout"));
    assert(!face.skin_tone);
    studio_tone_registry_ready=true;
    ULONGLONG now=1000;
    for (unsigned i=0;i<StudioToneCount;++i) {
        char text[32];
        snprintf(text,sizeof(text),"preset=%s\n",studio_tones[i].name);
        put_palette_fixture(text);
        if (i) {
            deliver_change(PaletteFile,studio_palette_path,now);
            choose_studio_tone(&face,now-1);
            assert(face.skin_tone==expected[i-1]);
        }
        choose_studio_tone(&face,now);
        assert(face.skin_tone==expected[i] && face.skin_tone_origin==(enum Npc038SkinOrigin)i);
        now+=1000;
    }
    for (unsigned i=0;i<10000;++i) poll_studio_palette(now+i*1000);
    assert(config_watch.file[PaletteFile].attempts==StudioToneCount);
    put_palette_fixture("preset=warm\n");
    HANDLE writer=CreateFileW(studio_palette_path,GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(writer!=INVALID_HANDLE_VALUE);
    deliver_change(PaletteFile,studio_palette_path,now);
    choose_studio_tone(&face,now);
    assert(face.skin_tone_origin==StudioBrightTone && CloseHandle(writer));
    choose_studio_tone(&face,now+=120);
    assert(face.skin_tone_origin==StudioWarmTone);
    puts("palette: 10000 idle ticks 0 extra reads, exclusive lock retained previous render and recovered");
    put_palette_fixture("preset=bright\n");
    deliver_change(PaletteFile,studio_palette_path,now+=500);
    choose_studio_tone(&face,now);
    assert(face.skin_tone_origin==StudioBrightTone);
    entries[StudioBrightTone].index++;
    choose_studio_tone(&face,now);
    assert(!face.skin_tone && face.skin_tone_origin==Npc038OriginalTone);
    put_palette_fixture("preset=legacy-mandy\n");
    deliver_change(PaletteFile,studio_palette_path,now+1000);
    choose_studio_tone(&face,now+=1000);
    assert(!face.skin_tone && studio_palette_requested==StudioPaletteLegacy);
    put_palette_fixture("preset=00FF0000\n");
    deliver_change(PaletteFile,studio_palette_path,now+1000);
    choose_studio_tone(&face,now+=1000);
    assert(!face.skin_tone && studio_palette_requested==StudioPaletteInvalid);
    assert(DeleteFileW(studio_palette_path));
    deliver_change(PaletteFile,studio_palette_path,now+1000);
    choose_studio_tone(&face,now+=1000);
    assert(!face.skin_tone && studio_palette_requested==StudioPaletteMissing);
    close_test_watch();
    assert(VirtualFree(image,0,MEM_RELEASE));
    appearance_game=NULL;
    studio_tone_registry_ready=false;
    studio_palette_path[0]=L'\0';

    shops[0]=(ShopWardrobe){.handle=37,.ped=(uint8_t *)(uintptr_t)1,.touched=100,.applied=true};
    shops[1]=(ShopWardrobe){.handle=38,.ped=(uint8_t *)(uintptr_t)2,.touched=101,.applied=false};
    refresh_studio_palette_shops(200);
    refresh_studio_hair_shops(220);
    assert(shops[0].hair_retry_until==3220 && !shops[1].hair_retry_until);
    assert(shops[0].handle==37 && shops[0].touched==100 && shops[0].applied && shops[0].palette_retry_until==30200);
    assert(shops[1].handle==38 && !shops[1].applied && !shops[1].palette_retry_until);
    memset(shops,0,sizeof(shops));
}

#if !defined(FACE_CORE) || defined(STUDIO_CORE)
static void test_native_makeup_session(void)
{
    enum { FirstWearer=0x60001, NextWearer=0x60002, LocalPedRva=0xab56e38 };
    _Alignas(8) uint8_t ped[0xa0]={0}, model[0x68]={0};
    uint8_t *image=VirtualAlloc(NULL,LocalPedRva+sizeof(ped),MEM_RESERVE,PAGE_READWRITE);
    assert(image && VirtualAlloc(image+LocalPedRva,sizeof(ped),MEM_COMMIT,PAGE_READWRITE));
    appearance_game=image;
    FIELD(uint8_t *,image,LocalPedRva)=ped;
    FIELD(uint8_t *,ped,0x20)=model;
    FIELD(uint64_t,model,0x60)=LUCIA_MODEL;
    FIELD(uint32_t,ped,0x9c)=FirstWearer;
#ifdef STUDIO_CORE
    arm_test_story(image);
#endif
    assert(!NuanNuanNativeMakeupV1(0,0) && !NuanNuanNativeMakeupV1(1,FirstWearer));
    InterlockedExchange(&native_makeup_ready,1);
    assert(NuanNuanNativeMakeupV1(0,0) && NuanNuanNativeMakeupV1(0,FirstWearer));
    assert(!NuanNuanNativeMakeupV1(1,NextWearer) && !NuanNuanNativeMakeupV1(1,0));
    assert(!NuanNuanNativeMakeupV1(3,FirstWearer));
    assert(NuanNuanNativeMakeupV1(1,FirstWearer)==1 && NuanNuanNativeMakeupV1(1,FirstWearer)==2);
    assert(native_makeup_for(FirstWearer) && !native_makeup_for(NextWearer));
    assert(!NuanNuanNativeMakeupV1(2,NextWearer) && native_makeup_for(FirstWearer));
    assert(NuanNuanNativeMakeupV1(2,FirstWearer)==1 && NuanNuanNativeMakeupV1(2,FirstWearer)==2);
    assert(!native_makeup_for(FirstWearer));
    nuannuan_face.model=0;
    assert(NuanNuanNativeMakeupV1(1,FirstWearer)==1 && NuanNuanNativeMakeupV1(3,FirstWearer)==1);
    drop_previous_native_makeup(0);
    drop_previous_native_makeup(FirstWearer);
    assert(native_makeup_for(FirstWearer));
    FIELD(uint32_t,ped,0x9c)=NextWearer;
    drop_previous_native_makeup(NextWearer);
    assert(!native_makeup_for(FirstWearer) && !native_makeup_for(NextWearer));
    assert(NuanNuanNativeMakeupV1(1,NextWearer)==1 && NuanNuanNativeMakeupV1(3,NextWearer)==1);
    FIELD(uint64_t,model,0x60)=JASON_MODEL;
    assert(!NuanNuanNativeMakeupV1(0,NextWearer) && !NuanNuanNativeMakeupV1(3,NextWearer));
#ifdef STUDIO_CORE
    FIELD(uint8_t *,image,LocalPedRva)=NULL;
    assert(!story_ready());
    story.image=NULL;
#endif
    assert(VirtualFree(image,0,MEM_RELEASE));
}

#endif

static void test_face_templates(void)
{
    test_config();
    test_makeup_config();
    test_catalog();
    test_pricilla_template();
    test_parts(sample_038);
    test_parts(sample_stylist);
    test_parts(sample_minimum);
    test_local_makeup();
    test_external_makeup();
    test_render();
    test_studio_hair(sample_stylist);
    test_studio_hair(sample_038);
    test_studio_palette();
}

#ifndef FACE_CORE
int main(void)
{
    test_face_templates();
    test_native_makeup_session();
    puts("NuanNuanFace fixtures passed: face matching, native and donor makeup, render lifetime, seven skin presets, live palette polling, wardrobe preservation and shop refresh.");
    return 0;
}
#endif
