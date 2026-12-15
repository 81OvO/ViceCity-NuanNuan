/* SPDX-License-Identifier: GPL-3.0-or-later */
#define WIN32_LEAN_AND_MEAN
#define PSAPI_VERSION 2
#include <windows.h>
#include <psapi.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "MinHook.h"
#include "game_layout.h"
#define PATH_CAPACITY 1024
#ifndef FACE_CORE
#include "mandy_api.h"

#define LINK_MAGIC UINT64_C(0x314b4e4c52504956)
#define LINK_ABI 2
#define CONFIG_CAPACITY 4096
#if defined(PRICILLA) && defined(NICOLE_STANDALONE)
#define HOST_MENU_KEY "Ctrl+F2"
#define HOST_RESTORE_KEY "Ctrl+Shift+F2"
#else
#define HOST_MENU_KEY "Ctrl+F5"
#define HOST_RESTORE_KEY "Ctrl+Shift+F5"
#endif

/* The VIper ABI used by the original Everyone Is Mandy 0.1.0 payload. */
typedef struct {
    uint64_t magic;
    uint32_t abi;
    volatile LONG linked;
    uint64_t game_base;
    uint64_t hook_resume;
    uint32_t payload_rva;
    uint32_t payload_size;
    uint32_t game_timestamp;
    uint32_t mod_index_and_count;
    uint64_t imports[LINK_IMPORT_COUNT];
    char config[CONFIG_CAPACITY];
} ViperLink;

_Static_assert(offsetof(ViperLink, hook_resume) == 24, "VIPER_LINK hook offset");
_Static_assert(offsetof(ViperLink, imports) == 48, "VIPER_LINK imports offset");
_Static_assert(offsetof(ViperLink, config) == 232, "VIPER_LINK config offset");
_Static_assert(sizeof(ViperLink) == 4328, "VIPER_LINK size");

static const char default_config[] =
    "[mod]\n"
    "enabled = true\n"
    "from = \"lucia\"\n"
    "to = \"mandy\"\n\n"
    "[keys]\n"
    "menu = \"" HOST_MENU_KEY "\"\n"
    "everyone_but_jason_mandy = \"none\"\n"
    "restore_all = \"" HOST_RESTORE_KEY "\"\n";
#endif

static HANDLE log_file = INVALID_HANDLE_VALUE;

static void log_line(const char *message)
{
    DWORD written;
    OutputDebugStringA(message);
    OutputDebugStringA("\r\n");
    if (log_file != INVALID_HANDLE_VALUE) {
        WriteFile(log_file, message, (DWORD)strlen(message), &written, NULL);
        WriteFile(log_file, "\r\n", 2, &written, NULL);
    }
}

static void log_error(const char *operation, unsigned long error)
{
    char message[240];
    snprintf(message, sizeof(message), "%s (code %lu).", operation, error);
    log_line(message);
}

static BOOL sibling_path(wchar_t path[PATH_CAPACITY], HMODULE self, const wchar_t *leaf)
{
    DWORD length = GetModuleFileNameW(self, path, PATH_CAPACITY);
    if (!length || length >= PATH_CAPACITY) {
        return FALSE;
    }
    wchar_t *slash = wcsrchr(path, L'\\');
    size_t remaining = slash ? PATH_CAPACITY - (size_t)(slash + 1 - path) : 0;
    if (!remaining || wcslen(leaf) >= remaining) {
        return FALSE;
    }
    wcscpy(slash + 1, leaf);
    return TRUE;
}

