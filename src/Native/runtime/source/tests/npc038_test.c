#undef NDEBUG
#include <assert.h>
#include "../runtime.c"

static void test_catalog(void)
{
    _Alignas(8) uint8_t catalog[16]={0}, rows[3][32]={0};
    uint32_t unrelated[]={0x111}, same_group[]={0x333,DONOR_OUTFIT,0x444,0x333};
    FIELD(uint32_t,catalog,4)=ARRAYSIZE(rows);
    FIELD(uint8_t *,catalog,8)=rows[0];
    FIELD(uint32_t,rows[0],0)=0x111;
    FIELD(uint32_t,rows[0],4)=0x110;
    FIELD(uint32_t,rows[0],12)=ARRAYSIZE(unrelated);
    FIELD(uint32_t *,rows[0],16)=unrelated;
    FIELD(uint32_t,rows[1],0)=0x222;
    FIELD(uint32_t,rows[1],4)=0x333;
    FIELD(uint32_t,rows[1],12)=ARRAYSIZE(same_group);
    FIELD(uint32_t *,rows[1],16)=same_group;
    FIELD(uint32_t,rows[2],0)=0x555;
    FIELD(uint32_t,rows[2],12)=1;
    FIELD(uint32_t *,rows[2],16)=(void *)(uintptr_t)1;

    Npc038Catalog list=find_npc038_candidates(catalog);
    assert(list.count==4 && list.items[0].preset==0x222 && list.items[0].variant==DONOR_OUTFIT);
    assert(list.items[1].variant==0x333 && list.items[2].variant==0x444 && !list.items[3].variant);
    same_group[1]=0x999;
    assert(!find_npc038_candidates(catalog).count);
    FIELD(uint32_t,rows[2],0)=DONOR_OUTFIT;
    list=find_npc038_candidates(catalog);
    assert(list.count==1 && list.items[0].preset==DONOR_OUTFIT && !list.items[0].variant);
    FIELD(uint8_t *,catalog,8)=(void *)(uintptr_t)1;
    assert(!find_npc038_candidates(catalog).count);
    assert(!find_npc038_candidates((const void *)(uintptr_t)1).count);
}

enum { FixtureParts=10, GeometryStride=0x68, DependencyStride=0x48 };
static _Alignas(8) uint8_t fixture_source[0x400];
static _Alignas(8) uint8_t fixture_kits[FixtureParts][24], fixture_definitions[FixtureParts][128];
static _Alignas(8) uint8_t fixture_geometry[16+16*GeometryStride], fixture_dependencies[16+16*DependencyStride];
static _Alignas(8) uint8_t fixture_modifiers[2][80];
static PartOperation fixture_operations[16];

static void fixture_part(unsigned index,unsigned slot,uint32_t kit,uint32_t definition,uint32_t state,uint32_t key)
{
    fixture_operations[index]=(PartOperation){.kind=4,.index=(uint8_t)index,.key=key};
    FIELD(uint32_t,fixture_kits[index],0)=kit;
    FIELD(uint32_t,fixture_definitions[index],0x50)=definition;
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

static DonorFace test_parts(void)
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
    fixture_part(0,Head,0xe4bd82d4,0xa392aad2,DONOR_STATE,0xa392aad2);
    fixture_part(1,Eyes,0x9489247f,0x9489247f,DONOR_STATE,0x12);
    fixture_part(2,Head,0xa392aad2,0xa392aad2,DONOR_STATE,0x13);
    fixture_part(3,Brows,0xa6506f23,0xa6506f23,DONOR_STATE,0x14);
    fixture_part(4,Lashes,0xda4d2c04,0xda4d2c04,DONOR_STATE+1,0x15);
    fixture_part(5,Hair,0x9b192bf8,0x9b192bf8,DONOR_STATE,0x16);
    fixture_part(6,Blush,0,0,DONOR_STATE,0x17);
    fixture_part(7,SkinTone,0xc132b33b,0xc132b33b,DONOR_STATE,0x18);
    FIELD(uint64_t,fixture_definitions[2],0x18)=UINT64_C(0xc2baa485578f11c7);
    fixture_operations[8]=(PartOperation){.kind=3,.index=0,.key=0x308d35fe};
    fixture_operations[9]=(PartOperation){.kind=3,.index=1,.key=0x20};
    FIELD(uint32_t,fixture_modifiers[0],0)=0x5cfdba06;
    FIELD(uint32_t,fixture_modifiers[1],0)=0x308d35fe;

    DonorFace face={0};
    assert(read_donor(fixture_source,&face));
    assert(face.parts[Head].definition==fixture_definitions[2]);
    assert(face.kits[Head]==0xa392aad2 && face.kits[Eyes]==0x9489247f);
    assert(face.kits[Brows]==0xa6506f23 && face.kits[Hair]==0x9b192bf8);
    assert(!face.parts[Lashes].definition && !face.parts[Blush].definition);
    assert(face.kits[SkinTone]==0xc132b33b && !face.modifiers[SkinTone]);
    assert(face.modifiers[HairColour]==fixture_modifiers[1]);

    fixture_operations[2].flags=1;
    DonorFace wrong_head={0};
    assert(!read_donor(fixture_source,&wrong_head) && !wrong_head.parts[Head].definition);
    fixture_operations[2].flags=0;
    FIELD(uint32_t,fixture_kits[1],0)=0xe56f0ff0;
    DonorFace wrong_eyes={0};
    assert(!read_donor(fixture_source,&wrong_eyes) && !wrong_eyes.parts[Eyes].definition);
    FIELD(uint32_t,fixture_kits[1],0)=0x9489247f;
    return face;
}

