// SPDX-License-Identifier: GPL-3.0-only
// Test the shipping dispatch and lifetime gates with inert memory and stubs.
// No title code or installed hook is used.
#include "story.cpp"
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <thread>

namespace {
using namespace nn;
alignas(16) uint8_t vm[0x28]{}, program[0x20]{}, actor[0xa0]{}, model[0x70]{};
alignas(16) uint8_t pool[0x38]{}, items[4][0xa0]{};
uint32_t flags[4] = {1,0,1,1};
uint64_t permit = 1;
unsigned captures{}, previews{}, dropped{}, retired{}, resets{}, references{};
bool nested{}, transient{}, swapDuringResolve{}, fail{}, wrongActor{};
bool revokePageDuringResolve{};
bool switching{}, queued{};
unsigned announcements{}, applied{};
template<class T> uintptr_t addr(T* p) { return reinterpret_cast<uintptr_t>(p); }
template<class T> void place(uintptr_t dest, T value) {
    std::memcpy(reinterpret_cast<void*>(dest), &value, sizeof value);
}
uintptr_t resolveFake(const Entity* ref) {
    if (swapDuringResolve) ++permit;
    if (revokePageDuringResolve) {
        DWORD old{};
        assert(VirtualProtect(reinterpret_cast<void*>(base+Player),8,PAGE_NOACCESS,&old));
    }
    if (ref->lo==7 && ref->hi==9) return addr(actor);
    return ref->lo==1 ? addr(items[0]) : 0;
}
void referenceFake(uintptr_t item, Entity* ref, uint32_t mode) {
    assert(valid() && mode==0 && item!=addr(items[1]));
    ++references;
    if (item==addr(items[0])) *ref={1,2};
    if (item==addr(items[2])) *ref={3,4}; // stale
    // Last item has no script reference. It must remain untouched.
}
int64_t fakeOriginal(uintptr_t t, void* fn, uint32_t count, const void* args, void* out, uint32_t returns) {
    assert(!valid() && !fn && !count && !args && !out && !returns);
    if (depth==1 && nested) {
        const unsigned before=captures;
        assert(afterScript(t,fn,count,args,out,returns)==123);
        assert(captures==before);
    }
    return 123;
}
void step(uint64_t when, DWORD tid=1, uintptr_t t=addr(vm)) {
    assert(depth==0 && !valid());
    ++depth;
    dispatch(t,tid,when);
    --depth;
    assert(!valid() && !pages.used);
}
void testReadPages() {
    auto* region=static_cast<uint8_t*>(VirtualAlloc(nullptr,8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
    assert(region);
    DWORD old{};
    MEMORY_BASIC_INFORMATION info{};
    uint64_t value{};
    {
        ReadScope scope;
        assert(!pages.get(0,value) && !pages.get(UINTPTR_MAX-3,value) && !pages.used);
        place(addr(region),uint64_t{11});
        assert(pages.get(addr(region),value) && value==11 && pages.used==1);
        place(addr(region),uint64_t{22});
        assert(pages.get(addr(region),value) && value==22);
        place(addr(region)+4092,uint64_t{33});
        assert(pages.get(addr(region)+4092,value) && value==33);
        assert(VirtualProtect(region+4096,4096,PAGE_NOACCESS,&old));
        assert(!pages.get(addr(region)+4092,value) && !pages.get(addr(region)+4096,value));
        assert(VirtualProtect(region+4096,4096,PAGE_READWRITE|PAGE_GUARD,&old));
        assert(!pages.get(addr(region)+4096,value));
        assert(VirtualQuery(region+4096,&info,sizeof info) && (info.Protect&PAGE_GUARD));
        assert(VirtualProtect(region,4096,PAGE_NOACCESS,&old));
        assert(!pages.get(addr(region),value) && !pages.used);
        assert(VirtualProtect(region,4096,PAGE_READWRITE,&old));
        assert(pages.get(addr(region),value) && value==22);
        // The OS consumes a guard installed *after* a successful probe. The
        // exception must stop this callback, never let its permit resume.
        current=true;
        assert(VirtualProtect(region,4096,PAGE_READWRITE|PAGE_GUARD,&old));
        assert(!pages.get(addr(region),value) && !pages.used && !current);
        assert(VirtualProtect(region,4096,PAGE_READWRITE,&old));
        assert(pages.get(addr(region),value) && value==22);
    }
    assert(!pages.used);
    assert(VirtualProtect(region,4096,PAGE_READWRITE|PAGE_GUARD,&old));
    assert(!pages.get(addr(region),value));
    assert(VirtualQuery(region,&info,sizeof info) && (info.Protect&PAGE_GUARD));
    assert(VirtualFree(region,0,MEM_RELEASE));
    assert(!pages.get(addr(region),value));
    std::puts("PASS fresh values, invalid, cross-page, unmapped, NOACCESS, guard and mid-dispatch protection changes.");
}
}
extern "C" uint64_t nnStoryPermit() { return permit; }
extern "C" void nnStoryLog(const char* line) {
    if (std::strstr(line,"verified outer")) ++announcements;
}
extern "C" void nnDropPreview() { assert(!valid()); ++dropped; }
extern "C" MH_STATUS WINAPI MH_CreateHook(LPVOID, LPVOID, LPVOID*) {
    assert(false);
    return MH_ERROR_UNSUPPORTED_FUNCTION;
}
namespace nn {
bool readerTick(uint64_t) {
    ++captures;
    assert(valid() && !call(0) && !call(reads[0].id,{0}) && !call(reads[8].id,{1,2,3,4,5}));
    if (fail) throw 1;
    if (switching) return false; // actor and epoch remain unchanged
    if (transient) {
        ++permit;
        assert(!valid());
        --permit;
        assert(!valid());
        return true; // dispatch must still notice the revoked capability
    }
    if (wrongActor) {
        assert(!localActor({1,2}) && !valid());
        return false;
    }
    if (swapDuringResolve || revokePageDuringResolve) {
        assert(!entity({7,9}) && !valid());
        return false;
    }
    if (nested) {
        std::thread other([]() {
            assert(!valid() && !entity({7,9}));
            assert(afterScript(addr(vm),nullptr,0,nullptr,nullptr,0)==123);
        });
        other.join();
    }
    assert(localActor({7,9}));
    Entity buffer[4]{};
    PedCursor cursor{};
    assert(peds(nullptr,1,cursor)==-1 && peds(buffer,13,cursor)==-1 && peds(buffer,0,cursor)==-1);
    references=0;
    assert(peds(buffer,4,cursor)==1 && references==3 && buffer[0].lo==1 && cursor.limited && !cursor.next);
    cursor={};
    assert(peds(buffer,1,cursor)==1 && cursor.next==1 && !cursor.limited);
    assert(peds(buffer,1,cursor)==0 && cursor.next==3 && cursor.limited);
    assert(peds(buffer,1,cursor)==0 && cursor.next==0 && cursor.occupied==3);
    cursor={0,767,false};
    assert(peds(buffer,4,cursor)==1 && cursor.occupied==768 && !cursor.next && cursor.limited);
    place(addr(pool)+12,4097u);
    assert(peds(buffer,4,cursor)==-1);
    place(addr(pool)+12,4u);
    return true;
}
void makeupTick(uint64_t) { assert(valid()); ++previews; if (queued) ++applied; }
void makeupReset() { assert(!valid() && dropped==retired+1); ++retired; queued=false; }
void readerReset() { assert(!valid() && retired==resets+1); ++resets; }
} // namespace nn

int main() {
    testReadPages();
    auto* imageBase=static_cast<uint8_t*>(VirtualAlloc(nullptr,0xb06d000,MEM_RESERVE,PAGE_NOACCESS));
    assert(imageBase);
    base=addr(imageBase);
    for (const auto offset : {Player,PedPool})
        assert(VirtualAlloc(imageBase+(offset & ~uintptr_t(4095)),4096,MEM_COMMIT,PAGE_READWRITE));
    assert(!layout(base) && !nnAttachStory(imageBase)); // no executable pages or runtime path
    place(addr(vm)+0x10,uint8_t{2});
    place(addr(vm)+0x20,addr(program));
    place(addr(program)+0x10,0x5B5EEFFEu);
    place(addr(program)+0x18,uint16_t{111});
    place(base+Player,addr(actor));
    place(addr(actor)+0x30,uint8_t{3});
    place(addr(actor)+0x20,addr(model));
    place(addr(actor)+0x9c,0x460001u);
    place(addr(model)+0x60,uint64_t{35});
    place(base+PedPool,addr(pool));
    place(addr(pool),addr(items));
    place(addr(pool)+8,0xa0u);
    place(addr(pool)+12,4u);
    place(addr(pool)+0x28,addr(flags));
    place(addr(pool)+0x30,1u);
    resolve=resolveFake;
    reference=referenceFake;
    original=fakeOriginal;
    assert(!valid() && !entity({7,9}) && !call(reads[0].id));
    step(20,1,0);
    permit=0;
    step(30);
    assert(!captures && !previews);
    permit=1;
    step(50);
    step(51);
    step(299,2);
    assert(captures==1 && previews==1);
    step(300,2);
    step(310,2);
    assert(owner==2 && captures==2 && !resets);
    step(325,2,addr(actor));
    assert(captures==2 && last==300);
    alignas(16) uint8_t other[0x20]{};
    place(addr(other)+0x10,0x11223344u);
    place(addr(vm)+0x20,addr(other));
    step(326,2);
    assert(captures==2 && previews==2 && last==300 && resets==0 && session.epoch);
    place(addr(vm)+0x20,addr(program));
    place(addr(vm)+0x10,uint8_t{1});
    step(330,2);
    assert(resets==1 && !session.epoch);
    place(addr(vm)+0x10,uint8_t{2});
    place(addr(program)+0x18,uint16_t{112});
    step(350,2);
    assert(captures==2);
    place(addr(program)+0x18,uint16_t{111});
    step(375,2);
    step(5400,2);
    assert(captures==4 && resets==2);
    std::puts("PASS story return, permit, thread handoff, timeout, read allowlist and non-allocating pool.");
    ++permit;
    step(5420,2);
    place(addr(actor)+0x9c,0x860001u);
    step(5440,2);
    place(addr(model)+0x60,uint64_t{36});
    step(5460,2);
    assert(captures==7 && resets==5 && previews==7);
    transient=true;
    step(5480,2);
    transient=false;
    wrongActor=true;
    step(5500,2);
    wrongActor=false;
    swapDuringResolve=true;
    step(5520,2);
    swapDuringResolve=false;
    assert(previews==7 && resets==8 && captures==10);
    std::puts("PASS epoch, actor, ECS generation and model changes, transient and in-call revocation.");
    nested=true;
    owner=0;
    assert(afterScript(addr(vm),nullptr,0,nullptr,nullptr,0)==123);
    assert(!valid() && !depth && captures==11 && previews==8);
    nested=false;
    const auto logs=announcements;
    switching=queued=true;
    step(last+20,owner);
    assert(!queued && !session.epoch && resets==9 && previews==8);
    step(last+20,owner);
    assert(!session.epoch && previews==8 && announcements==logs);
    switching=false;
    step(last+20,owner);
    assert(session.epoch && previews==9 && !applied && announcements==logs+1);
    std::puts("PASS reader-only switch revokes queued preview, skips dispatch and resumes without replay or log spam.");
    const auto beforeRevoke=resets;
    revokePageDuringResolve=true;
    step(last+20,owner);
    assert(!session.epoch && resets==beforeRevoke+1 && previews==9 && captures==15);
    DWORD old{};
    assert(VirtualProtect(reinterpret_cast<void*>(base+Player),8,PAGE_READWRITE,&old));
    revokePageDuringResolve=false;
    step(last+20,owner);
    assert(session.epoch && previews==10 && captures==16);
    std::puts("PASS player page becoming inaccessible during entity resolution revokes session before preview.");
    const auto beforeFailure=resets;
    fail=true;
    owner=0;
    last=GetTickCount64(); // leave the synthetic clock before entering the real callback
    assert(afterScript(addr(vm),nullptr,0,nullptr,nullptr,0)==123);
    assert(!valid() && broken && resets==beforeFailure+1 && !session.epoch);
    step(last+6000);
    assert(captures==17 && previews==10 && !depth && !pages.used);
    std::puts("PASS nested and concurrent callbacks, original return and exception shutdown.");
    VirtualFree(imageBase,0,MEM_RELEASE);
}
