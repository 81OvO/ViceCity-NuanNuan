/* SPDX-License-Identifier: GPL-3.0-or-later */
#define NUANNUAN_LIVE
#include "face_core_test.c"
/* The unsupported-image fixture must fail before attaching a script hook. */
bool nnAttachStory(uint8_t *game) { (void)game; assert(0); return false; }
#if !defined(STUDIO_CORE) || !defined(PRICILLA_VALENTINA_BODY)
#error Run build-pricilla.ps1 -StudioCore -Test
#endif

static void test_studio_start(void)
{
    HMODULE self=GetModuleHandleW(NULL);
    wchar_t cfg[PATH_CAPACITY],log[PATH_CAPACITY],path[PATH_CAPACITY];
    assert(NuanNuanStudioCoreV1()==1 && !NuanNuanNativeMakeupV1(0,0));
    assert(sibling_path(cfg,self,L"nuannuan-face.cfg") && sibling_path(log,self,L"nuannuan-face.log"));
    assert(GetFileAttributesW(cfg)==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND);
    static const char old_log[]="[Mandy/LARP] Opening the ViceHook title image.\r\n";
    create_fixture(log,old_log);
    studio_core_config(self,false);
    assert(!DONOR_MODEL && log_file==INVALID_HANDLE_VALUE);
    HANDLE file=CreateFileW(log,GENERIC_READ,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    char data[sizeof(old_log)];
    DWORD bytes=0;
    assert(file!=INVALID_HANDLE_VALUE && ReadFile(file,data,sizeof(data),&bytes,NULL));
    assert(bytes==sizeof(old_log)-1 && !memcmp(data,old_log,bytes) && CloseHandle(file) && DeleteFileW(log));
    create_fixture(cfg,"invalid");
    studio_core_config(self,false);
    assert(!DONOR_MODEL && face_controls.body && face_controls.enabled && log_file!=INVALID_HANDLE_VALUE);
    assert(sibling_path(path,self,L"nuannuan-scale.cfg") && !wcscmp(path,instance_scale_path));
    assert(sibling_path(path,self,L"nuannuan-shape.cfg") && !wcscmp(path,lucia_shape_config_path));
    create_fixture(path,"PRICE2 1 37 x x x x x x x x x x x x x x x");
    poll_lucia_shape_config(500);
    assert(lucia_shape_requested.specified==1 && lucia_shape_requested.weight[ShapeThigh]==37);
    assert(sibling_path(path,self,L"nuannuan-palette.cfg") && !wcscmp(path,studio_palette_path));
    create_fixture(path,"preset=warm\n");
    poll_studio_palette(501);
    assert(studio_palette_requested==StudioWarmTone);
    close_test_watch();
    assert(DeleteFileW(studio_palette_path) && DeleteFileW(lucia_shape_config_path));
    assert(sibling_path(path,self,L"nuannuan-fitness.ref") && !wcscmp(path,lucia_fitness_reference_path));
    FitnessReference fitness;
    assert(read_fitness_reference(&fitness) && !fitness.groups && fitness.magic==FitnessReferenceMagic);
    assert(CloseHandle(log_file) && DeleteFileW(cfg));
    create_fixture(cfg,sample_038);
    studio_core_config(self,true);
    assert(log_file!=INVALID_HANDLE_VALUE && DONOR_MODEL==UINT64_C(0x8050969beb47098f));
    assert(!face_controls.hair && !valentina_hair_on && !valentina_makeup && face_controls.body);
    assert(CloseHandle(log_file) && DeleteFileW(log) && DeleteFileW(cfg));
    log_file=INVALID_HANDLE_VALUE;
    studio_palette_path[0]=lucia_shape_config_path[0]=lucia_fitness_reference_path[0]=0;
    valentina_hair_on=valentina_makeup=1;
    face_controls.hair=true;
    nuannuan_face=(NuanNuanFaceConfig){0};
    assert(!compatible_image(self,TITLE_TIMESTAMP));
    uint8_t *bad=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(bad);
    ((IMAGE_DOS_HEADER *)bad)->e_lfanew=0x100;
    ((IMAGE_NT_HEADERS64 *)(bad+0x100))->OptionalHeader.SizeOfImage=4096;
    assert(!face_core_attach(bad) && !face_core_ready && !NuanNuanNativeMakeupV1(0,0));
    assert(MH_Initialize()==MH_OK && MH_Uninitialize()==MH_OK && VirtualFree(bad,0,MEM_RELEASE));
    puts("StudioCore startup: exact sibling files, old log preserved, body independent of invalid face, shop defaults.");
}

static unsigned fitted,cleared,unfitted;
static bool mock_rig_groups(uint8_t family,uint32_t kit,RigGroups *out)
{
    assert(family==0 && kit && out->count==5);
    return true;
}
static void mock_body_clear(uint8_t *input)
{
    assert(FIELD(uint8_t *,input,8)==mock_ped);
    ++cleared;
}
static void mock_body_apply(uint8_t *input)
{
    assert(FIELD(uint8_t *,input,8)==mock_ped);
    if (input==mock_owner) { ++unfitted; return; }
    uint8_t *view=input+WardrobeViewOffset;
    assert(FIELD(unsigned,view,0x98)==BodyItemCount);
    uint32_t value=1;
    RigValues entries[5]={{1,1,&value}};
    RigGroups groups={5,5,entries};
    for (unsigned i=0;i<BodyItemCount;++i) {
        RenderPart *group=FIELD(RenderPart *,view,0xa0+i/3*8);
        uint32_t kit=FIELD(uint32_t,group[i%3].kit,0);
        assert(kit==body_items[i].item && read_profile_groups(0,kit,&groups));
    }
    ++fitted;
}
static void advance_studio(unsigned down,bool focused)
{
    assert(face_controls_step(&face_controls,GetCurrentThreadId(),GetTickCount64(),focused,down));
    face_core_poll(face_controls.enabled,face_controls.hair);
}

static void test_independent_body(void)
{
    _Alignas(16) uint8_t ped[0xa0]={0},model[0x68]={0},owner[WardrobeViewOffset+ViewBytes]={0};
    _Alignas(16) uint8_t jason[0xa0]={0},other_model[0x68]={0},draw[0x158]={0},render[16]={0};
    uint8_t *image=VirtualAlloc(NULL,LocalPedRva+8,MEM_RESERVE,PAGE_READWRITE);
    assert(image && VirtualAlloc(image+LocalPedRva,8,MEM_COMMIT,PAGE_READWRITE));
    appearance_game=image;
    mock_owner=owner;
    mock_ped=ped;
    mock_draw=draw;
    face_core_owner=owner_for_handle;
    native_clear_body=mock_body_clear;
    native_apply_body=mock_body_apply;
    native_rig_groups=mock_rig_groups;
    FIELD(uint8_t *,image,LocalPedRva)=ped;
    FIELD(uint8_t *,ped,0x20)=model;
    FIELD(uint64_t,model,0x60)=LUCIA_MODEL;
    FIELD(uint32_t,ped,0x9c)=TestHandle;
    FIELD(uint8_t *,jason,0x20)=other_model;
    FIELD(uint64_t,other_model,0x60)=JASON_MODEL;
    FIELD(uint32_t,jason,0x9c)=TestHandle+1;
    FIELD(uint8_t *,ped,0x28)=draw;
    FIELD(uint8_t *,draw,0x150)=render;
    FIELD(uint8_t *,owner,8)=ped;
    uint8_t *view=owner+WardrobeViewOffset,*sources[]={model};
    arm_test_story(image);
    RenderPart native_row={0};
    FIELD(unsigned,view,0x8c)=FIELD(unsigned,view,0x98)=1;
    FIELD(uint8_t **,view,0x90)=sources;
    FIELD(RenderPart *,view,0xa0)=&native_row;
    nuannuan_face=(NuanNuanFaceConfig){0};
    face_controls=(FaceControls){.enabled=true,.hair=true,.body=true,.held=CoreHeld};
    assert(!nnStoryPermit());
    face_core_ready=1;
    uint64_t initial=nnStoryPermit();
    assert(initial && initial==nnStoryPermit());
    advance_studio(CorePageUp,true);
    assert(!appearance_active && body_enabled && pricilla_body_target==ped && body_actors[0].applied);
    assert(fitted==1 && cleared==1 && !unfitted && !stream.word);
    assert(!body_actor(jason,view));
    advance_studio(0,false);
    advance_studio(CorePageUp,true);
    assert(face_controls.body && body_enabled);
    advance_studio(0,true);
    advance_studio(CorePageUp,true);
    assert(!body_enabled && !pricilla_body_target && unfitted==1);
    advance_studio(CorePageUp,true);
    assert(!body_enabled && unfitted==1);
    native_makeup_wearer=TestHandle;
    advance_studio(CoreCtrl|CoreShift|CoreF2,true);
    assert(!nnStoryPermit() && !native_makeup_wearer);
    advance_studio(0,true);
    advance_studio(CoreCtrl|CoreF2,true);
    assert(nnStoryPermit() && nnStoryPermit()!=initial);
    assert(!body_enabled && face_controls.enabled);
    advance_studio(CorePageUp,true);
    assert(body_enabled && fitted==2);
    advance_studio(CoreCtrl|CoreShift|CoreF2,true);
    assert(!body_enabled && !appearance_active && face_controls.body && unfitted==2);
    advance_studio(CorePageUp,true);
    advance_studio(CoreCtrl|CoreF2,true);
    assert(body_enabled && fitted==3 && body_actors[0].applied);
    advance_studio(CoreHome,true);
    assert(!valentina_hair_on && body_enabled && !appearance_active);
    uint64_t epoch=nnStoryPermit();
    native_makeup_wearer=TestHandle;
    FIELD(uint8_t *,image,LocalPedRva)=jason;
    assert(story_check(true,2000) && !native_makeup_wearer);
    advance_studio(0,true);
    assert(pricilla_body_target==ped && !body_actor(jason,view));
    FIELD(uint64_t,model,0x60)=UINT64_C(0xabcdef);
    advance_studio(0,true);
    assert(!pricilla_body_target);
    FIELD(uint64_t,model,0x60)=LUCIA_MODEL;
    FIELD(uint8_t *,image,LocalPedRva)=ped;
    assert(story_check(true,2100) && nnStoryPermit() && nnStoryPermit()!=epoch);
    epoch=nnStoryPermit();
    FIELD(uint32_t,ped,0x9c)=TestHandle+1;
    assert(story_check(true,2200));
    FIELD(uint32_t,ped,0x9c)=TestHandle;
    assert(nnStoryPermit()!=epoch);
    puts("Live permit: startup denied, pause/resume, player and handle round trips revoke earlier previews.");
    advance_studio(CorePageUp,true);
    assert(!body_enabled && !appearance_active);
    /* A real workbench session can use native makeup with no donor. With
       a donor the bridge must see a matching current render and wardrobe. */
    native_makeup_ready=1;
    assert(NuanNuanNativeMakeupV1(1,TestHandle)==1 && NuanNuanNativeMakeupV1(3,TestHandle)==1);
    assert(NuanNuanNativeMakeupV1(2,TestHandle)==1);
    parse_sample(sample_038);
    FIELD(uint8_t *,draw,0x150)=NULL;
    advance_studio(0,true);
    assert(appearance_active && !body_enabled);
    FIELD(uint8_t *,draw,0x150)=render;
    assert(NuanNuanNativeMakeupV1(1,TestHandle)==1 && !NuanNuanNativeMakeupV1(3,TestHandle));
    DisplayCopy *copy=&retained[0].copy;
    *copy=(DisplayCopy){.face_replaced=true,.native_makeup=true,.ped=ped,.draw=draw,
        .owner_view=view,.actor_generation=actor_generation,.local_handle=TestHandle,.player_handle=TestHandle};
    assert(wardrobe_key(view,&copy->wardrobe));
    publish_display(&retained[0],render);
    assert(NuanNuanNativeMakeupV1(3,TestHandle)==1 && !retained[0].readers);
    copy->wardrobe++;
    assert(!NuanNuanNativeMakeupV1(3,TestHandle) && !retained[0].readers);
    assert(NuanNuanNativeMakeupV1(2,TestHandle)==1);
    publish_display(&retained[0],NULL);
    native_makeup_ready=0;
    FIELD(uint8_t *,image,LocalPedRva)=NULL;
    assert(!story_ready() && !nnStoryPermit());
    face_core_ready=0;
    story.image=NULL;
    face_core_poll(false,true);
    assert(!appearance_active && !body_enabled && VirtualFree(image,0,MEM_RELEASE));
    appearance_game=NULL;
    puts("StudioCore: real body pass on synthetic native wardrobe, Page Up/focus/pause, companion checks, makeup with and without donor.");
}

static void change_scale(const char *text,ULONGLONG now)
{
    if (GetFileAttributesW(instance_scale_path)!=INVALID_FILE_ATTRIBUTES) assert(DeleteFileW(instance_scale_path));
    if (text) create_fixture(instance_scale_path,text);
    deliver_change(ScaleFile,instance_scale_path,now);
    for (unsigned i=0;i<3;++i) poll_instance_scale(now+i);
}

static void test_studio_scale(void)
{
    assert(parse_instance_scale("scale=0.850\n",12)==850);
    assert(parse_instance_scale("scale=1.150\r\n",13)==1150);
    const char *bad[]={"","original\n","scale=0.849","scale=1.151","scale=1.1","scale=1,000",
                       "scale=1.0000","scale=1.0x0","scale=1.000\nextra","\xef\xbb\xbfscale=1.000\n"};
    for (unsigned i=0;i<ARRAYSIZE(bad);++i) assert(!parse_instance_scale(bad[i],strlen(bad[i])));
    _Alignas(16) uint8_t ped[0xa0]={0},arch[0x200]={0},draw[0x220]={0},other[0x100]={0};
    uint8_t *image=VirtualAlloc(NULL,LocalPedRva+8,MEM_RESERVE,PAGE_READWRITE);
    assert(image && VirtualAlloc(image+LocalPedRva,8,MEM_COMMIT,PAGE_READWRITE));
    appearance_game=image;
    FIELD(uint8_t *,image,LocalPedRva)=ped;
    FIELD(uint8_t *,ped,0x20)=arch;
    FIELD(uint64_t,arch,0x60)=LUCIA_MODEL;
    FIELD(float,arch,0x1cc)=.942f;
    FIELD(uint32_t,ped,0x9c)=TestHandle;
    FIELD(uint8_t,ped,0x30)=3;
    FIELD(uint8_t *,ped,0x28)=draw;
    FIELD(uint8_t *,ped,0x38)=other;
    arm_test_story(image);
    ScaleActor actor;
    assert(scale_current(&actor));
    float original=.942f-1.f;
    for (unsigned i=0;i<4;i++) for (unsigned j=0;j<2;j++)
        FIELD(float,actor.matrix[i],28+16*j)=original;
    assert(GetFileAttributesW(instance_scale_path)==INVALID_FILE_ATTRIBUTES);
    poll_instance_scale(500);
    assert(!scale_run.saved && !scale_setting && FIELD(float,ped,0x5c)==original);
    parse_sample(sample_038);
    face_controls.body=true;
    assert(DONOR_MODEL);
    change_scale("scale=1.000\n",1000);
    assert(scale_run.touched==0xff && FIELD(float,ped,0x5c)==0.f);
    face_controls.body=false;
    FIELD(float,ped,0x5c)=original;
    poll_instance_scale(1200);
    assert(FIELD(float,ped,0x5c)==0.f && FIELD(float,arch,0x1cc)==.942f);
    for (unsigned i=0;i<30;i++) poll_instance_scale(1201+i);
    assert(scale_run.saved==0xff && FIELD(float,other,0x50+28)==0.f);
    FIELD(float,draw,0x160+44)=.091f;
    for (unsigned i=0;i<12;i++) poll_instance_scale(1240+i);
    assert(!scale_run.saved && FIELD(float,draw,0x160+44)==.091f && FIELD(float,ped,0x5c)==original);
    FIELD(float,draw,0x160+44)=original;
    for (unsigned i=0;i<3;i++) poll_instance_scale(1260+i);
    assert(scale_run.saved==0xff && FIELD(float,draw,0x160+44)==0.f);
    FIELD(uint8_t *,ped,0x38)=NULL;
    for (unsigned i=0;i<12;i++) poll_instance_scale(1270+i);
    assert(!scale_run.saved && FIELD(float,ped,0x5c)==original && FIELD(float,other,0x50+28)==0.f);
    FIELD(uint8_t *,ped,0x38)=other;
    for (unsigned i=0;i<12;i++) poll_instance_scale(1290+i);
    assert(!scale_run.saved && FIELD(float,ped,0x5c)==original && FIELD(float,other,0x50+28)==0.f);
    FIELD(float,other,0x50+28)=FIELD(float,other,0x50+44)=original;
    for (unsigned i=0;i<3;i++) poll_instance_scale(1310+i);
    assert(scale_run.saved==0xff && FIELD(float,other,0x50+28)==0.f);
    puts("PASS stable instance scale, no subset reapply on external conflict or detach, native recovery.");
    change_scale("scale=1.150\n",1500);
    assert(FIELD(float,ped,0x5c)==1.15f-1.f);
    change_scale("original\n",2000);
    for (unsigned i=0;i<4;i++) for (unsigned j=0;j<2;j++)
        assert(FIELD(float,actor.matrix[i],28+16*j)==original);
    change_scale("scale=0.850\n",2500);
    assert(FIELD(float,ped,0x5c)==.85f-1.f);
    stop_instance_scale("pause");
    assert(FIELD(float,ped,0x5c)==original && !scale_run.saved);
    for (unsigned i=0;i<3;i++) poll_instance_scale(2600+i);
    assert(FIELD(float,ped,0x5c)==.85f-1.f);
    change_scale("scale=0.000\n",3000);
    assert(!scale_run.saved && FIELD(float,ped,0x5c)==original);
    change_scale("scale=1.000\n",3500);
    FIELD(float,ped,0x5c)=.075f;
    FIELD(uint8_t *,ped,0x38)=NULL;
    change_scale(NULL,4000);
    assert(!scale_run.saved && FIELD(float,ped,0x5c)==.075f && FIELD(float,ped,0x6c)==original &&
           FIELD(float,other,0x50+28)==0.f);
    change_scale("scale=1.000\n",4500);
    assert(!scale_run.saved && FIELD(float,ped,0x5c)==.075f);
    FIELD(float,ped,0x5c)=original;
    for (unsigned i=0;i<3;i++) poll_instance_scale(4600+i);
    assert(scale_run.touched==0x3f);
    FIELD(uint64_t,arch,0x60)=JASON_MODEL;
    change_scale("scale=1.100\n",5000);
    assert(!scale_run.saved && FIELD(float,ped,0x5c)==0.f);
    FIELD(uint64_t,arch,0x60)=LUCIA_MODEL;
    FIELD(uint32_t,ped,0x9c)=TestHandle+1;
    for (unsigned i=0;i<3;i++) poll_instance_scale(5100+i);
    assert(!scale_run.saved && FIELD(float,ped,0x5c)==0.f);
    change_scale(NULL,5500);
    close_test_watch();
    story.image=NULL;
    appearance_game=NULL;
    assert(VirtualFree(image,0,MEM_RELEASE));
    puts("PASS Lucia instance scale: defaults, limits, hot reload, donor face, body independence, reselect, pause, restore, detached and foreign fields, actor change.");
}

int main(void)
{
    test_studio_start();
    test_controls();
    face_controls.body=false;
    test_tick_and_restore();
    test_independent_body();
    test_face_templates();
    test_native_makeup_session();
    test_studio_scale();
    puts("StudioCore fixtures passed.");
    return 0;
}
