/* SPDX-License-Identifier: GPL-3.0-or-later
 * Synthetic image and forwarding fixture adapted from the V2 guard tests.
 * No title file, external plugin, game function or game process is needed. */
#undef NDEBUG
#include <assert.h>
#include "../runtime.c"

enum { Span=184995840 };
typedef void (*Degrade)(uint32_t,uint32_t);
static unsigned forwarded,last_level,last_character;
static void record(uint32_t character,uint32_t level)
{
    ++forwarded;
    last_level=level;
    last_character=character;
}

static void commit(uint8_t *base,DWORD offset,size_t size)
{
    assert(VirtualAlloc(base+offset,size,MEM_COMMIT,PAGE_READWRITE));
}

static void protect(uint8_t *p,DWORD flags)
{
    DWORD old;
    assert(VirtualProtect(p,1,flags,&old));
}

static uint8_t *test_layout(void)
{
    uint8_t *base=VirtualAlloc(NULL,Span,MEM_RESERVE,PAGE_NOACCESS);
    assert(base);
    commit(base,StoryModeGlobal,8);
    commit(base,StoryPlayerGlobal,8);
    for (unsigned i=0;i<ARRAYSIZE(guard_sites);++i) {
        const GuardSite *s=guard_sites+i;
        commit(base,s->rva,s->length);
        memcpy(base+s->rva,s->bytes,s->length);
    }
    assert(guard_layout(base,Span,false)==StoryWithGuard);
    assert(guard_layout(base,Span,true)==StoryUnsupported);
    assert(guard_layout(base,Span-1,false)==StoryUnsupported);
    for (unsigned i=0;i<ARRAYSIZE(guard_sites);++i) {
        uint8_t *p=base+guard_sites[i].rva;
        *p^=1;
        assert(guard_layout(base,Span,false)==(i<3 ? StoryUnsupported : StoryOnly));
        *p^=1;
    }
    for (unsigned i=0;i<ARRAYSIZE(guard_sites);++i)
        protect(base+guard_sites[i].rva,PAGE_EXECUTE_READ);
    assert(guard_layout(base,Span,true)==StoryWithGuard);
    protect(base+GuardDegrade,PAGE_READWRITE);
    assert(guard_layout(base,Span,true)==StoryOnly);
    puts("Story layout: 3 mandatory anchors, 7 optional guard signatures, page rights and title span.");
    return base;
}

static Degrade synthetic_handler(uint8_t *base)
{
    /* The original guard fixture forwards both prologue paths to record(). */
    uint8_t stub[]={0x48,0xB8,0,0,0,0,0,0,0,0,0xFF,0xD0,0x48,0x83,0xC4,0x40,0x5B,0x5F,0x5E,0x41,0x5E,0x41,0x5F,0xC3};
    Degrade callback=record;
    memcpy(stub+2,&callback,sizeof(callback));
    uint8_t *target=base+GuardDegrade;
    memcpy(target+0x13,stub,sizeof(stub));
    memcpy(target+0x113,stub,sizeof(stub));
    protect(target,PAGE_EXECUTE_READ);
    assert(guard_layout(base,Span,true)==StoryWithGuard);
    assert(MH_Initialize()==MH_OK);
    assert(MH_CreateHook(target,guard_degrade,(void **)&native_degrade)==MH_OK);
    assert(MH_EnableHook(MH_ALL_HOOKS)==MH_OK);
    /* Put a fixture-only call at the verified return address. */
    uint8_t code[]={0x48,0x83,0xEC,0x28,0x48,0xB8,0,0,0,0,0,0,0,0,0xFF,0xD0,0x48,0x83,0xC4,0x28,0xC3};
    uint8_t *caller=base+GuardCaller-16;
    memcpy(code+6,&target,sizeof(target));
    protect(caller,PAGE_READWRITE);
    memcpy(caller,code,sizeof(code));
    protect(caller,PAGE_EXECUTE_READ);
    assert(FlushInstructionCache(GetCurrentProcess(),NULL,0));
    return (Degrade)(void *)caller;
}

static void arm(void)
{
    for (unsigned i=0;i<StorySamples;++i) {
        ULONGLONG now=1000+i*StorySpacingMs;
        assert(story_check(true,now)==(i+1==StorySamples));
        if (i+1<StorySamples) {
            assert(!story_ready());
            assert(!story_check(true,now+StorySpacingMs-1));
        }
    }
    assert(story_ready());
}