static BOOL image_readable(const uint8_t *base, DWORD size, DWORD rva, size_t length)
{
    if (!length || rva >= size || length > size - rva) return FALSE;
    MEMORY_BASIC_INFORMATION m;
    const uint8_t *start = base + rva;
    const uint8_t *end = start + length;
    while (start < end) {
        if (!VirtualQuery(start, &m, sizeof(m)) || m.State != MEM_COMMIT ||
            m.AllocationBase != base || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return FALSE;
        start = (const uint8_t *)m.BaseAddress + m.RegionSize;
    }
    return TRUE;
}

static BOOL matches_title_layout(const uint8_t *base, const IMAGE_NT_HEADERS64 *nt)
{
    DWORD size = nt->OptionalHeader.SizeOfImage;
    if (nt->OptionalHeader.NumberOfRvaAndSizes <= IMAGE_DIRECTORY_ENTRY_IAT ||
        !image_readable(base, size, GAME_INPUT_RVA, sizeof(game_input_signature))) return FALSE;

    const IMAGE_SECTION_HEADER *sections = IMAGE_FIRST_SECTION(nt);
    BOOL data_matches = FALSE;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (!memcmp(sections[i].Name, ".data\0\0\0", 8) &&
            sections[i].VirtualAddress == GAME_DATA_RVA &&
            sections[i].Misc.VirtualSize >= GAME_DATA_SPAN) data_matches = TRUE;
    }
    if (!data_matches) return FALSE;

    /* The mapped image preserves the original name thunks
       immediately before the IAT. Check the actual symbol for each slot Mandy will use. */
    IMAGE_DATA_DIRECTORY iat = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IAT];
    if (!iat.Size || iat.Size > iat.VirtualAddress ||
        !image_readable(base, size, iat.VirtualAddress - iat.Size, iat.Size) ||
        !image_readable(base, size, iat.VirtualAddress, iat.Size)) return FALSE;
    for (size_t i = 0; i < ARRAYSIZE(game_imports); ++i) {
        DWORD slot = game_imports[i].slot;
        if (slot < iat.VirtualAddress || iat.Size < sizeof(uint64_t) ||
            slot - iat.VirtualAddress > iat.Size - sizeof(uint64_t)) return FALSE;
        uint64_t name = *(const uint64_t *)(base + slot - iat.Size);
        size_t len = strlen(game_imports[i].name) + 1;
        if (name > UINT32_MAX - 2 || !image_readable(base, size, (DWORD)name + 2, len) ||
            memcmp(base + name + 2, game_imports[i].name, len)) return FALSE;
    }
    IMAGE_DATA_DIRECTORY functions = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (!image_readable(base, size, functions.VirtualAddress, functions.Size)) return FALSE;
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (DWORD i = 0; i < functions.Size; ++i) {
        hash = (hash ^ base[functions.VirtualAddress + i]) * UINT64_C(0x100000001b3);
    }
    return hash == GAME_FUNCTION_LAYOUT;
}

static BOOL game_imports_bound(const uint8_t *game)
{
    /* Some title imports may still be pending when the image first becomes visible. */
    for (size_t index = 0; index < LINK_IMPORT_COUNT; ++index) {
        PVOID volatile *slot = (PVOID volatile *)(game + game_imports[index].slot);
        MEMORY_BASIC_INFORMATION memory;
        const void *function = *slot;
        if (!function || !VirtualQuery(function, &memory, sizeof(memory)) ||
            memory.State != MEM_COMMIT || (memory.Protect & PAGE_GUARD) ||
            !(memory.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ |
                                PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
            return FALSE;
        }
    }
    return TRUE;
}

#ifndef FACE_CORE
static void read_config(HMODULE self, char config[CONFIG_CAPACITY])
{
    memcpy(config, default_config, sizeof(default_config));
    wchar_t path[PATH_CAPACITY];
    if (!sibling_path(path, self, L"everyone-is-mandy.toml")) {
        return;
    }
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND) {
            log_error("Could not open config; using built-in keys", error);
        }
        return;
    }

    char text[CONFIG_CAPACITY];
    LARGE_INTEGER size;
    DWORD bytes = 0;
    BOOL read = GetFileSizeEx(file, &size) && size.QuadPart >= 0 &&
                (uint64_t)size.QuadPart < sizeof(text) &&
                ReadFile(file, text, (DWORD)size.QuadPart, &bytes, NULL) &&
                bytes == (DWORD)size.QuadPart;
    CloseHandle(file);
    if (!read) {
        log_line("Config could not be read or exceeded 4095 bytes; using built-in keys.");
        return;
    }

    DWORD start = bytes >= 3 && !memcmp(text, "\xef\xbb\xbf", 3) ? 3 : 0;
    memset(config, 0, CONFIG_CAPACITY);
    memcpy(config, text + start, bytes - start);
}

