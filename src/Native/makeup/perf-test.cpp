#include "bridge.hpp"
#include "channel.hpp"
#include "catalog_ids.hpp"
#include "worker.hpp"
#include "eligibility.hpp"

#undef NDEBUG
#include <cassert>
#include <cstdio>

namespace {
using namespace makeup;
using namespace live;
uint64_t nowMs = 10000, activeNative{}, returned[2]{};
bool focused = true, stopping = false, failSample = false;
struct Counts {
    unsigned waits{}, natives{}, snapshots{}, bridgePolls{}, writes{};
    void show(const char* stage) const {
        std::printf("%s waits=%u native_calls=%u snapshots=%u bridge_polls=%u writes=%u\n",
                    stage, waits, natives, snapshots, bridgePolls, writes);
        std::fflush(stdout);
    }
} counts;
Snapshot wardrobe{};
Kits pendingLook;
struct TestGame : Game {
    bool bind(const shvi_api&) { return true; }
    Reason sceneCheck() const { return Reason::Ready; }
    static Ped lucia(shvi_entity_ref ref, uintptr_t object, Reason& reason) {
        reason = Reason::Ready;
        return {ref, object, 0x60001};
    }
    bool snapshot(Ped, Snapshot& out, Reason* why = nullptr) {
        ++counts.snapshots;
        if (why) *why = failSample ? Reason::Wardrobe : Reason::Ready;
        if (failSample) return false;
        out = wardrobe;
        return true;
    }
    Kits candidate(uint32_t) const { return {{18, Blush}}; }
    uint32_t collection(Ped, const Snapshot& before, const Kits& desired) {
        if (desired == before.cosmetics) return 2;
        pendingLook = desired;
        return 1;
    }
    Request request(uint32_t id) const { return {id, 0}; }
    bool loaded(Request id) const { return id.lo != 0; }
    bool apply(Ped, Request id) {
        assert(focused && id.lo == 1);
        ++counts.writes;
        wardrobe.cosmetics = pendingLook;
        return true;
    }
    void report(const Command&, Result) {}
    void releaseCollection(uint32_t) {}
};
struct TestBridge {
    void poll() { ++counts.bridgePolls; }
    bool ready(Ped = {}) const { return true; }
    bool initialized() const { return true; }
    bool supported() const { return true; }
    uint64_t now() const { return nowMs; }
    int enter(Ped) { return 1; }
    bool leave(Ped) { return true; }
    bool confirmed(Ped) const { return true; }
};
HWND testWindow() { return reinterpret_cast<HWND>(1); }
BOOL testMinimized(HWND) { return !focused; }
DWORD testOwner(HWND, DWORD* pid) { *pid = GetCurrentProcessId(); return 1; }
}

// Compile the actual script loop against deterministic game and time sources.
// The channel, writer mutex, transaction worker and eligibility checks are real.
#define Game TestGame
#define Bridge TestBridge
#define GetForegroundWindow testWindow
#define IsIconic testMinimized
#define GetWindowThreadProcessId testOwner
#include "VodkaLiveMakeup.cpp"
#undef Game
#undef Bridge
#undef GetForegroundWindow
#undef IsIconic
#undef GetWindowThreadProcessId