static void test_channel(uint8_t *base)
{
    _Alignas(8) uint8_t ped[0xa0]={0},model[0x68]={0};
    _Alignas(8) uint32_t mode[19]={0},replacement[19]={0};
    FIELD(uint8_t *,ped,0x20)=model;
    appearance_game=base;
    story.image=base;
    assert(!story_ready() && !story.stopped);
    FIELD(uint32_t *,base,StoryModeGlobal)=mode;
    mode[16]=mode[18]=Story000;
    assert(!story_check(true,1));
    FIELD(uint8_t *,base,StoryPlayerGlobal)=ped;
    mode[16]=mode[18]=0xff2e93e0;
    assert(!story_check(true,2));
    mode[16]=mode[18]=Story000;
    arm();
    assert(!guard_channel); /* Basic appearance is independent of the guard. */
    mode[18]=0;
    assert(!story_ready() && !story.stopped);
    mode[18]=Story000;
    Degrade invoke=synthetic_handler(base);
    invoke(guard_lucia,1);
    assert(forwarded==1 && !guard_channel);
    FILETIME created,exit,kernel,user;
    wchar_t name[96];
    assert(GetProcessTimes(GetCurrentProcess(),&created,&exit,&kernel,&user));
    assert(swprintf(name,ARRAYSIZE(name),L"Local\\NuanNuanMakeupGuardV2_%lu_%08lX%08lX",
        GetCurrentProcessId(),created.dwHighDateTime,created.dwLowDateTime)>0);
    HANDLE foreign=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,64,name);
    assert(foreign && GetLastError()!=ERROR_ALREADY_EXISTS);
    arm();
    assert(!guard_channel && story_ready());
    invoke(guard_lucia,2);
    assert(forwarded==2 && CloseHandle(foreign));
    mode[16]=0;
    assert(!story_ready());
    mode[16]=Story000;
    arm();
    HANDLE map=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    assert(map && guard_channel);
    GuardChannel *client=MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,64);
    assert(client && client->magic==GuardMagic && client->version==2 && (DWORD)client->pid==GetCurrentProcessId());
    assert((DWORD)client->created_hi==created.dwHighDateTime && (DWORD)client->created_lo==created.dwLowDateTime);
    assert(client->control==7 && !client->blocked);
    invoke(guard_lucia,2);
    assert(client->blocked==1 && forwarded==2);
    invoke(guard_lucia,0);
    invoke(guard_lucia,UINT32_MAX);
    invoke(0x1234,2);
    assert(last_character==0x1234 && forwarded==5);
    ((Degrade)(void *)(base+GuardDegrade))(guard_lucia,3);
    assert(last_level==3 && forwarded==6);
    assert(InterlockedCompareExchange(&client->control,6,7)==7);
    invoke(guard_lucia,3);
    assert(forwarded==7 && story_ready());
    FIELD(uint8_t *,base,StoryPlayerGlobal)=NULL;
    invoke(guard_lucia,4);
    assert(forwarded==8 && client->control==4 && !story.stopped);
    FIELD(uint8_t *,base,StoryPlayerGlobal)=ped;
    arm();
    assert(client->control==10 && InterlockedCompareExchange(&client->control,7,6)==10);
    assert(InterlockedCompareExchange(&client->control,11,10)==10);
    invoke(guard_lucia,4);
    assert(forwarded==8 && client->blocked==2);
    /* Unconfirmed sessions must not redraw or reclaim live render resources. */
    native_makeup_ready=1;
    assert(NuanNuanNativeMakeupV1(0,0));
    appearance_active=body_enabled=1;
    publish_display(&retained[0],model);
    memcpy(replacement,mode,sizeof(mode));
    FIELD(uint32_t *,base,StoryModeGlobal)=replacement;
    assert(!NuanNuanNativeMakeupV1(0,0) && !appearance_active && !body_enabled && needs_draw);
    assert(slot_render(0)==model && client->control==8);
    arm();
    assert(client->control==15 && NuanNuanNativeMakeupV1(0,0));
    publish_display(&retained[0],RETIRED_RENDER);
    retained[0].readers=1;
    collect_displays();
    assert(slot_render(0)==RETIRED_RENDER);
    retained[0].readers=0;
    collect_displays();
    assert(!slot_render(0));
    replacement[18]=0x609ae393u;
    invoke(guard_lucia,5);
    assert(story.stopped && forwarded==9 && last_level==5 && client->control==12);
    replacement[18]=Story000;
    for (int i=0;i<100;++i) assert(!story_check(true,10000+i*20));
    invoke(guard_lucia,6);
    assert(forwarded==10 && last_level==6 && client->blocked==2);
    assert(MH_DisableHook(MH_ALL_HOOKS)==MH_OK && MH_Uninitialize()==MH_OK);
    assert(UnmapViewOfFile(client) && CloseHandle(map));
    assert(UnmapViewOfFile(guard_channel) && CloseHandle(guard_section));
    guard_channel=NULL;
    puts("Story gate: unknown, disabled, identity change, render retention, 30 spaced samples and irreversible stop.");
    puts("Guard V2: real synthetic detour, caller/Lucia/level checks, external toggle, stale generation and foreign map.");
}

int main(void)
{
    uint8_t *image=test_layout();
    test_channel(image);
    /* Independent read fault fixture. Production has no reset function. */
    memset(&story,0,sizeof(story));
    story.image=image;
    FIELD(void *,image,StoryModeGlobal)=image+0x1000;
    assert(!story_check(true,1) && story.stopped);
    assert(VirtualFree(image,0,MEM_RELEASE));
    puts("Unreadable mode object safely refused.");
    return 0;
}