/* VIper exposes this for hosts. The payload dispatches queued actions on its game thread. */
typedef int (__cdecl *QueueAction)(const char *name, size_t length);

static char *trim_space(char *text)
{
    text += strspn(text, " \t\r");
    size_t length = strlen(text);
    while (length && strchr(" \t\r", text[length - 1])) {
        text[--length] = '\0';
    }
    return text;
}

static BOOL take_binding(char config[CONFIG_CAPACITY], const char *key, const char *binding)
{
    char copy[CONFIG_CAPACITY];
    strcpy(copy, config);
    BOOL in_keys = FALSE;
    char *value = NULL;
    for (char *line = copy; line; ) {
        char *next = strchr(line, '\n');
        if (next) *next++ = '\0';
        char *comment = strchr(line, '#');
        if (comment) *comment = '\0';
        char *entry = trim_space(line);
        if (*entry == '[') {
            in_keys = !strcmp(entry, "[keys]");
        } else if (in_keys) {
            char *equals = strchr(entry, '=');
            if (equals) {
                *equals = '\0';
                if (!strcmp(trim_space(entry), key)) {
                    value = trim_space(equals + 1);
                }
            }
        }
        line = next;
    }

    static const char unbound[] = "\"none\"";
    if (!value || _stricmp(value, binding)) return FALSE;
    size_t old_length = strlen(binding);
    size_t new_length = sizeof(unbound) - 1;
    if (old_length < new_length) return FALSE;
    char *original = config + (value - copy);
    char *tail = original + old_length;
    memcpy(original, unbound, new_length);
    memmove(original + new_length, tail, strlen(tail) + 1);
    return TRUE;
}

static void publish_navigation(volatile LONG *state, uint32_t keys)
{
    InterlockedExchange(state, (LONG)(UINT32_C(0x80000000) | keys));
}