static void test_fallback(DonorFace face)
{
    const Npc038Catalog catalog={.items={{DONOR_OUTFIT,0x10},{DONOR_OUTFIT,0x11},{DONOR_OUTFIT,0}},.count=3,.deadline=5000};
    stream.npc038=catalog;
    stream.preset_name=DONOR_OUTFIT;
    DonorFace weaker={0};
    weaker.kits[Head]=face.kits[Head];
    weaker.kits[Eyes]=face.kits[Eyes];
    weaker.parts[EyeCaps].definition=fixture_definitions[0];
    weaker.parts[Teeth].definition=fixture_definitions[0];
    assert(!npc038_accept_candidate(&weaker));
    assert(stream.npc038.best_score && stream.npc038.best==0);
    next_look(1000);
    assert(stream.npc038.cursor==1);
    assert(!npc038_accept_candidate(&face));
    assert(stream.npc038.best==1);
    next_look(5000);
    assert(stream.npc038.face_only && stream.npc038.cursor==1);
    DonorFace wrong=face;
    wrong.kits[Eyes]=0xe56f0ff0;
    assert(!npc038_accept_candidate(&wrong));
    assert(npc038_accept_candidate(&face) && stream.npc038.selected);
    next_look(6500);
    assert(!stream.npc038.count && stream.retry==36500);
    stream.npc038=catalog;
    face.parts[Lashes].definition=fixture_definitions[0];
    face.parts[EyeCaps].definition=fixture_definitions[0];
    face.parts[Teeth].definition=fixture_definitions[0];
    face.parts[BrowColour].definition=fixture_definitions[0];
    face.parts[LashColour].definition=fixture_definitions[0];
    assert(npc038_accept_candidate(&face) && stream.npc038.selected);
}

static void test_native_rig(unsigned count,uint8_t **sources,uint32_t *out)
{
    assert(count==1 && sources[0]);
    *out=37;
}

static uint32_t test_verified_tone(DonorFace face)
{
    stream=(AppearanceStream){.preset_name=DONOR_OUTFIT,.look={.kit=DONOR_OUTFIT},
                              .npc038={.items={{DONOR_OUTFIT,0}},.count=1,.selected=true}};
    face.defined_skin=FIELD(uint64_t,face.parts[Head].definition,0x18);
    assert(verified_npc038_tone(&face)==0x1ed4ab90);
    assert(verified_npc038_tone(&face)!=face.kits[SkinTone]);
    stream.npc038.selected=false;
    assert(!verified_npc038_tone(&face));
    stream.npc038.selected=true;
    stream.npc038.items[0].variant=DONOR_OUTFIT;
    assert(!verified_npc038_tone(&face));
    stream.npc038.items[0].variant=0;
    stream.look.kit=1;
    assert(!verified_npc038_tone(&face));
    stream.look.kit=DONOR_OUTFIT;
    DonorFace wrong=face;
    wrong.defined_skin^=1;
    assert(!verified_npc038_tone(&wrong));
    wrong=face;
    wrong.parts[SkinTone].definition=NULL;
    assert(!verified_npc038_tone(&wrong));
    wrong=face;
    wrong.kits[Hair]^=1;
    assert(!verified_npc038_tone(&wrong));
    return verified_npc038_tone(&face);
}

