// SPDX-License-Identifier: GPL-3.0-or-later
// Outer script return and worker handoff adapted from modpapi/scripthook-vi
// v0.7.0 gta6_profile.cpp, gta6_mode.h, vi_script.h, vi_ecs.h and
// core/native_context.h. Copyright (C) 2026 the ScriptHook VI contributors.
// Modified 2026-12-15. No plugin API, fibers, engine TLS changes or write dispatcher.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "MinHook.h"
#include "story.hpp"
#include <atomic>
#include <cstring>
#include <cwchar>

extern "C" uint64_t nnStoryPermit();
extern "C" void nnDropPreview();
extern "C" void nnStoryLog(const char*);

namespace nn {
namespace {
constexpr uintptr_t Script = 0x3de1f10, Resolve = 0x4372d0, Reference = 0x2a6520;
constexpr uintptr_t Player = 0xab56e38, PedPool = 0xabb6918;
struct ReadSite { uint64_t id; uint32_t rva, argc, tag, idOffset; };
constexpr ReadSite reads[] = {
#include "read-list.inc"
};
static_assert(sizeof(reads)/sizeof(*reads) == 18);

using ScriptCall = int64_t (*)(uintptr_t,void*,uint32_t,const void*,void*,uint32_t);
using ResolveFn = uintptr_t (*)(const Entity*);
using ReferenceFn = void (*)(uintptr_t,Entity*,uint32_t);
struct Context { uint64_t* args; uint64_t* result; uint32_t count, returns; };
static_assert(sizeof(Context)==24 && offsetof(Context,count)==16);
using Handler = void (*)(Context*);
struct Identity {
    uint64_t epoch, model;
    uintptr_t player, program;
    uint32_t handle;
    bool operator==(const Identity&) const = default;
};
uintptr_t base;
wchar_t directory[1024];
ScriptCall original;
ResolveFn resolve;
ReferenceFn reference;
std::atomic_flag busy = ATOMIC_FLAG_INIT;
thread_local unsigned depth;
thread_local bool current;
Identity session{};
uintptr_t thread;
bool broken;
DWORD owner;
uint64_t last;
alignas(16) uint64_t result[4];

template<class T> bool read(uintptr_t address, T& value) {
    SIZE_T bytes{};
    return address >= 65536 && address <= UINTPTR_MAX-(sizeof(T)-1) && ReadProcessMemory(GetCurrentProcess(),
        reinterpret_cast<const void*>(address), &value, sizeof(value), &bytes) && bytes == sizeof(value);
}

// First touch in each outer dispatch uses the OS probe (also for PAGE_GUARD).
// On a previously probed x64 page copy the bytes again, never reuse their value.
// Keep the actual load inside a separate call covered by the SEH frame at -O2.
template<class T> __declspec(noinline) void load(uintptr_t address,T& value) {
    std::memcpy(&value,reinterpret_cast<const void*>(address),sizeof(T));
}
template<class T> bool guardedLoad(uintptr_t address,T& value) {
    __try { load(address,value); return true; }
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ||
             GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR ||
             GetExceptionCode()==STATUS_GUARD_PAGE_VIOLATION
             ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) { return false; }
}
struct ReadPages {
    uintptr_t page[10];
    unsigned used{};
    template<class T> bool get(uintptr_t address,T& value) {
        constexpr uintptr_t mask=4095;
        if ((address & mask)>4096-sizeof(T)) return read(address,value);
        const uintptr_t start=address & ~mask;
        for (unsigned i=0;i<used;++i) {
            if (page[i]!=start) continue;
            if (guardedLoad(address,value)) return true;
            // The mapping changed during this dispatch. Never resume on the
            // same permit, even if a one-shot guard has just been consumed.
            current=false;
            used=0;
            return false;
        }
        if (!read(address,value)) return false;
        if (used<sizeof(page)/sizeof(*page)) page[used++]=start;
        return true;
    }
};
// The outer callback owns busy. Other threads and recursive calls cannot
// enter the reader. Drop all page hints even on early return or C++ unwinding.
ReadPages pages;
struct ReadScope {
    ~ReadScope() { pages.used=0; }
};

bool code(uintptr_t address, size_t count, uint32_t expected) {
    MEMORY_BASIC_INFORMATION page{};
    if (!VirtualQuery(reinterpret_cast<void*>(address),&page,sizeof page) ||
        page.State != MEM_COMMIT || (page.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
        !(page.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) ||
        address + count > reinterpret_cast<uintptr_t>(page.BaseAddress) + page.RegionSize) return false;
    uint32_t tag = 2166136261u;
    for (size_t i=0; i<count; ++i) tag = (tag ^ reinterpret_cast<const uint8_t*>(address)[i])*16777619u;
    return tag == expected;
}

bool layout(uintptr_t game) {
    // The host can virtualize the 9-byte TLS read between these two checks.
    // No instruction in that slot is copied or interpreted by this adapter.
    if (!code(game+Script,21,0xf0ee12c4) || !code(game+Script+30,9,0xebda90e5) ||
        !code(game+Resolve,32,0x7ea91b43) || !code(game+Reference,32,0xb543bd21)) return false;
    for (const auto& s : reads) {
        uint64_t id{};
        if (!code(game+s.rva,24,s.tag) || !read(game+s.rva+s.idOffset,id) || id!=s.id) return false;
    }
    return true;
}

bool findRoot() {
    HMODULE self{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&findRoot),&self)) return false;
    const DWORD n=GetModuleFileNameW(self,directory,1024);
    if (!n || n>=1024) return false;
    auto leaf=std::wcsrchr(directory,L'\\');
    if (!leaf || _wcsicmp(leaf+1,L"NuanNuanRuntime.dll")) return false;
    *leaf=0;
    auto mods=std::wcsrchr(directory,L'\\');
    if (!mods || _wcsicmp(mods+1,L"mods")) return false;
    *mods=0;
    return directory[0]!=0;
}

