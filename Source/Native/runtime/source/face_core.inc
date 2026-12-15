/* SPDX-License-Identifier: GPL-3.0-or-later
 * Offline story host. See viper-community/viper e05638128b36,
 * crates/viper-layout/src/game.rs (INPUT_DISPATCH), crates/viper/src/lib.rs
 * (x64 input arguments) and crates/viper/src/runtime.rs (worker handoff).
 * The title schedules input jobs on different threads. Our loader thread
 * never polls keys, resolves actors, streams assets or requests a redraw. */
#if !defined(NUANNUAN_FACE) || defined(PRICILLA_VALENTINA_BODY) != defined(STUDIO_CORE)
#error Both hosts need the template reader. Only StudioCore includes body overrides.
#endif

/* Build marker for static export inspection. Loading a DLL runs DllMain. */
#ifdef STUDIO_CORE
__declspec(dllexport) uint32_t NuanNuanStudioCoreV1(void) { return 1; }
#else
__declspec(dllexport) uint32_t NuanNuanFaceCoreV1(void) { return 1; }
#endif

enum { CoreF2=1, CoreHome=2, CoreCtrl=4, CoreShift=8, CoreAlt=16, CorePageUp=32, CoreHandoffMs=500 };
typedef struct {
    DWORD owner;
    ULONGLONG last;
    unsigned held;
    bool enabled,hair;
#ifdef STUDIO_CORE
    bool body;
#endif
} FaceControls;
#ifdef STUDIO_CORE
enum { CoreHeld=CoreF2|CoreHome|CorePageUp };
static FaceControls face_controls={.held=CoreHeld,.enabled=true,.hair=true,.body=true};
#else
enum { CoreHeld=CoreF2|CoreHome };
static FaceControls face_controls={.held=CoreHeld,.enabled=true,.hair=true};
#endif
static volatile LONG face_core_ready,face_core_busy;

#ifdef NUANNUAN_LIVE
/* Only the C++ story callback consumes this permission. A later recovery
   can never revive a command from before a pause or an uncertain session. */
extern bool nnAttachStory(uint8_t *game);
void nnStoryLog(const char *line) { log_line(line); }
void nnDropPreview(void)
{
    if (InterlockedExchange(&native_makeup_wearer,0)) InterlockedExchange(&needs_draw,1);
}
uint64_t nnStoryPermit(void)
{
    if (!InterlockedCompareExchange(&face_core_ready,0,0)) return 0;
    AcquireSRWLockExclusive(&story_lock);
    uint64_t permit=!live_paused && story_check_locked(false,0) ? live_epoch : 0;
    ReleaseSRWLockExclusive(&story_lock);
    return permit;
}
#endif

/* Capture edges even on other input jobs. Only the current owner may
   consume the resulting settings. A held key on focus gain is ignored. */
static bool face_controls_step(FaceControls *s,DWORD thread,ULONGLONG now,bool focused,unsigned down)
{
    unsigned pressed=focused ? down&~s->held : 0;
    s->held=focused ? down : CoreHeld;
    if ((pressed&CoreF2) && (down&(CoreCtrl|CoreAlt))==CoreCtrl)
        s->enabled=!(down&CoreShift);
    if ((pressed&CoreHome) && !(down&(CoreCtrl|CoreAlt|CoreShift)) && s->enabled)
        s->hair=!s->hair;
#ifdef STUDIO_CORE
    if ((pressed&CorePageUp) && !(down&(CoreCtrl|CoreAlt|CoreShift)) && s->enabled)
        s->body=!s->body;
#endif
    if (s->owner && s->owner!=thread && (now<=s->last || now-s->last<=CoreHandoffMs))
        return false;
    s->owner=thread;
    s->last=now;
    return true;
}

#ifdef STUDIO_CORE
#include "lucia_instance_scale.h"
#endif
static void face_core_poll(bool enabled,bool hair)
{
    static bool active=true;
    if (active!=enabled) {
        active=enabled;
#ifdef STUDIO_CORE
        // Restore while we still have the old story epoch, before pausing.
        if (!enabled) stop_instance_scale("pause");
#endif
#ifdef NUANNUAN_LIVE
        AcquireSRWLockExclusive(&story_lock);
        live_paused=!enabled;
        ++live_epoch;
        if (!enabled) nnDropPreview();
        ReleaseSRWLockExclusive(&story_lock);
#endif
        InterlockedExchange(&needs_draw,1);
        next_draw=0;
#ifdef STUDIO_CORE
        log_line(enabled ? "[StudioCore/switch] resumed" : "[StudioCore/switch] paused restore=requested");
#else
        log_line(enabled ? "[FaceCore/switch] face=enabled" : "[FaceCore/switch] face=disabled restore=requested");
#endif
    }
#ifdef STUDIO_CORE
    /* Keep the user's Page Up preference across temporary suspension.
       update_appearance gates the body separately from donor selection. */
    if (InterlockedExchange(&valentina_body_on,face_controls.body)!=(LONG)face_controls.body) {
        InterlockedExchange(&needs_draw,1);
        log_line(face_controls.body ? "[StudioCore/switch] body=enabled" : "[StudioCore/switch] body=disabled");
    }
#endif
    if (InterlockedExchange(&valentina_hair_on,hair)!=(LONG)hair) {
        InterlockedExchange(&needs_draw,1);
        log_line(hair ? "[" CORE_NAME "/switch] hair=template" : "[" CORE_NAME "/switch] hair=native");
    }
    /* Disabled ticks still have to retire snapshots and restore live views. */
    update_appearance(enabled);
}

