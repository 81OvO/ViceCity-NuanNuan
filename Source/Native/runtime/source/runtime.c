/* SPDX-License-Identifier: GPL-3.0-or-later */
#define MANDY_RUNTIME_BUILD
#ifdef STUDIO_CORE
#define CORE_NAME "StudioCore"
#elif defined(FACE_CORE)
#define CORE_NAME "FaceCore"
#endif
#include "mandy_bridge.inc"

#ifndef FACE_CORE
static HMODULE runtime_module;
static HMODULE title_module;
static ULONGLONG import_deadline;
static enum MandyStatus status = MandyWaiting;
#endif
#if defined(NUANNUAN_FACE) && (!defined(FACE_CORE) || defined(STUDIO_CORE))
static volatile LONG native_makeup_ready;

/* Only the legacy workbench offers this bridge to a separate plugin. */
#ifdef STUDIO_CORE
#ifndef NUANNUAN_LIVE
static __attribute__((unused))
#endif
#else
__declspec(dllexport)
#endif
int NuanNuanNativeMakeupV1(unsigned command,uint32_t wearer)
{
    if (command>3 || !InterlockedCompareExchange(&native_makeup_ready,0,0) || !story_ready()) return 0;
    if (!command && !wearer) return 1;
    if (!wearer) return 0;
    uint8_t *ped=local_ped();
    if (ped_model(ped)!=LUCIA_MODEL || FIELD(uint32_t,ped,0x9c)!=wearer) return 0;
    if (!command) return 1;
    if (command==1) {
        if ((uint32_t)InterlockedExchange(&native_makeup_wearer,(LONG)wearer)==wearer) return 2;
        InterlockedExchange(&needs_draw,1);
        return 1;
    }
    if (command==2) {
        if ((uint32_t)InterlockedCompareExchange(&native_makeup_wearer,0,(LONG)wearer)!=wearer) return 2;
        InterlockedExchange(&needs_draw,1);
        return 1;
    }
    if (!native_makeup_for(wearer)) return 0;
    if (!DONOR_MODEL) return 1;
    uint8_t *owner=current_owner(ped);
    uint8_t *draw=FIELD(uint8_t *,ped,0x28);
    if (!owner || !draw) return 0;
    uint8_t *view=owner+WardrobeViewOffset;
    uint64_t key;
    if (!wardrobe_key(view,&key)) return 0;
    DisplayCopy *copy=display_for_skin(FIELD(uint8_t *,draw,0x150),ped,draw,view);
    bool confirmed=copy && copy->native_makeup && copy->wardrobe==key;
    finish_reading_display(copy);
    return confirmed;
}
#endif

static BOOL compatible_image(HMODULE game, DWORD timestamp)
{
    MODULEINFO info;
    const uint8_t *base = (const uint8_t *)game;
    if (timestamp != 1794606036u ||
        !K32GetModuleInformation(GetCurrentProcess(), game, &info, sizeof(info)) ||
        info.lpBaseOfDll != base || !image_readable(base, info.SizeOfImage, 0, 4096))
        return FALSE;
    const IMAGE_DOS_HEADER *dos = (const void *)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < (LONG)sizeof(*dos) ||
        (DWORD)dos->e_lfanew > 4096 - sizeof(IMAGE_NT_HEADERS64))
        return FALSE;
    const IMAGE_NT_HEADERS64 *nt = (const void *)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        nt->FileHeader.TimeDateStamp != timestamp ||
        nt->FileHeader.SizeOfOptionalHeader != sizeof(nt->OptionalHeader) ||
        nt->OptionalHeader.SizeOfImage != info.SizeOfImage)
        return FALSE;
    DWORD sections = (DWORD)((const uint8_t *)IMAGE_FIRST_SECTION(nt) - base);
    return image_readable(base, info.SizeOfImage, sections,
                          nt->FileHeader.NumberOfSections * sizeof(IMAGE_SECTION_HEADER)) &&
           matches_title_layout(base, nt);
}

#ifndef FACE_CORE
/* ViceHook serializes script ticks and plugin reloads on the same game thread.
   The title can call installed appearance callbacks on other threads. All their
   code and retained appearance data live here or in the referenced payload. */