static void test_tone_build(uint8_t *render,uint8_t *ped,uint8_t *view,unsigned flags,unsigned char queued)
{
    assert(render && !ped && !flags && !queued);
    assert(building && view==building->view);
    TagBucket *tags=FIELD(TagBucket *,view,0x210);
    assert(tags==building->tags && tags[0].entry[2].key==Npc038ToneTag);
    assert(tags[0].entry[2].value==0x1ed4ab90);
    /* Fixture output for the three native colours and the common preset. */
    FIELD(uint32_t,render,Npc038RenderColours)=0x00112233;
    FIELD(uint32_t,render,Npc038RenderColours+4)=0x00223344;
    FIELD(uint32_t,render,Npc038RenderColours+8)=0x00334455;
    FIELD(uint32_t,render,Npc038RenderColours+12)=tags[0].entry[2].value;
}

static void fixture_tag(TagBucket *bucket,unsigned slot,uint32_t key,uint32_t value)
{
    bucket->ctrl[slot]=(uint8_t)(key&127);
    bucket->entry[slot].key=key;
    bucket->entry[slot].value=value;
}

static uint32_t fixture_038_tone=Npc038NativeTone;
static void fixture_native_kit_tone(uint32_t *value,unsigned family,uint32_t kit,uint32_t tag)
{
    assert(tag==Npc038ToneTag);
    *value=0;
    if (family==1 && kit==npc038_kits[SkinTone]) *value=fixture_038_tone;
    if (family==2 && kit==0x33441122) *value=0x12345678;
}