namespace {
uint64_t* nativeCall() {
    ++counts.natives;
    returned[0] = activeNative == shvi_engine_hash("GET_GAME_TIMER") ? nowMs :
        activeNative == shvi_engine_hash("PLAYER_PED_ID") ||
        activeNative == shvi_engine_hash("IS_SCREEN_FADED_IN") ||
        activeNative == shvi_engine_hash("IS_PLAYER_PLAYING");
    return returned;
}
HANDLE map{}, writer{};
Wire* wire{};
void waitFrame(uint32_t ms) {
    static uint64_t start{};
    static int stage{};
    if (!map) {
        wchar_t name[80];
        std::swprintf(name, std::size(name), L"Local\\VodkaLiveMakeupV2_%lu", (unsigned long)GetCurrentProcessId());
        map = OpenFileMappingW(FILE_MAP_WRITE, FALSE, name);
        assert(map);
        wire = static_cast<Wire*>(MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, sizeof(Wire)));
        assert(wire);
        start = nowMs += ms;
        return;
    }
    ++counts.waits;
    nowMs += ms ? ms : 16;
    uint64_t elapsed = nowMs - start;
    switch (stage) {
    case 0: {
        if (elapsed < 60000) return;
        counts.show("no-client-60s");
#ifdef OLD_LOOP
        assert(counts.natives == 9600 && counts.snapshots == 240);
#else
        assert(counts.natives == 0 && counts.snapshots == 0 && counts.bridgePolls == 0 && counts.waits == 120);
#endif
        wchar_t name[80];
        std::swprintf(name, std::size(name), L"Local\\VodkaLiveMakeupV2Writer_%lu", (unsigned long)GetCurrentProcessId());
        writer = CreateMutexW(nullptr, FALSE, name);
        assert(writer);
        focused = false;
        break;
    }
    case 1:
        if (elapsed < 60000) return;
        counts.show("connected-background-60s");
        assert(wire->target && wire->reserved == (int)Reason::Paused);
#ifndef OLD_LOOP
        assert(counts.snapshots == 5 && counts.natives == 40);
#endif
        wire->nonce = 800;
        wire->operation = (uint32_t)Op::Apply;
        wire->item = CatalogIds.front();
        wire->requestTarget = wire->target;
        wire->requestSession = wire->session;
        wire->expires = nowMs + 15000;
        store(wire->state, (int)State::Submitted);
        break;
    case 2:
        if (elapsed < 13000) return;
        counts.show("queued-background-13s");
        assert(!counts.writes && !counts.snapshots && wire->state == (int)State::Accepted);
#ifndef OLD_LOOP
        assert(counts.natives == 8);
#endif
        focused = true;
        break;
    case 3:
        assert(elapsed < 2000);
        if (wire->state != (int)State::Response) return;
        counts.show("resume-apply");
        assert(counts.writes == 1 && wire->result == (int)Result::Applied && wire->canRestore);
        break;
    case 4:
        if (elapsed < 60000) return;
        counts.show("connected-foreground-post-apply-60s");
#ifndef OLD_LOOP
        assert(wire->target && wire->canRestore && !counts.natives && !counts.snapshots && !counts.bridgePolls);
#endif
        wardrobe.cosmetics.clear();
        focused = false;
        break;
    case 5:
        if (elapsed < 1000) return;
        counts.show("manual-cleanup-focus-loss");
#ifndef OLD_LOOP
        assert(wire->target && !wire->canRestore && counts.snapshots == 1 && !counts.writes);
#endif
        failSample = true;
        focused = true;
        break;
    case 6:
        focused = false;
        break;
    case 7:
        if (elapsed < 60000) return;
        counts.show("wardrobe-unavailable-60s");
#ifndef OLD_LOOP
        assert(!wire->target && !counts.writes && counts.snapshots <= 17 && counts.snapshots > 0);
#endif
        CloseHandle(writer);
        break;
    case 8:
        if (elapsed < 60000) return;
        counts.show("disconnected-60s");
#ifndef OLD_LOOP
        assert(!wire->target && !counts.natives && !counts.snapshots && !counts.bridgePolls);
#endif
        stopping = true;
        break;
    }
    ++stage;
    counts = {};
    start = nowMs;
}
}
int main() {
    wardrobe.cosmetics = {{17, Blush}};
    wardrobe.clothing = {222};
    wardrobe.otherParts = {111};
    shvi_api host{};
    host.script_wait = waitFrame;
    host.log = [](const char*) {};
    host.is_blocked = []() -> int { return stopping; };
    host.native_exists = [](uint64_t) { return 1; };
    host.native_init = [](uint64_t key) { activeNative = key; };
    host.native_call = nativeCall;
    host.native_push64 = [](uint64_t) {};
    host.entity_ptr = [](const shvi_entity_ref*) { return reinterpret_cast<void*>(0x10000); };
    plugin.api = &host;
    plugin.run();
    assert(stopping && wire && wire->heartbeat == 0);
    UnmapViewOfFile(wire);
    CloseHandle(map);
}
