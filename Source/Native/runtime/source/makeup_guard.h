/* SPDX-License-Identifier: GPL-3.0-or-later
 * Direct C adapter of NuanNuanMakeupGuard. The runtime and title are pinned
 * until exit. One mapping per process, no plugin reloads or polling thread. */
enum {
    GuardDegrade=0x027c8c00, GuardCaller=0x03e9299b,
    GuardMagic=0x32474d56, GuardEnabled=1, GuardReady=2, GuardFlags=3
};
static const uint32_t guard_lucia=0xd058819fu;
typedef struct {
    LONG magic,version,pid,created_lo,created_hi;
    volatile LONG control,blocked;
    LONG reserved[9];
} GuardChannel;
_Static_assert(sizeof(GuardChannel)==64 && offsetof(GuardChannel,control)==20 &&
               offsetof(GuardChannel,blocked)==24,"NuanNuanMakeupGuardV2");
static GuardChannel *guard_channel;
static HANDLE guard_section;
static uint32_t guard_generation;
static bool guard_requested=true;
static void (*native_degrade)(uint32_t,uint32_t);
static bool guard_unavailable;

static GuardChannel *guard_open(void)
{
    FILETIME created,exited,kernel,user;
    if (!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)) return NULL;
    wchar_t name[96];
    DWORD pid=GetCurrentProcessId();
    int n=swprintf(name,ARRAYSIZE(name),L"Local\\NuanNuanMakeupGuardV2_%lu_%08lX%08lX",
                   pid,created.dwHighDateTime,created.dwLowDateTime);
    if (n<=0 || (size_t)n>=ARRAYSIZE(name)) return NULL;
    HANDLE map=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(GuardChannel),name);
    if (!map) return NULL;
    /* A pinned runtime never re-opens an old or externally supplied channel. */
    GuardChannel *p=GetLastError()==ERROR_ALREADY_EXISTS ? NULL :
        MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(GuardChannel));
    /* A mapped view alone does not retain the kernel object's name. Keep
       the section handle for the same lifetime as the pinned runtime. */
    if (p) {
        guard_section=map;
        p->magic=GuardMagic;
        p->version=2;
        p->pid=(LONG)pid;
        p->created_lo=(LONG)created.dwLowDateTime;
        p->created_hi=(LONG)created.dwHighDateTime;
    } else CloseHandle(map);
    return p;
}

#include "studio_session.h"
/* Runs inside story_lock. One atomic word revokes stale UI clicks, preserving
   the user's preference and the blocked count during a temporary pause. */
static void guard_set_available(bool available)
{
    if (studio_session.view) InterlockedExchange(&studio_session.view->ready,available?1:0);
    if (!available) {
        if (guard_channel) {
            LONG previous=InterlockedAnd(&guard_channel->control,~GuardFlags);
            guard_requested=(previous&GuardEnabled)!=0;
        }
        InterlockedExchange(&native_makeup_wearer,0);
        InterlockedExchange(&needs_draw,1);
        InterlockedExchange(&appearance_active,0);
        InterlockedExchange(&body_enabled,0);
        log_line("[StudioCore/story] suspended");
        return;
    }
    if (!native_degrade) {
        log_line("[StudioCore/story] ready, makeup guard not installed");
        return;
    }
    if (!guard_channel) guard_channel=guard_open();
    if (!guard_channel || guard_generation==UINT32_MAX-3u) {
        log_line("[StudioCore/story] ready, guard channel unavailable");
        return;
    }
    guard_generation+=4;
    InterlockedExchange(&guard_channel->control,(LONG)(guard_generation|GuardReady|guard_requested));
    log_line("[StudioCore/story] ready, direct guard V2 connected");
}