int MandyStartV1(void *image, DWORD timestamp)
{
    /* An ASI hot reload gets a new fiber even though this runtime stays loaded. */
    if (status!=MandyWaiting) {
        if (status==MandyReady) connect_outfit_reader();
        return status;
    }
    if (!runtime_module) {
        HMODULE self;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                (LPCWSTR)(uintptr_t)&MandyStartV1, &self))
            return (status = MandyFailed);
        runtime_module = self;
#if defined(PRICILLA) && defined(PRICILLA_VALENTINA_BODY)
        if (!sibling_path(lucia_shape_config_path,self,L"nuannuan-shape.cfg")) lucia_shape_config_path[0]=L'\0';
        if (!sibling_path(lucia_fitness_reference_path,self,L"nuannuan-fitness.ref")) lucia_fitness_reference_path[0]=L'\0';
#endif
        wchar_t path[PATH_CAPACITY];
#if defined(NUANNUAN_FACE)
        if (sibling_path(path, self, L"nuannuan-face.log")) {
#elif defined(STYLIST)
        if (sibling_path(path, self, L"stylist.log")) {
#elif defined(NPC038)
        if (sibling_path(path, self, L"npc038.log")) {
#elif defined(PRICILLA) && defined(NICOLE_STANDALONE)
        if (sibling_path(path, self, L"pricilla.log")) {
#elif defined(VALENTINA_BODY)
        if (sibling_path(path, self, L"valentina9.log")) {
#elif defined(VALENTINA) && defined(NICOLE_PROBE)
        if (sibling_path(path, self, L"valentina-probe.log")) {
#elif defined(VALENTINA)
        if (sibling_path(path, self, L"valentina5.log")) {
#elif defined(NICOLE_PROBE)
        if (sibling_path(path, self, L"nicole-probe.log")) {
#elif defined(NICOLE_STANDALONE)
        if (sibling_path(path, self, L"nicole-standalone.log")) {
#elif defined(NICOLE_TEST)
        if (sibling_path(path, self, L"nicole-test3.log")) {
#else
        if (sibling_path(path, self, L"everyone-is-mandy.log")) {
#endif
            log_file = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        }
        log_line("[Mandy/LARP] Opening the ViceHook title image.");
#ifdef NUANNUAN_FACE
        load_nuannuan_face(self);
        if (!sibling_path(studio_palette_path,self,L"nuannuan-palette.cfg")) studio_palette_path[0]=L'\0';
#elif defined(NPC038)
        if (!sibling_path(pricilla_tone_cache_path,self,L"npc038-pricilla-tone-v1.cache"))
            pricilla_tone_cache_path[0]=L'\0';
#endif
        import_deadline = GetTickCount64() + 180000;
    }
    if (!title_module && image) {
        HMODULE game;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)image, &game)) {
            log_error("Could not retain the ViceHook title image", GetLastError());
            return (status = MandyFailed);
        }
        if ((void *)game != image || !compatible_image(game, timestamp)) {
            FreeLibrary(game);
            log_line("[Mandy/LARP] Unsupported title build or image layout.");
            return (status = MandyFailed);
        }
        title_module = game;
    }
    if (!title_module || !game_imports_bound((const uint8_t *)title_module)) {
        if (GetTickCount64() < import_deadline) return MandyWaiting;
        log_line("[Mandy/LARP] Timed out waiting for the title and its imports.");
        return (status = MandyFailed);
    }
    status = attach_payload(runtime_module, (uint8_t *)title_module, timestamp) ? MandyReady : MandyFailed;
#ifdef NUANNUAN_FACE
    if (status==MandyReady) InterlockedExchange(&native_makeup_ready,1);
#endif
    if (status==MandyReady) connect_outfit_reader();
    return status;
}

void MandyInputV1(uint32_t navigation, enum MandyCommand command)
{
    if (status != MandyReady) return;
    valentina_poll_keys();
    sample_story_outfit();
    if (navigation_state) publish_navigation(navigation_state, navigation);
    if (command == MandyMenu && owns_menu_key) {
        int result = queue_action("menu", sizeof("menu") - 1);
        log_error(HOST_MENU_KEY " menu queue result", (unsigned long)result);
    } else if (command == MandyRestore && owns_restore_key) {
#ifdef PRICILLA_VALENTINA_BODY
        InterlockedExchange(&valentina_body_on,0);
        InterlockedExchange(&needs_draw,1);
#endif
        int result = queue_action("restore_all", sizeof("restore_all") - 1);
        log_error(HOST_RESTORE_KEY " restore queue result", (unsigned long)result);
    }
}

#endif
#if defined(NICOLE_STANDALONE)
/* Without ViceHook: LARP loads this DLL from mods\ directly. ViceHook's tick
   hook on PLAYER_PED_ID blocks WorldSmith's script thread, so this build finds
   the title image itself and polls keys on its own thread instead. */
#define TITLE_TIMESTAMP 1794606036u

#if defined(PRICILLA) && (!defined(FACE_CORE) || defined(STUDIO_CORE))
/* This is an installation marker, not a claim that the plugin has loaded. */
#ifdef STUDIO_CORE
static bool pricilla_shop_mode_for_module(const wchar_t *module)
{
    size_t prefix=studio_root_prefix(module);
    if (!prefix) return false;
    wchar_t path[PATH_CAPACITY];
    memcpy(path,module,prefix*sizeof(*path));
#else
static bool pricilla_shop_mode_for_exe(const wchar_t *exe)
{
    wchar_t path[PATH_CAPACITY];
    size_t length=wcslen(exe);
    if (length>=ARRAYSIZE(path)) return false;
    memcpy(path,exe,(length+1)*sizeof(*path));
    wchar_t *leaf=wcsrchr(path,L'\\');
    if (!leaf || _wcsicmp(leaf+1,L"vodka.exe")) return false;
    size_t prefix=(size_t)(leaf+1-path);
#endif
    static const wchar_t core[]=L"vise_core.dll";
    static const wchar_t plugin[]=L"plugins\\ExtendedShops.asi";
    if (prefix+ARRAYSIZE(core)>ARRAYSIZE(path) || prefix+ARRAYSIZE(plugin)>ARRAYSIZE(path)) return false;
    memcpy(path+prefix,core,sizeof(core));
    DWORD a=GetFileAttributesW(path);
    if (a==INVALID_FILE_ATTRIBUTES || (a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))) return false;
    memcpy(path+prefix,L"plugins",sizeof(L"plugins"));
    a=GetFileAttributesW(path);
    if (a==INVALID_FILE_ATTRIBUTES || !(a&FILE_ATTRIBUTE_DIRECTORY) || (a&FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    memcpy(path+prefix,plugin,sizeof(plugin));
    a=GetFileAttributesW(path);
    return a!=INVALID_FILE_ATTRIBUTES && !(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
#ifndef STUDIO_CORE
static bool pricilla_shop_mode(void)
{
    wchar_t path[PATH_CAPACITY];
    DWORD length=GetModuleFileNameW(NULL,path,ARRAYSIZE(path));
    return length && length<ARRAYSIZE(path) && pricilla_shop_mode_for_exe(path);
}
#endif
static void pricilla_shop_defaults(bool enabled)
{
    if (enabled) {
        InterlockedExchange(&valentina_hair_on,0);
        InterlockedExchange(&valentina_makeup,0);
    }
}
#endif

static HMODULE find_title_image(void)
{
    HMODULE main_program=GetModuleHandleW(NULL);
    if (!main_program) return NULL;
    HMODULE modules[1024];
    DWORD needed = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &needed)) return NULL;
    DWORD count = needed / sizeof(HMODULE);
#ifdef STUDIO_CORE
    if (count > ARRAYSIZE(modules)) return NULL;
    HMODULE found=NULL;
#else
    if (count > ARRAYSIZE(modules)) count=ARRAYSIZE(modules);
#endif
    for (DWORD i = 0; i < count; ++i) {
        if (modules[i]==main_program) continue;
        const uint8_t *base = (const uint8_t *)modules[i];
        if (!image_readable(base, 4096, 0, 4096)) continue;
        const IMAGE_DOS_HEADER *dos = (const void *)base;
        if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < (LONG)sizeof(*dos) ||
            (DWORD)dos->e_lfanew > 4096 - sizeof(IMAGE_NT_HEADERS64)) continue;
        const IMAGE_NT_HEADERS64 *nt = (const void *)(base + dos->e_lfanew);
        if (nt->Signature == IMAGE_NT_SIGNATURE && nt->FileHeader.TimeDateStamp == TITLE_TIMESTAMP) {
#ifdef STUDIO_CORE
            if (found) return NULL;
            found=modules[i];
#else
            return modules[i];
#endif
        }
    }
#ifdef STUDIO_CORE
    return found;
#else
    return NULL;
#endif
}

#ifdef FACE_CORE
#include "face_core.inc"
#else
static bool key_down(int key)
{
    return GetAsyncKeyState(key) < 0;
}

static uint32_t navigation_keys(void)
{
    /* Same bit layout as entry.cpp: the payload reads these as its own key enum. */
    return (uint32_t)key_down(VK_BACK)         | ((uint32_t)key_down(VK_RETURN) << 2) |
           ((uint32_t)key_down(VK_LEFT) << 14) | ((uint32_t)key_down(VK_UP) << 15) |
           ((uint32_t)key_down(VK_RIGHT) << 16) | ((uint32_t)key_down(VK_DOWN) << 17);
}

static DWORD WINAPI standalone_main(LPVOID unused)
{
    (void)unused;
    HMODULE game = NULL;
    for (ULONGLONG deadline = GetTickCount64() + 600000; !game; Sleep(500)) {
        game = find_title_image();
        if (!game && GetTickCount64() > deadline) return 0;
    }
#if defined(PRICILLA)
    bool shop_mode=pricilla_shop_mode();
    pricilla_shop_defaults(shop_mode);
#endif
    int result;
    while ((result = MandyStartV1(game, TITLE_TIMESTAMP)) == MandyWaiting) Sleep(250);
    if (result != MandyReady) {
#if defined(PRICILLA)
        log_line("[Pricilla/standalone] Appearance runtime unavailable.");
#else
        log_line("[Nicole/standalone] Appearance runtime unavailable.");
#endif
        return 0;
    }
#if defined(PRICILLA)
    log_line("[Pricilla/standalone] 独立模式已连接，Ctrl+F2 打开菜单，Ctrl+Shift+F2 恢复。");
#ifdef NPC038
    if (shop_mode) log_line("[" DONOR_NAME "/standalone] 检测到商店模式文件；默认保留原生发型，可用 Home 切换。");
#else
    if (shop_mode) log_line("[Pricilla/standalone] 检测到商店模式文件；发型和妆容默认保留原生，可用 Home/PageDown 切换。");
#endif
#ifdef PRICILLA_VALENTINA_BODY
    log_line("[Pricilla/standalone] 默认开启瓦伦蒂娜体型、露西亚外观肌肉固定值、胸型和腿型微调，PageUp 切换并还原。");
#endif
    const int menu_key = VK_F2;
#else
    log_line("[Nicole/standalone] 独立模式已连接（不经 ViceHook），Ctrl+F5 打开菜单。");
    const int menu_key = VK_F5;
#endif
    const DWORD process = GetCurrentProcessId();
    bool previous_f5 = true;
    uint32_t held_on_focus = UINT32_MAX;
    for (;; Sleep(16)) {
        DWORD owner = 0;
        HWND foreground = GetForegroundWindow();
        if (foreground) GetWindowThreadProcessId(foreground, &owner);
        if (owner != process) {
            previous_f5 = true;
            held_on_focus = UINT32_MAX;
            MandyInputV1(0, MandyNoCommand);
            continue;
        }
        uint32_t down = navigation_keys();
        held_on_focus &= down;
        bool f5 = key_down(menu_key);
        enum MandyCommand command = MandyNoCommand;
        if (f5 && !previous_f5 && key_down(VK_CONTROL) && !key_down(VK_MENU))
            command = key_down(VK_SHIFT) ? MandyRestore : MandyMenu;
        MandyInputV1(down & ~held_on_focus, command);
        previous_f5 = f5;
    }
}

#endif
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        HANDLE thread = CreateThread(NULL, 0, standalone_main, NULL, 0, NULL);
        if (thread) CloseHandle(thread);
    }
    return TRUE;
}
#endif