bool storyProgram(uintptr_t t,uintptr_t& program,bool* unrelated=nullptr) {
    struct Vm { uint8_t state, pad[15]; uintptr_t root; } vm{};
    struct Program { uint32_t name, pad; uint16_t version; } info{};
    static_assert(offsetof(Vm,root)==0x10 && offsetof(Program,version)==8);
    if (!t || !pages.get(t+0x10,vm) || vm.state!=2 || !vm.root ||
        !pages.get(vm.root+0x10,info)) return false;
    if (info.name!=0x5B5EEFFE) {
        // The VM address is reused for other running programs between Story000
        // returns. Only outer dispatch may ignore those. Never grant a permit.
        if (unrelated && info.name && vm.root!=session.program) *unrelated=true;
        return false;
    }
    if (info.version!=111) return false;
    program=vm.root;
    return true;
}
bool identify(Identity& id) {
    // One bounded read per object, never cache a permit or an actor between calls.
    struct Actor { uintptr_t model; uint8_t pad[8], kind, rest[107]; uint32_t handle; } actor{};
    static_assert(offsetof(Actor,kind)==0x10 && offsetof(Actor,handle)==0x7c);
    id.epoch=nnStoryPermit();
    if (!id.epoch || !storyProgram(thread,id.program) ||
        !pages.get(base+Player,id.player) || !id.player || (id.player&15) ||
        !pages.get(id.player+0x20,actor) || actor.kind!=3 || !actor.model ||
        !pages.get(actor.model+0x60,id.model) || !id.model || id.model==UINT64_MAX) return false;
    id.handle=actor.handle;
    return (id.handle & 0x3e0000)==0x60000 && (id.handle&0x1ffff)!=0x1ffff;
}
void reset() {
    current=false;
    if (!session.epoch) return;
    session={};
    nnDropPreview();
    makeupReset();
    readerReset();
}
void fault() {
    broken=true;
    log("[NuanNuan/live] call fault, live features stopped until exit");
}
int filter(DWORD reason) {
    return reason==EXCEPTION_ACCESS_VIOLATION || reason==EXCEPTION_IN_PAGE_ERROR ||
           reason==EXCEPTION_ILLEGAL_INSTRUCTION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}
bool invoke(Handler handler, Context* context) {
    __try { handler(context); return true; }
    __except(filter(GetExceptionCode())) { fault(); return false; }
}
uintptr_t resolveRef(Entity ref) {
    __try { return resolve(&ref); }
    __except(filter(GetExceptionCode())) { fault(); return 0; }
}
bool existing(uintptr_t item,Entity* ref) {
    // Mode zero only asks for an existing reference. Never allocate in the title pool.
    __try { reference(item,ref,0); return true; }
    __except(filter(GetExceptionCode())) { fault(); return false; }
}