static void test_pricilla_tone_source(const DonorFace *face)
{
    _Alignas(8) uint8_t source[0x3d8]={0}, kits[5][24]={0}, defs[5][128]={0};
    PartOperation ops[5]={0};
    FIELD(uint8_t,source,0x184)=2;
    FIELD(uint32_t,source,0x18c)=FIELD(uint32_t,source,0x274)=5;
    FIELD(uint8_t *,source,0x190)=kits[0];
    FIELD(uint8_t *,source,0x278)=defs[0];
    FIELD(uint32_t,source,0x350)=4;
    FIELD(PartOperation *,source,0x358)=ops;
    for (unsigned i=0;i<5;++i) {
        ops[i]=(PartOperation){.kind=4,.index=(uint8_t)i};
        uint32_t kit=i<3 ? pricilla_face_kits[i] : 0x33441122u+i-3;
        unsigned category=i<3 ? (unsigned)pricilla_face_slots[i] : SkinTone;
        FIELD(uint32_t,kits[i],0)=FIELD(uint32_t,defs[i],0x50)=kit;
        FIELD(uint32_t,defs[i],0x54)=face_category[category];
    }
    FIELD(uint64_t,defs[0],0x18)=PricillaHeadSkin;
    PricillaSkinKit found={0};
    assert(scan_pricilla_default_source(source,&found) && found.family==2 && found.skin_kit==0x33441122);
    pricilla_read_kit_tone=fixture_native_kit_tone;
    assert(calibrated_pricilla_kit_tone(1,face,&found)==0x12345678);
    fixture_038_tone=0;
    assert(!calibrated_pricilla_kit_tone(1,face,&found));
    fixture_038_tone=Npc038NativeTone;
    unsigned saved_family=found.family;
    found.family=4;
    assert(!calibrated_pricilla_kit_tone(1,face,&found));
    found.family=saved_family;
    FIELD(uint32_t,source,0x350)=5;
    assert(scan_pricilla_default_source(source,&found) && !found.skin_kit);
    FIELD(uint32_t,source,0x350)=3;
    assert(scan_pricilla_default_source(source,&found) && !found.skin_kit);
    assert(!calibrated_pricilla_kit_tone(1,face,&found));
    FIELD(uint64_t,defs[0],0x18)^=1;
    assert(!scan_pricilla_default_source(source,&found));
    FIELD(uint64_t,defs[0],0x18)=PricillaHeadSkin;
    FIELD(PartOperation *,source,0x358)=(void *)(uintptr_t)1;
    assert(!scan_pricilla_default_source(source,&found));

    const ToneEntry want={0x12345678,7,NULL}, fallback={Npc038NativeTone,1,&want};
    const ToneEntry *buckets[]={&fallback};
    assert(exact_registered_tone(0x12345678,buckets,1) && exact_registered_tone(Npc038NativeTone,buckets,1));
    assert(!exact_registered_tone(0x11111111,buckets,1) && !exact_registered_tone(0x12345678,buckets,0));

    _Alignas(8) uint8_t view[ViewBytes]={0};
    uint8_t *sources[]={source};
    RenderPart group[3]={0};
    for (unsigned i=0;i<3;++i) group[i]=(RenderPart){.definition=defs[i],.kit=kits[i]};
    FIELD(uint32_t,view,0x8c)=1;
    FIELD(uint8_t **,view,0x90)=sources;
    FIELD(uint32_t,view,0x98)=3;
    FIELD(RenderPart *,view,0xa0)=group;
    assert(is_pricilla_native_default_view(view,source));
    assert(!is_pricilla_native_default_view(view,kits[0]));
    group[2].source=1;
    assert(!is_pricilla_native_default_view(view,source));
    group[2].source=0;
    FIELD(uint32_t,view,0x8c)=2;
    assert(!is_pricilla_native_default_view(view,source));
    FIELD(uint32_t,view,0x8c)=1;
    TagBucket tags={0};
    memset(tags.ctrl,0x80,sizeof(tags.ctrl));
    FIELD(uint32_t,view,0x208)=1;
    FIELD(TagBucket *,view,0x210)=&tags;
    uint32_t value=0;
    assert(!strcmp(native_pricilla_view_tone(view,&value),"native-view-missing-tone"));
    fixture_tag(&tags,0,Npc038ToneTag,0x12345678);
    FIELD(uint32_t,view,0x20c)=1;
    assert(!native_pricilla_view_tone(view,&value) && value==0x12345678);
    fixture_tag(&tags,1,Npc038ToneTag,0x44332211);
    FIELD(uint32_t,view,0x20c)=2;
    assert(!strcmp(native_pricilla_view_tone(view,&value),"native-view-invalid-tags"));
    FIELD(TagBucket *,view,0x210)=(void *)(uintptr_t)1;
    assert(!strcmp(native_pricilla_view_tone(view,&value),"native-view-unreadable-tags"));
    pricilla_read_kit_tone=NULL;
}

static void test_pricilla_tone_cache(void)
{
    wchar_t tmp[MAX_PATH],path[MAX_PATH];
    DWORD length=GetTempPathW(ARRAYSIZE(tmp),tmp);
    assert(length && length<ARRAYSIZE(tmp) && GetTempFileNameW(tmp,L"p38",0,path));
    wcscpy(pricilla_tone_cache_path,path);
    assert(!read_pricilla_tone_cache());
    assert(!save_pricilla_tone_cache(0x12345678,PricillaNativeViewTone));
    assert(DeleteFileW(path));
    assert(save_pricilla_tone_cache(0x12345678,PricillaNativeViewTone));
    assert(read_pricilla_tone_cache()==0x12345678);
    assert(!save_pricilla_tone_cache(0x87654321,PricillaNativeViewTone));
    assert(read_pricilla_tone_cache()==0x12345678);
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(file!=INVALID_HANDLE_VALUE);
    PricillaToneCache bad=pricilla_cache_identity;
    bad.title_timestamp^=1;
    bad.tone=0x12345678;
    bad.origin=PricillaNativeViewTone;
    DWORD written=0;
    assert(WriteFile(file,&bad,sizeof(bad),&written,NULL) && written==sizeof(bad));
    assert(CloseHandle(file) && !read_pricilla_tone_cache());
    assert(DeleteFileW(path));
    pricilla_tone_cache_path[0]=L'\0';
}