__attribute__((noinline)) static void guard_degrade(uint32_t character,uint32_t level)
{
    uintptr_t caller=(uintptr_t)__builtin_return_address(0);
    bool skip=false;
    if (caller==(uintptr_t)appearance_game+GuardCaller && character==guard_lucia && level && level<=INT32_MAX) {
        AcquireSRWLockExclusive(&story_lock);
        if (story_check_locked(false,0) && guard_channel &&
            (uint32_t)InterlockedCompareExchange(&guard_channel->control,0,0)==(guard_generation|GuardFlags)) {
            InterlockedIncrement(&guard_channel->blocked);
            skip=true;
        }
        ReleaseSRWLockExclusive(&story_lock);
    }
    if (!skip) native_degrade(character,level);
}

/* Global references and mode layout match the same title build as the seven
   original degradation checks. Verify every site before creating a hook. */
typedef struct { DWORD rva; uint8_t length,bytes[48]; } GuardSite;
static const GuardSite guard_sites[]={
    {0x01db285a,18,{0x48,0x8b,0x35,0x0f,0x13,0xd3,0x08,0x48,0x89,0xf1,0xe8,0x07,0xa0,0xd4,0,0x8b,0x4e,0x40}},
    {0x01b6b6be,10,{0x48,0x89,0xce,0xc7,0x41,0x48,0x23,0x2b,0xb2,0x31}},
    {0x05172940,30,{0xc5,0xf8,0x57,0xc0,0x48,0x89,0xca,0xc5,0xf8,0x11,0x01,0x48,0x8b,0x0d,0xe6,0x44,
                    0x9e,0x05,0x48,0x85,0xc9,0x74,0x0b,0x41,0xb8,0x02,0,0,0,0xe9}},
    {0x03e92970,15,{0x56,0x57,0x48,0x83,0xec,0x28,0x83,0x79,0x10,0,0x48,0x89,0xce,0x78,0x2a}},
    {0x03e9298e,13,{0x48,0x8b,0x06,0x8b,0x08,0x8b,0x50,0x08,0xe8,0xb5,0x23,0,0}},
    {0x03e929a9,18,{0x48,0x8b,0x06,0x48,0xb9,0x37,0xb3,0xe1,0xff,0xec,0xae,0x1e,0xb2,0x48,0x89,0x08,0xeb,0xc4}},
    {0x03e94d50,5,{0xe9,0xab,0x3e,0x93,0xfe}},
    {GuardDegrade,17,{0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xec,0x40,0x85,0xc9,0x0f,0x84,0,0x01}},
    {0x027c8cba,15,{0xe8,0xd1,0xfd,0xff,0xff,0x84,0xc0,0x74,0x50,0x8b,0x4c,0x24,0x2c,0xe8,0xd4}},
    {0x027c8cda,46,{0xe8,0x61,0xfe,0xff,0xff,0x41,0x8b,0x1e,0x85,0xdb,0x74,0x2d,0x8b,0x44,0x24,0x28,
                    0x48,0x8d,0x4c,0x24,0x38,0x89,0xfa,0x89,0x01,0x89,0x59,0x04,0xe8,0x75,0xec,0xfa,
                    0xff,0x89,0xf1,0x41,0x89,0x5f,0x34,0xe8,0x5a,0xa2,0xff,0xff,0x89,0xc0}}
};

enum GuardLayout { StoryUnsupported,StoryOnly,StoryWithGuard };
static enum GuardLayout guard_layout(uint8_t *game,DWORD size,bool executable)
{
    if (size!=184995840u || !image_readable(game,size,StoryModeGlobal,8) ||
        !image_readable(game,size,StoryPlayerGlobal,8)) return StoryUnsupported;
    for (unsigned i=0;i<ARRAYSIZE(guard_sites);++i) {
        const GuardSite *s=guard_sites+i;
        enum GuardLayout failure=i<3 ? StoryUnsupported : StoryOnly;
        if (!matches_entry(game,size,s->rva,s->bytes,s->length,"story and makeup guard")) return failure;
        if (executable) {
            MEMORY_BASIC_INFORMATION page;
            if (!VirtualQuery(game+s->rva,&page,sizeof(page)) ||
                !(page.Protect&(PAGE_EXECUTE|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY)) ||
                game+s->rva+s->length>(uint8_t *)page.BaseAddress+page.RegionSize) return failure;
        }
    }
    return StoryWithGuard;
}