void dispatch(uintptr_t t, DWORD tid, uint64_t now) {
    if (broken || (owner && (now<last || now-last<(tid==owner ? 15u : 250u)))) return;
    ReadScope scope;
    // A long interruption can leave the same player, thread and VM pointers
    // in place. Never carry file requests or a preview over that gap.
    if (session.epoch && now-last>5000) reset();
    uintptr_t program{};
    bool unrelated=false;
    if (!storyProgram(t,program,&unrelated)) {
        if (session.epoch && t==thread && !unrelated) reset();
        return; // unrelated scripts cannot consume the time slice
    }
    thread=t;
    owner=tid;
    last=now;
    Identity observed{};
    if (!identify(observed)) { reset(); return; }
    const bool starting=observed!=session;
    if (starting) {
        reset();
        session=observed;
    }
    current=true;
    // A transient loading/switch signal invalidates queued previews even when
    // the player's pointer and epoch have not changed. No idle/background bypass.
    if (!valid() || !readerTick(now) || !valid()) { reset(); return; }
    if (starting) log("[NuanNuan/live] verified outer Story000 return and local actor");
    makeupTick(GetTickCount64());
    if (!valid()) reset();
    current=false;
}
int64_t afterScript(uintptr_t t,void* fn,uint32_t count,const void* args,void* out,uint32_t returns) {
    ++depth;
    const auto answer=original(t,fn,count,args,out,returns);
    if (depth==1 && !busy.test_and_set(std::memory_order_acquire)) {
        try { dispatch(t,GetCurrentThreadId(),GetTickCount64()); }
        catch (...) {
            current=false;
            broken=true;
            try { reset(); } catch (...) { nnDropPreview(); }
            log("[NuanNuan/live] exception, live features stopped until exit");
        }
        busy.clear(std::memory_order_release);
    }
    --depth;
    return answer;
}
} // namespace

bool valid() {
    if (!current || depth!=1 || broken) return false;
    Identity observed{};
    if (identify(observed) && observed==session) return true;
    // Once revoked, even a transient change invalidates the remainder of this tick.
    current=false;
    return false;
}
const uint64_t* call(uint64_t id,std::initializer_list<uint64_t> args) {
    if (!valid()) return nullptr;
    for (const auto& s: reads) {
        if (s.id!=id || s.argc!=args.size()) continue;
        alignas(16) uint64_t input[4]{};
        if (args.size()) std::memcpy(input,args.begin(),args.size()*8);
        std::memset(result,0,sizeof result);
        Context context{input,result,s.argc,3};
        return invoke(reinterpret_cast<Handler>(base+s.rva),&context) && valid() ? result : nullptr;
    }
    return nullptr;
}
uintptr_t entity(Entity ref) {
    if (!ref.lo || !valid()) return 0;
    const auto object=resolveRef(ref);
    return valid() ? object : 0;
}
bool localActor(Entity ref) {
    const auto object=entity(ref);
    if (object && object==session.player) return true;
    if (depth==1) current=false;
    return false;
}
uintptr_t image() { return base; }
void log(const char* line) { nnStoryLog(line); }
const wchar_t* root() { return directory; }

int peds(Entity* out,int capacity,PedCursor& cursor) {
    uintptr_t pool{},items{},info{};
    uint32_t stride{},count{},required{};
    if (!out || capacity<=0 || capacity>12 || !valid() ||
        !pages.get(base+PedPool,pool) || !pool || !pages.get(pool,items) || !items ||
        !pages.get(pool+8,stride) || stride<0xa0 || stride>0x100000 ||
        !pages.get(pool+12,count) || count>4096 || !pages.get(pool+0x28,info) || !info ||
        !pages.get(pool+0x30,required) || !required || cursor.next>count) return -1;
    // Bound sparse and dense pools independently, including unreferenced actors.
    int n=0;
    const auto end=cursor.next+128;
    const auto quota=cursor.occupied+capacity;
    while (cursor.next<count && cursor.next<end && cursor.occupied<quota && cursor.occupied<768) {
        const auto i=cursor.next++;
        uint32_t flags{};
        if (info>UINTPTR_MAX-4ull*i || !pages.get(info+4ull*i,flags)) return -1;
        if ((flags&required)!=required) continue;
        ++cursor.occupied;
        if (items>UINTPTR_MAX-uintptr_t(stride)*i) return -1;
        uintptr_t item=items+uintptr_t(stride)*i;
        Entity ref{};
        if (!valid() || !existing(item,&ref)) return -1;
        if (ref.lo && entity(ref)==item) out[n++]=ref;
        else cursor.limited=true;
    }
    if (cursor.next==count || cursor.occupied==768) {
        if (cursor.next<count) cursor.limited=true;
        cursor.next=0;
    }
    return valid() ? n : -1;
}

extern "C" bool nnAttachStory(uint8_t* game) {
    base=reinterpret_cast<uintptr_t>(game);
    if (!findRoot() || !layout(base)) return false;
    resolve=reinterpret_cast<ResolveFn>(base+Resolve);
    reference=reinterpret_cast<ReferenceFn>(base+Reference);
    return MH_CreateHook(game+Script,reinterpret_cast<void*>(&afterScript),
                         reinterpret_cast<void**>(&original))==MH_OK;
}
} // namespace nn