void face_core_tick(void)
{
    if (!InterlockedCompareExchange(&face_core_ready,0,0) ||
        InterlockedCompareExchange(&face_core_busy,1,0)) return;
    DWORD process=0;
    HWND window=GetForegroundWindow();
    if (window) GetWindowThreadProcessId(window,&process);
    bool focused=process==GetCurrentProcessId();
#ifdef STUDIO_CORE
    bool ready=story_check(true,GetTickCount64());
    if (!ready) focused=false;
#endif
    unsigned down=0;
    if (focused) {
        if (GetAsyncKeyState(VK_F2)<0) down|=CoreF2;
        if (GetAsyncKeyState(VK_HOME)<0) down|=CoreHome;
#ifdef STUDIO_CORE
        if (GetAsyncKeyState(VK_PRIOR)<0) down|=CorePageUp;
#endif
        if (GetAsyncKeyState(VK_CONTROL)<0) down|=CoreCtrl;
        if (GetAsyncKeyState(VK_SHIFT)<0) down|=CoreShift;
        if (GetAsyncKeyState(VK_MENU)<0) down|=CoreAlt;
    }
    DWORD owner=face_controls.owner;
    if (face_controls_step(&face_controls,GetCurrentThreadId(),GetTickCount64(),focused,down)) {
        if (!owner) log_line("[" CORE_NAME "/tick] title input callback entered");
        if (story_ready()) face_core_poll(face_controls.enabled,face_controls.hair);
#ifdef STUDIO_CORE
        if (ready) {
            // Disabled scales only service the config watch. Active reads and
            // every write recheck the story inside scale_current().
            if (face_controls.enabled) poll_instance_scale(GetTickCount64());
        }
#endif
    }
    InterlockedExchange(&face_core_busy,0);
}

