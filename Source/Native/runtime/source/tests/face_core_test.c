/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "nuannuan_face_test.c"
#ifndef FACE_CORE
#error Build with -FaceCore
#endif
#if defined(PRICILLA_VALENTINA_BODY) && !defined(STUDIO_CORE)
#error The lightweight build must exclude body and muscle overrides
#endif

static void create_fixture(const wchar_t *path,const char *text)
{
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    DWORD written;
    assert(file!=INVALID_HANDLE_VALUE && WriteFile(file,text,(DWORD)strlen(text),&written,NULL));
    assert(written==strlen(text) && CloseHandle(file));
}

#ifndef STUDIO_CORE
static void test_cold_start(void)
{
    HMODULE self=GetModuleHandleW(NULL);
    wchar_t cfg[PATH_CAPACITY],log[PATH_CAPACITY],alias[PATH_CAPACITY];
    assert(sibling_path(cfg,self,L"nuannuan-face.cfg"));
    assert(sibling_path(log,self,L"nuannuan-face-core.log"));
    assert(sibling_path(alias,self,L"face-core-test.link"));
    assert(GetFileAttributesW(cfg)==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND);
    assert(GetFileAttributesW(log)==INVALID_FILE_ATTRIBUTES && GetLastError()==ERROR_FILE_NOT_FOUND);
    assert(NuanNuanFaceCoreV1()==1);
    assert(standalone_main(NULL)==0 && !DONOR_MODEL && !face_core_ready && !face_core_input_original);
    assert(log_file!=INVALID_HANDLE_VALUE && CloseHandle(log_file));
    log_file=INVALID_HANDLE_VALUE;
    assert(!face_core_attach(NULL));
    assert(CreateHardLinkW(alias,log,NULL));
    assert(face_core_log(log)==INVALID_HANDLE_VALUE && DeleteFileW(alias));
    HANDLE file=face_core_log(log);
    LARGE_INTEGER size;
    assert(file!=INVALID_HANDLE_VALUE && GetFileSizeEx(file,&size) &&
           size.QuadPart==sizeof("[FaceCore/v1]\r\n")-1 && CloseHandle(file) && DeleteFileW(log));
    create_fixture(log,"belongs to another app");
    assert(face_core_log(log)==INVALID_HANDLE_VALUE);
    file=CreateFileW(log,GENERIC_READ,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    assert(file!=INVALID_HANDLE_VALUE && GetFileSizeEx(file,&size) &&
           size.QuadPart==sizeof("belongs to another app")-1 && CloseHandle(file) && DeleteFileW(log));
    create_fixture(cfg,sample_stylist);
    load_nuannuan_face(self);
    assert(DONOR_MODEL==UINT64_C(0xa91c77914ab32d95));
    assert(CreateHardLinkW(alias,cfg,NULL));
    load_nuannuan_face(self);
    assert(!DONOR_MODEL && DeleteFileW(alias));
    load_nuannuan_face(self);
    assert(DONOR_MODEL && DeleteFileW(cfg));
    load_nuannuan_face(self);
    assert(!DONOR_MODEL);
    create_fixture(cfg,"model=0000000000000000\n");
    assert(standalone_main(NULL)==0 && !DONOR_MODEL && !face_core_ready && !face_core_input_original);
    assert(log_file!=INVALID_HANDLE_VALUE && CloseHandle(log_file));
    log_file=INVALID_HANDLE_VALUE;
    assert(DeleteFileW(cfg) && DeleteFileW(log));
    assert(!compatible_image(self,TITLE_TIMESTAMP) && !compatible_image(self,0));
    parse_sample(sample_038);
    /* A short fake image has no release signature. Registration must unwind,
       not leave a ready gate or a partially initialized hook library. */
    uint8_t *bad=VirtualAlloc(NULL,4096,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    assert(bad);
    ((IMAGE_DOS_HEADER *)bad)->e_lfanew=0x100;
    ((IMAGE_NT_HEADERS64 *)(bad+0x100))->OptionalHeader.SizeOfImage=4096;
    assert(!face_core_attach(bad) && !face_core_ready && !face_core_input_original);
    assert(MH_Initialize()==MH_OK && MH_Uninitialize()==MH_OK && VirtualFree(bad,0,MEM_RELEASE));
    puts("FaceCore startup: missing, invalid and linked templates disabled, protected log, wrong image rejected.");
}

#endif
static void test_controls(void)
{
    FaceControls s={.enabled=true,.hair=true,.held=CoreF2|CoreHome};
    const unsigned pause=CoreCtrl|CoreShift|CoreF2, resume=CoreCtrl|CoreF2;
    assert(face_controls_step(&s,1,100,true,pause) && s.enabled);
    assert(face_controls_step(&s,1,101,true,0));
    assert(!face_controls_step(&s,2,102,true,pause) && !s.enabled);
    assert(!face_controls_step(&s,2,103,true,resume) && !s.enabled);
    assert(!face_controls_step(&s,2,601,true,0) && s.owner==1);
    assert(face_controls_step(&s,2,602,true,resume) && s.enabled && s.owner==2);
    assert(!face_controls_step(&s,1,603,true,CoreHome) && !s.hair);
    assert(face_controls_step(&s,2,604,true,CoreHome) && !s.hair);
    assert(face_controls_step(&s,2,605,false,0));
    assert(face_controls_step(&s,2,606,true,CoreHome|pause) && s.enabled && !s.hair);
    assert(face_controls_step(&s,2,607,true,0));
    assert(face_controls_step(&s,2,608,true,CoreAlt|pause) && s.enabled);
    for (unsigned i=0;i<128;++i) {
        assert(face_controls_step(&s,2,609+2*i,true,0));
        assert(face_controls_step(&s,2,610+2*i,true,(i&1) ? resume : pause));
        assert(s.enabled==(bool)(i&1));
    }
    assert(current_story_wardrobe()==OutfitUnknown && !current_secondary(1,100).handle);
    puts("FaceCore controls: focus, held keys, pause/resume x64, owner handoff after 500ms.");
}

static uint64_t integer_input(uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t e,uint64_t f)
{
    assert(a==11 && b==22 && c==33 && d==44 && e==55 && f==66);
    return UINT64_C(0xaabbccddeeff0011);
}
static double vector_input(double a,double b,double c,double d,double e)
{
    assert(a==1.25 && b==2.5 && c==3.75 && d==4.125 && e==5.5);
    return 88.125;
}
enum { LocalPedRva=0xab56e38, TestHandle=0x60001 };
static uint8_t *mock_owner,*mock_ped,*mock_draw;
static unsigned restored,finished;
static uint8_t *owner_for_handle(uint32_t handle)
{
    assert(handle==TestHandle || handle==TestHandle+1);
    return mock_owner;
}
static void native_refresh(uint8_t *draw,uint8_t *ped,uint8_t *view,uint8_t flag)
{
    assert(draw==mock_draw && ped==mock_ped && view==mock_owner+0xc8 && flag==1);
    assert(!appearance_active && !draw_scope);
    ++restored;
}
static void native_finish(uint8_t *draw,uint8_t *ped,unsigned flag)
{
    assert(draw==mock_draw && ped==mock_ped && flag==1 && restored==finished+1);
    ++finished;
}
static void test_tick_and_restore(void)
{
    parse_sample(sample_038);
    uint8_t *image=VirtualAlloc(NULL,LocalPedRva+8,MEM_RESERVE,PAGE_READWRITE);
    assert(image && VirtualAlloc(image+LocalPedRva,8,MEM_COMMIT,PAGE_READWRITE));
    appearance_game=image;
    typedef uint64_t (*Integers)(uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
    typedef double (*Doubles)(double,double,double,double,double);
    Integers call_int=(Integers)(void *)face_core_input;
    Doubles call_double=(Doubles)(void *)face_core_input;
    face_core_input_original=(void *)integer_input;
    assert(call_int(11,22,33,44,55,66)==UINT64_C(0xaabbccddeeff0011) && !face_controls.owner);
    face_core_ready=face_core_busy=1;
    assert(call_int(11,22,33,44,55,66)==UINT64_C(0xaabbccddeeff0011) && !face_controls.owner);
    face_core_busy=0;
    assert(call_int(11,22,33,44,55,66)==UINT64_C(0xaabbccddeeff0011));
    assert(face_controls.owner==GetCurrentThreadId() && !face_core_busy && !appearance_active);
    face_core_input_original=(void *)vector_input;
    assert(call_double(1.25,2.5,3.75,4.125,5.5)==88.125);
    face_core_ready=0;
    face_core_input_original=NULL;
    _Alignas(16) uint8_t ped[0xa0]={0},model[0x68]={0},owner[0xc8+ViewBytes]={0};
    _Alignas(16) uint8_t draw[0x158]={0},vtable[0x1b0]={0},render[16]={0};
    _Alignas(16) uint8_t other_ped[sizeof(ped)],other_draw[sizeof(draw)],other_owner[sizeof(owner)];
    _Alignas(16) uint8_t other_render[16]={0};
    mock_owner=owner;
    mock_ped=ped;
    mock_draw=draw;
    face_core_owner=owner_for_handle;
    finish_wardrobe_refresh=native_finish;
    FIELD(uint8_t *,image,LocalPedRva)=ped;
    FIELD(uint8_t *,ped,0x20)=model;
    FIELD(uint64_t,model,0x60)=LUCIA_MODEL;
    FIELD(uint32_t,ped,0x9c)=TestHandle;
    FIELD(uint8_t *,ped,0x28)=draw;
    FIELD(uint8_t *,owner,8)=ped;
    FIELD(uint32_t,owner,0x160)=1;
    FIELD(uint8_t *,draw,0)=vtable;
    for (unsigned i=0;i<8;++i) {
        FIELD(uint8_t *,draw,0x150)=NULL;
        face_core_poll(true,(i&1)!=0);
        assert(appearance_active && !displayed && valentina_hair_on==(LONG)(i&1) && !stream.word);
        /* Simulate an installed display while the owner becomes unavailable.
           Only the native view may be passed to the restore callback. */
        displayed=TRUE;
        FIELD(uint8_t *,draw,0x150)=render;
        previous_render=render;
        previous_display=&retained[0];
        previous_display->copy=(DisplayCopy){
            .face_replaced=true,.ped=ped,.draw=draw,.owner_view=owner+0xc8,
            .actor_generation=actor_generation,.player_handle=TestHandle,.local_handle=TestHandle
        };
        publish_display(previous_display,render);
        /* Multiple live snapshots of one render need exactly one refresh. */
        retained[1].copy=previous_display->copy;
        publish_display(&retained[1],render);
        FIELD(uint8_t *,owner,8)=NULL;
        face_core_poll(false,true);
        assert(!appearance_active && displayed && restored==i);
        FIELD(uint8_t *,owner,8)=ped;
        FIELD(void *,vtable,0x1a8)=NULL;
        face_core_poll(false,true);
        assert(displayed && restored==i);
        FIELD(void *,vtable,0x1a8)=(void *)native_refresh;
        if (i) {
            FIELD(uint8_t *,image,LocalPedRva)=NULL;
            face_core_poll(false,true);
            assert(!displayed && !appearance_active && restored==i);
            FIELD(uint8_t *,image,LocalPedRva)=ped;
        }
        if (i>=2) {
            /* Same handle on another ped, same ped with a different handle,
               new wardrobe, new draw and new render are all mismatches. */
            memcpy(other_ped,ped,sizeof(ped));
            FIELD(uint8_t *,image,LocalPedRva)=other_ped;
            FIELD(uint8_t *,owner,8)=other_ped;
            face_core_poll(false,true);
            FIELD(uint8_t *,image,LocalPedRva)=ped;
            FIELD(uint8_t *,owner,8)=ped;
            FIELD(uint32_t,ped,0x9c)=TestHandle+1;
            face_core_poll(false,true);
            FIELD(uint32_t,ped,0x9c)=TestHandle;
            memcpy(other_owner,owner,sizeof(owner));
            mock_owner=other_owner;
            face_core_poll(false,true);
            mock_owner=owner;
            memcpy(other_draw,draw,sizeof(draw));
            FIELD(uint8_t *,ped,0x28)=other_draw;
            face_core_poll(false,true);
            FIELD(uint8_t *,ped,0x28)=draw;
            FIELD(uint8_t *,draw,0x150)=other_render;
            face_core_poll(false,true);
            FIELD(uint8_t *,draw,0x150)=render;
            assert(restored==i && finished==i);
        }
        for (unsigned tick=0;tick<32;++tick) face_core_poll(false,true);
        assert(!displayed && restored==i+1 && finished==restored);
        face_core_poll(false,true);
        assert(!appearance_active && restored==i+1);
        publish_display(&retained[0],NULL);
        publish_display(&retained[1],NULL);
    }
    FIELD(uint8_t *,image,LocalPedRva)=NULL;
    face_core_poll(true,true);
    assert(!appearance_active && !previous_ped && VirtualFree(image,0,MEM_RELEASE));
    appearance_game=NULL;
    puts("FaceCore tick: real assembly argument/return forwarding, reentry blocked, mock native restore x8.");
    puts("FaceCore recovery: player gap, mismatched ped/handle/owner/draw/render, 32 paused ticks, no duplicate redraw.");
}

#ifndef STUDIO_CORE
int main(void)
{
    test_cold_start();
    test_controls();
    test_tick_and_restore();
    test_face_templates();
    puts("FaceCore fixtures passed: templates, render lifetime, local/external makeup, hair, skin and shops.");
    return 0;
}
#endif