static volatile LONG *configure_payload_input(HMODULE payload, DWORD timestamp)
{
    /* The localized payload reserves the last eight bytes of .data for this opt-in.
       The original English payload retains its SDK default. */
    uint8_t *base = (uint8_t *)payload;
    const IMAGE_DOS_HEADER *dos = (const void *)base;
    const IMAGE_NT_HEADERS64 *nt = (const void *)(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER *sections = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        const IMAGE_SECTION_HEADER *s = &sections[i];
        if (memcmp(s->Name, ".data\0\0\0", 8) || s->Misc.VirtualSize < 8 ||
            !(s->Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        uint8_t *tag = base + s->VirtualAddress + s->Misc.VirtualSize - 8;
        if (memcmp(tag, "MDLY", 4)) return NULL;
        memcpy(tag + 4, &timestamp, sizeof(timestamp));
        /* An optional aligned MNAV word immediately precedes the timestamp footer. */
        if (s->Misc.VirtualSize >= 16 && !memcmp(tag - 8, "MNAV", 4) &&
            ((uintptr_t)(tag - 4) % sizeof(LONG)) == 0) {
            volatile LONG *navigation = (volatile LONG *)(tag - 4);
            publish_navigation(navigation, 0);
            return navigation;
        }
        return NULL;
    }
    return NULL;
}

#endif

#include <stdbool.h>
#if defined(PRICILLA) && (defined(PRICILLA_VALENTINA_BODY) || defined(FACE_CORE))
#include "config_watch.h"
#endif
#include "story_outfit.h"
#include "appearance.h"
#include "larp_appearance.h"

#ifndef FACE_CORE
static QueueAction queue_action;
static BOOL owns_menu_key;
static BOOL owns_restore_key;
static volatile LONG *navigation_state;

static BOOL attach_payload(HMODULE self, uint8_t *game, DWORD timestamp)
{
    void *input = game + GAME_INPUT_RVA;
    if (memcmp(input, game_input_signature, sizeof(game_input_signature))) {
        log_line("The title's input function does not match Mandy's layout or is already hooked.");
        return FALSE;
    }

    wchar_t path[PATH_CAPACITY];
    if (!sibling_path(path, self, L"everyone-is-mandy\\viper_everyone_is_mandy.dll")) {
        log_line("Could not resolve the path of the original Mandy payload.");
        return FALSE;
    }
    HMODULE payload = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR |
                                                LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!payload) {
        log_error("Could not load the original Mandy payload", GetLastError());
        return FALSE;
    }

    ViperLink *link = (ViperLink *)(uintptr_t)GetProcAddress(payload, "VIPER_LINK");
    void *hook = (void *)(uintptr_t)GetProcAddress(payload, "viper_input_hook");
    if (!link || !hook || link->magic != LINK_MAGIC || link->abi != LINK_ABI || link->linked) {
        log_line("The Mandy payload is missing its ABI 2 entry or its link is already in use.");
        FreeLibrary(payload);
        return FALSE;
    }

    void *resume = NULL;
    MH_STATUS status = MH_Initialize();
    if (status == MH_OK) {
        status = create_appearance_hooks(game, payload);
        if (status == MH_OK) {
            status = MH_CreateHook(input, hook, &resume);
            if (status != MH_OK) log_hook_error("input.failed","viper_input_hook",GAME_INPUT_RVA,status);
        }
    }
    if (status != MH_OK) {
        log_error(MH_StatusToString(status), (unsigned long)status);
        MH_Uninitialize();
        FreeLibrary(payload);
        return FALSE;
    }

    link->game_base = (uintptr_t)game;
    link->hook_resume = (uintptr_t)resume;
    link->payload_rva = 0;
    link->payload_size = 0;
    volatile LONG *navigation = configure_payload_input(payload, timestamp);
    link->game_timestamp = timestamp;
    link->mod_index_and_count = UINT32_C(1) << 16;
    for (size_t index = 0; index < LINK_IMPORT_COUNT; ++index) {
        link->imports[index] = (uintptr_t)(game + game_imports[index].slot);
    }
    read_config(self, link->config);
    QueueAction queue = (QueueAction)(uintptr_t)GetProcAddress(payload, "viper_queue_action");
    BOOL menu = queue && take_binding(link->config, "menu", "\"" HOST_MENU_KEY "\"");
    BOOL restore = queue && take_binding(link->config, "restore_all", "\"" HOST_RESTORE_KEY "\"");
    InterlockedExchange(&link->linked, 1);

    /* An in-flight draw can retain a trampoline even if enabling later entries fails. */
    status = MH_EnableHook(MH_ALL_HOOKS);
    if (status != MH_OK) {
        log_line("[Mandy/loader.enable.failed] 注册完成，启用时失败。");
        log_error(MH_StatusToString(status), (unsigned long)status);
        MH_STATUS rollback = MH_DisableHook(MH_ALL_HOOKS);
        if (rollback != MH_OK) log_error("Could not disable every Mandy hook", rollback);
        /* Keep the payload, runtime and trampolines alive for any outstanding calls. */
        return FALSE;
    }

    /* The payload and trampoline must live as long as the mapped title. */
#if defined(PRICILLA) && defined(NICOLE_STANDALONE)
    log_line("[Pricilla/loader.ready] 原生外观运行时已连接；Ctrl+F2 菜单，Ctrl+Shift+F2 恢复。");
#else
    log_line("[Mandy/loader.ready] Mandy 全身体型副主角修复版，玩家、NPC 和剧情 Lucia 共用体型预设 be32b83a。");
#endif
    log_line("[Mandy/LARP] Render snapshots follow native retirement (save reload fix 1).");
    navigation_state = navigation;
    queue_action = queue;
    owns_menu_key = menu;
    owns_restore_key = restore;
    return TRUE;
}
#endif