static HANDLE face_core_log(const wchar_t *path)
{
    static const char marker[]="[" CORE_NAME "/v1]\r\n";
    HANDLE file=CreateFileW(path,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,NULL,
                            OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,NULL);
    if (file==INVALID_HANDLE_VALUE) return file;
    bool existing=GetLastError()==ERROR_ALREADY_EXISTS;
    BY_HANDLE_FILE_INFORMATION info;
    char header[sizeof(marker)-1];
    DWORD count=0;
    if (GetFileType(file)!=FILE_TYPE_DISK || !GetFileInformationByHandle(file,&info) ||
        (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
        info.nNumberOfLinks!=1 ||
        (existing && (!ReadFile(file,header,sizeof(header),&count,NULL) || count!=sizeof(header) ||
                      memcmp(marker,header,sizeof(header)) || !SetEndOfFile(file))) ||
        (!existing && (!WriteFile(file,marker,sizeof(header),&count,NULL) || count!=sizeof(header)))) {
        CloseHandle(file);
        return INVALID_HANDLE_VALUE;
    }
    return file;
}

static bool face_core_attach(uint8_t *game)
{
#ifdef STUDIO_CORE
    const IMAGE_NT_HEADERS64 *nt=(const void *)(game+((const IMAGE_DOS_HEADER *)game)->e_lfanew);
    enum GuardLayout layout=guard_layout(game,nt->OptionalHeader.SizeOfImage,true);
    if (layout==StoryUnsupported) {
        log_line("[StudioCore/story] unsupported session layout, inactive");
        return false;
    }
    guard_unavailable=layout!=StoryWithGuard;
#else
    if (!DONOR_MODEL) return false;
#endif
    MH_STATUS result=MH_Initialize();
    if (result!=MH_OK) {
        log_error(CORE_NAME " initialization failed",result);
        return false;
    }
    result=create_appearance_hooks(game);
    if (result!=MH_OK) {
        log_error(CORE_NAME " registration failed",result);
        MH_Uninitialize();
        return false;
    }
#ifdef NUANNUAN_LIVE
    if (!nnAttachStory(game))
        log_line("[NuanNuan/live] unsupported callback or read layout, capture and preview disabled");
#endif
    result=MH_EnableHook(MH_ALL_HOOKS);
    if (result!=MH_OK) {
        log_error(CORE_NAME " enable failed",result);
        MH_STATUS rollback=MH_DisableHook(MH_ALL_HOOKS);
        if (rollback!=MH_OK) log_error(CORE_NAME " rollback incomplete",rollback);
        /* In-flight render callbacks may still return through a trampoline.
           Leave them pinned. The input gate stays closed. */
        return false;
    }
#ifdef STUDIO_CORE
    AcquireSRWLockExclusive(&story_lock);
    story.image=game;
    ReleaseSRWLockExclusive(&story_lock);
    log_line("[StudioCore/loader.ready] Ctrl+Shift+F2 pause | Ctrl+F2 resume | Home hair | Page Up body");
    InterlockedExchange(&native_makeup_ready,1);
#else
    log_line("[FaceCore/loader.ready] Ctrl+Shift+F2 pause | Ctrl+F2 resume | Home hair");
#endif
    InterlockedExchange(&face_core_ready,1);
    return true;
}

#ifdef STUDIO_CORE
static void studio_core_config(HMODULE self,bool shop_mode)
{
    wchar_t path[PATH_CAPACITY];
    if (sibling_path(path,self,L"nuannuan-face.log")) log_file=face_core_log(path);
    if (!sibling_path(lucia_shape_config_path,self,L"nuannuan-shape.cfg")) lucia_shape_config_path[0]=L'\0';
    if (!sibling_path(instance_scale_path,self,L"nuannuan-scale.cfg")) instance_scale_path[0]=L'\0';
    if (!sibling_path(lucia_fitness_reference_path,self,L"nuannuan-fitness.ref")) lucia_fitness_reference_path[0]=L'\0';
    if (!sibling_path(studio_palette_path,self,L"nuannuan-palette.cfg")) studio_palette_path[0]=L'\0';
    load_nuannuan_face(self);
    /* Check optional installation markers only. Preserve workbench defaults
       without loading or communicating with the external shop plugin. */
    pricilla_shop_defaults(shop_mode);
    face_controls.hair=InterlockedCompareExchange(&valentina_hair_on,0,0)!=0;
    if (shop_mode) log_line("[StudioCore/config] shop defaults, Home toggles template hair");
    if (!DONOR_MODEL) log_line("[StudioCore/config] native face, independent body controls");
}
#endif

static DWORD WINAPI standalone_main(LPVOID unused)
{
    (void)unused;
    HMODULE self;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            (LPCWSTR)(uintptr_t)&standalone_main,&self)) return 0;
#ifdef STUDIO_CORE
    wchar_t module[PATH_CAPACITY];
    DWORD length=GetModuleFileNameW(self,module,ARRAYSIZE(module));
    if (!length || length>=ARRAYSIZE(module) || !studio_claim_session(module,self,&studio_session)) {
        log_line("[StudioCore/inactive] runtime file or deployment session unavailable");
        return 0;
    }
    studio_core_config(self,pricilla_shop_mode_for_module(module));
#else
    wchar_t path[PATH_CAPACITY];
    if (sibling_path(path,self,L"nuannuan-face-core.log")) log_file=face_core_log(path);
    load_nuannuan_face(self);
    if (!DONOR_MODEL) {
        log_line("[FaceCore/inactive] no valid template, no hooks installed");
        return 0;
    }
    if (!sibling_path(studio_palette_path,self,L"nuannuan-palette.cfg")) studio_palette_path[0]=L'\0';
#endif
    log_line("[" CORE_NAME "/wait] looking for supported title timestamp 1794606036");
    ULONGLONG deadline=GetTickCount64()+600000;
    HMODULE game;
    while (!(game=find_title_image())) {
        if (GetTickCount64()>=deadline) {
            log_line("[" CORE_NAME "/inactive] supported title not found");
            return 0;
        }
        Sleep(500);
    }
    HMODULE retained_title;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCWSTR)game,&retained_title))
        return 0;
    if (retained_title!=game || !compatible_image(game,TITLE_TIMESTAMP)) {
        FreeLibrary(retained_title);
        log_line("[" CORE_NAME "/inactive] unsupported image layout");
        return 0;
    }
    deadline=GetTickCount64()+180000;
    while (!game_imports_bound((const uint8_t *)game)) {
        if (GetTickCount64()>=deadline) {
            FreeLibrary(retained_title);
            log_line("[" CORE_NAME "/inactive] title imports unavailable");
            return 0;
        }
        Sleep(250);
    }
    /* Keep both modules alive after registering native callbacks. */
    if (!face_core_attach((uint8_t *)game)) log_line("[" CORE_NAME "/inactive] appearance unavailable");
    return 0;
}