static void test_render_copy(DonorFace *face)
{
    static DisplayCopy copy;
    uint8_t view[ViewBytes]={0}, saved[ViewBytes], native_source[1]={0}, native_lod[1]={0};
    uint8_t *sources[]={native_source};
    uint8_t native_makeup[80]={0}, native_dye[80]={0}, *mods[]={native_makeup,native_dye};
    TagBucket native_tags[2]={0}, saved_tags[2], expected_tags[2];
    for (unsigned i=0;i<ARRAYSIZE(native_tags);++i)
        memset(native_tags[i].ctrl,0x80,sizeof(native_tags[i].ctrl));
    fixture_tag(&native_tags[0],1,0xc2cfc00a,0xbe32b83a);
    fixture_tag(&native_tags[0],4,0x4e31124a,0xc1c15628);
    fixture_tag(&native_tags[0],2,Npc038ToneTag,0xc9575610);
    fixture_tag(&native_tags[1],3,0x864b03ae,0);
    memcpy(saved_tags,native_tags,sizeof(saved_tags));
    memcpy(expected_tags,native_tags,sizeof(expected_tags));
    expected_tags[0].entry[2].value=face->skin_tone;
    RenderPart groups[4][3]={0};
    for (unsigned i=0;i<3;++i) groups[0][i]=face->parts[(unsigned[]){Head,Eyes,Hair}[i]];
    groups[1][0]=face->parts[SkinTone];
    groups[1][1]=(RenderPart){.kit=fixture_kits[6],.geometry=face->parts[Hair].geometry,
                              .dependencies=face->parts[Hair].dependencies};
    /* Bare upper/lower kits plus separate collar, hand and foot rows exercise
       geometry and material preservation with a whole-actor view. */
    const uint32_t body_kits[]={0x6675a3a8,0x06bed6f8,0x11112222,0x33334444,0x55556666};
    _Alignas(8) uint8_t body_kit[ARRAYSIZE(body_kits)][24]={0};
    _Alignas(8) uint8_t body_def[ARRAYSIZE(body_kits)][128]={0};
    _Alignas(8) uint8_t body_geo[ARRAYSIZE(body_kits)][0x60]={0};
    uint8_t channels[ARRAYSIZE(body_kits)][5]={0};
    for (unsigned i=0;i<ARRAYSIZE(body_kits);++i) {
        FIELD(uint32_t,body_kit[i],0)=body_kits[i];
        FIELD(uint32_t,body_def[i],0x50)=body_kits[i];
        FIELD(void *,body_geo[i],0)=body_def[i];
        for (unsigned ch=0;ch<5;++ch) FIELD(uint8_t *,body_geo[i],0x10+8*ch)=&channels[i][ch];
        unsigned row=i+5;
        groups[row/3][row%3]=(RenderPart){.definition=body_def[i],.kit=body_kit[i],.geometry=body_geo[i],
                                        .dependencies=face->parts[Hair].dependencies};
    }
    uint8_t saved_body_geo[sizeof(body_geo)];
    memcpy(saved_body_geo,body_geo,sizeof(body_geo));
    FIELD(uint32_t,fixture_kits[6],0)=0x12341234;
    FIELD(uint32_t,native_makeup,0)=0x444fd895;
    FIELD(uint32_t,native_dye,0)=0xafa8b4c2;
    FIELD(uint32_t,view,0x8c)=FIELD(uint32_t,view,0x234)=1;
    FIELD(uint8_t **,view,0x90)=sources;
    FIELD(uint8_t *,view,0x238)=native_lod;
    FIELD(uint32_t,view,0x98)=5+ARRAYSIZE(body_kits);
    for (unsigned i=0;i<ARRAYSIZE(groups);++i) FIELD(RenderPart *,view,0xa0+8*i)=groups[i];
    FIELD(uint32_t,view,0x1fc)=ARRAYSIZE(mods);
    FIELD(uint8_t **,view,0x200)=mods;
    FIELD(uint32_t,view,0x208)=ARRAYSIZE(native_tags);
    FIELD(uint32_t,view,0x20c)=4;
    FIELD(TagBucket *,view,0x210)=native_tags;
    FIELD(uint8_t,fixture_source,0x39)=15;
    memcpy(saved,view,sizeof(saved));
    read_native_rig=test_native_rig;
    face->skin=fixture_kits[2];
    copy.hair_mode=MandyDefault;
    copy.native_look.kit=0xc3705dc9;
    assert(!copy_for_drawing(&copy,view,fixture_source,face,false));
    assert(copy.face_replaced && copy.hair_replaced);
    assert((copy.donor_slots&((1u<<Head)|(1u<<Eyes)|(1u<<HairColour)))==((1u<<Head)|(1u<<Eyes)|(1u<<HairColour)));
    assert(!(copy.donor_slots&(1u<<SkinTone)) && !copy.body_mask);
    assert(copy.modifiers[0]==native_makeup && copy.modifiers[1]==face->modifiers[HairColour]);
    assert(!copy.tone_fallback && FIELD(TagBucket *,copy.view,0x210)==copy.tags && copy.tags!=native_tags);
    assert(FIELD(uint32_t,copy.view,0x208)==ARRAYSIZE(native_tags) && FIELD(uint32_t,copy.view,0x20c)==4);
    assert(!memcmp(copy.tags,expected_tags,sizeof(expected_tags)));
    assert(FIELD(TagBucket *,copy.decal_view,0x210)==copy.tags);
    original_build=test_tone_build;
    _Alignas(8) uint8_t render[Npc038RenderColours+16]={0};
    build_snapshot(render,NULL,&copy,0,0);
    char description[152];
    describe_npc038_tone(&copy,render,description,sizeof(description));
    assert(strstr(description,"toneTag=0d6de047 toneOriginal=c9575610 toneView=1ed4ab90"));
    assert(strstr(description,"toneRender=1ed4ab90 skinRGB=00112233/00223344/00334455 toneStatus=verified-native-view"));
    FIELD(uint32_t,render,Npc038RenderColours+12)=0xc9575610;
    describe_npc038_tone(&copy,render,description,sizeof(description));
    assert(strstr(description,"toneStatus=render-unconfirmed"));
    describe_npc038_tone(&copy,(const uint8_t *)(uintptr_t)1,description,sizeof(description));
    assert(strstr(description,"toneStatus=render-unreadable"));
    assert(!memcmp(native_tags,saved_tags,sizeof(saved_tags)));
    for (unsigned row=3;row<5+ARRAYSIZE(body_kits);++row)
        assert(!memcmp(&copy.groups[row/3][row%3],&groups[row/3][row%3],sizeof(RenderPart)));
    assert(!memcmp(saved_body_geo,body_geo,sizeof(body_geo)));
    assert(!memcmp(saved,view,sizeof(saved)));

    DonorFace alternate=*face;
    alternate.skin_tone=0x12345678;
    alternate.skin_tone_origin=PricillaDefaultTone;
    assert(!copy_for_drawing(&copy,view,fixture_source,&alternate,false));
    assert(copy.tags[0].entry[2].value==alternate.skin_tone &&
           FIELD(TagBucket *,copy.decal_view,0x210)==copy.tags && copy.modifiers[0]==native_makeup);
    FIELD(uint32_t,render,Npc038RenderColours+12)=alternate.skin_tone;
    char pricilla_description[208];
    describe_npc038_tone(&copy,render,pricilla_description,sizeof(pricilla_description));
    assert(strstr(pricilla_description,"toneRender=12345678") &&
           strstr(pricilla_description,"toneSource=pricilla-default-kit"));
    for (unsigned row=3;row<5+ARRAYSIZE(body_kits);++row)
        assert(!memcmp(&copy.groups[row/3][row%3],&groups[row/3][row%3],sizeof(RenderPart)));
    assert(!memcmp(native_tags,saved_tags,sizeof(saved_tags)));

    copy.hair_mode=StoryHair;
    assert(!copy_for_drawing(&copy,view,fixture_source,face,false));
    assert(copy.face_replaced && !copy.hair_replaced && copy.modifiers[1]==native_dye);
    assert(!copy.tone_fallback && !memcmp(copy.tags,expected_tags,sizeof(expected_tags)));

    DonorFace unverified=*face;
    unverified.skin_tone=0;
    assert(!copy_for_drawing(&copy,view,fixture_source,&unverified,false));
    assert(!strcmp(copy.tone_fallback,"unverified-donor") && FIELD(TagBucket *,copy.view,0x210)==native_tags);
    assert(copy.face_replaced && copy.modifiers[0]==native_makeup);

    FIELD(uint32_t,view,0x208)=FIELD(uint32_t,view,0x20c)=0;
    assert(!copy_for_drawing(&copy,view,fixture_source,face,false));
    assert(!strcmp(copy.tone_fallback,"no-native-tags") && FIELD(TagBucket *,copy.view,0x210)==native_tags);
    FIELD(uint32_t,view,0x208)=ARRAYSIZE(native_tags);
    FIELD(uint32_t,view,0x20c)=4;
    FIELD(TagBucket *,view,0x210)=(TagBucket *)(uintptr_t)1;
    assert(!copy_for_drawing(&copy,view,fixture_source,face,false));
    assert(!strcmp(copy.tone_fallback,"unreadable-native-tags"));
    assert(FIELD(TagBucket *,copy.view,0x210)==(TagBucket *)(uintptr_t)1);
    FIELD(TagBucket *,view,0x210)=native_tags;

    fixture_tag(&native_tags[0],1,Npc038ToneTag,0xdeadbeef);
    assert(!copy_for_drawing(&copy,view,fixture_source,face,false));
    assert(!strcmp(copy.tone_fallback,"invalid-tone-tag") && FIELD(TagBucket *,copy.view,0x210)==native_tags);
    assert(native_tags[0].entry[1].value==0xdeadbeef && native_tags[0].entry[2].value==0xc9575610);
    native_tags[0]=saved_tags[0];
    native_tags[0].ctrl[2]=0x80;
    FIELD(uint32_t,view,0x20c)=3;
    memcpy(saved_tags,native_tags,sizeof(saved_tags));
    memcpy(expected_tags,native_tags,sizeof(expected_tags));
    fixture_tag(&expected_tags[0],0,Npc038ToneTag,face->skin_tone);
    assert(!copy_for_drawing(&copy,view,fixture_source,face,false));
    assert(!copy.tone_fallback && FIELD(TagBucket *,copy.view,0x210)==copy.tags);
    assert(FIELD(uint32_t,copy.view,0x20c)==4 && FIELD(uint32_t,view,0x20c)==3);
    assert(!memcmp(copy.tags,expected_tags,sizeof(expected_tags)));
    assert(!memcmp(native_tags,saved_tags,sizeof(saved_tags)));
    describe_npc038_tone(&copy,NULL,description,sizeof(description));
    assert(strstr(description,"toneOriginal=missing toneView=1ed4ab90"));

    for (unsigned i=0;i<16;++i) fixture_tag(&native_tags[0],i,0x1000+i,0x2000+i);
    FIELD(uint32_t,view,0x208)=1;
    FIELD(uint32_t,view,0x20c)=16;
    memcpy(saved_tags,native_tags,sizeof(saved_tags));
    assert(!copy_for_drawing(&copy,view,fixture_source,face,false));
    assert(!strcmp(copy.tone_fallback,"native-tags-full") && FIELD(TagBucket *,copy.view,0x210)==native_tags);
    assert(!memcmp(native_tags,saved_tags,sizeof(saved_tags)));

    DonorFace wrong=*face;
    wrong.kits[Head]=0xe4bd82d4;
    assert(copy_for_drawing(&copy,view,fixture_source,&wrong,false));
    _aligned_free(copy.tags);
}

int main(void)
{
    assert(DONOR_MODEL==UINT64_C(0x8050969beb47098f) && DONOR_OUTFIT==0xe6b50a84);
    test_catalog();
    DonorFace face=test_parts();
    test_fallback(face);
    face.skin_tone=test_verified_tone(face);
    test_pricilla_tone_source(&face);
    test_pricilla_tone_cache();
    test_render_copy(&face);
    assert(valentina_hair_mode(StoryHair)==StoryHair && valentina_hair_mode(PreviewHair)==PreviewHair);
    puts("NPC-000038 fixtures passed: exact streamed parts, Pricilla skin provenance, and native wardrobe preservation.");
    return 0;
}
