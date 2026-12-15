// SPDX-License-Identifier: GPL-3.0-only
// Real reader, synthetic title and controls. No game process or external input.
#include "reader.cpp"
#undef NDEBUG
#include <cassert>
#include "fixture.hpp"

namespace {
using namespace wardrobe_fixture;
Fixture* world{};
std::wstring sandbox;
Entity actor{7, 9};
constexpr Entity Other{Ref.lo, Ref.hi + 1};
bool allowed = true, switched, loading, dead, mismatch, collide, revoked, moveAway;
unsigned outfits, probes, changeProbe;
unsigned changeEcsAfter{};
float distance = 3;
uint64_t now = 10000;

struct Bystander {
    alignas(16) uint8_t ped[0xA0]{};
    float meters{};
    bool human = true;
};
std::vector<Bystander> crowd;
unsigned imageChecks{};
Entity bystander(size_t index) { return {0x10000u + index, Ref.hi}; }
Bystander* lookup(Entity ref) {
    const auto index = ref.lo - bystander(0).lo;
    return ref.hi == Ref.hi && index < crowd.size() ? &crowd[index] : nullptr;
}

void configure() {
    put(world->model, 0x1CC, 0.942f);
    put(world->game_ped, 0x5C, 0.125f);
    put(world->game_ped, 0x6C, 0.125f);
    const auto state = makeup::defaultState;
    world->kit(0, Head, FaceCategory, state, state);
    world->kit(1, Hair, HairCategory, state, state);
    world->kit(2, 0x10000001, 0xEA24B45E, state, state);
    world->kit(3, 20, makeup::categories[0], state, state);
    world->kit(4, 30, makeup::categories[2], state, state);
    world->kit(5, 40, makeup::categories[3], state, state);
    put(world->owner, KitCount, uint32_t{6});
}
bool step(bool right = false, bool z = false, bool focus = true, unsigned advance = 250) {
    now += advance;
    const bool live = tick(now, focus, right, z);
    if (!live) nn::readerReset();
    return live;
}
void lockOn() {
    step(false, true);
    step(true, true);
    step(true, true);
}

int serve() {
    step();
    if (!reader || reader->nearby.published.empty()) return 3;
    std::puts("READY");
    std::fflush(stdout);
    char line[64]{};
    while (std::fgets(line, sizeof line, stdin)) {
        line[std::strcspn(line, "\r\n")] = 0;
        const std::string_view command(line);
        if (command == "lock") lockOn();
        else if (command == "tick" || command == "release") step();
        else if (command == "swap") { ++actor.lo; if (!step()) step(); }
        else if (command == "reset" || command == "quit") nn::readerReset();
        else return 2;
        std::puts("OK");
        std::fflush(stdout);
        if (command == "quit") break;
    }
    nn::readerReset();
    return 0;
}
} // namespace

namespace nn {
bool valid() { return allowed; }
bool localActor(Entity ref) { return valid() && !mismatch && sameEntity(ref, actor); }
void log(const char*) {}
const wchar_t* root() { return sandbox.c_str(); }
uintptr_t image() { ++imageChecks; return reinterpret_cast<uintptr_t>(world->image); }
uintptr_t entity(Entity ref) {
    if (const auto* person = lookup(ref)) return allowed ? reinterpret_cast<uintptr_t>(person->ped) : 0;
    if (changeEcsAfter && !--changeEcsAfter) put(world->game_ped, 0x9c, Ecs ^ 0x400000u);
    return allowed && sameEntity(ref, Ref) ? reinterpret_cast<uintptr_t>(world->game_ped) : 0;
}
int peds(Entity* refs, int capacity, PedCursor& cursor) {
    assert(allowed && capacity >= 3);
    if (!crowd.empty()) {
        int count = 0;
        while (count < capacity && cursor.next < crowd.size()) refs[count++] = bystander(cursor.next++);
        if (cursor.next == crowd.size()) cursor.next = 0;
        return count;
    }
    refs[0] = actor;
    refs[1] = refs[2] = Ref; // duplicate pool entries must not create two people
    return 3;
}
const uint64_t* call(uint64_t id, std::initializer_list<uint64_t> args) {
    static uint64_t reply[3];
    if (!valid()) return nullptr;
    std::memset(reply, 0, sizeof reply);
    Entity ref{};
    if (args.size() >= 2) ref = {args.begin()[0], args.begin()[1]};
    switch (id) {
    case PlayerPed: reply[0] = actor.lo; reply[1] = actor.hi; break;
    case PlayerIndex: break;
    case Loading: reply[0] = loading; break;
    case Dead: reply[0] = dead; break;
    case Switching: reply[0] = switched; break;
    case Playing: case FadedIn: reply[0] = 1; break;
    case Interaction: case AimLock: case FreeAim: {
        assert(args.size() == (id == Interaction ? 4 : 2) && !ref.lo);
        if (id == Interaction) ++probes;
        if (id != FreeAim) {
            *reinterpret_cast<Entity*>(ref.hi) =
                id == AimLock && (collide || changeProbe == probes) ? Other : Ref;
            reply[0] = 1;
        }
        break;
    }
    case IsHuman:
        if (auto* person = lookup(ref)) { reply[0] = person->human; break; }
        [[fallthrough]];
    case Exists: case IsPed: reply[0] = entity(ref) != 0; break;
    case IsPlayer: reply[0] = sameEntity(ref, actor); break;
    case ModelKey: reply[0] = Model; break;
    case Coords:
        assert(args.size() == 3);
        if (auto* person = lookup(ref)) { reply[0] = std::bit_cast<uint32_t>(person->meters + 1.f); break; }
        reply[0] = std::bit_cast<uint32_t>(sameEntity(ref, actor) ? 1.f : distance + 1.f);
        if (moveAway && sameEntity(ref, Ref)) distance = 101;
        break;
    case Outfit:
        ++outfits;
        reply[0] = 0xE6B50A84;
        if (revoked) allowed = false;
        break;
    default: assert(false);
    }
    return reply;
}
}

namespace {
std::string get(const std::wstring& path) {
    std::string data;
    assert(readFile(path, data));
    return data;
}
bool has(const std::string& data, const char* text) { return data.find(text) != std::string::npos; }

void nearbyTests() {
    NearbyScan scan;
    SessionIds ids;
    const auto populate = [](size_t count) {
        crowd.assign(count, {});
        for (size_t i = 0; i < count; ++i) {
            auto& person = crowd[i];
            std::memcpy(person.ped, world->game_ped, sizeof person.ped);
            put(person.ped, 0x9c, Ecs + static_cast<uint32_t>(i));
            person.meters = static_cast<float>((count - i) % 23 + 1);
        }
    };
    auto when = now;
    populate(ScanBatch);
    scan.begin(actor, 30, when);
    scan.step(actor, when);
    assert(!scan.busy() && scan.finish(ids, when) && scan.published.size() == ScanBatch);
    const auto previous = scan.published;
    populate(144);
    std::vector<size_t> expected;
    for (size_t i = 0; i < crowd.size(); ++i) expected.push_back(i);
    std::stable_sort(expected.begin(), expected.end(),
        [](size_t a, size_t b) { return crowd[a].meters < crowd[b].meters; });
    const auto run = [&]() {
        scan.begin(actor, 50, when);
        unsigned samples = 0;
        while (scan.busy()) {
            imageChecks = 0;
            scan.step(actor, when += 16);
            // The synthetic title is valid. Each scale read asks for the
            // title image twice and no other operation here asks for it.
            assert(imageChecks <= 2 * ScanBatch && scan.working.size() <= NearbyLimit);
            if (scan.cursor.next) assert(!imageChecks);
            samples += imageChecks / 2;
            if (scan.reported.radius == 30) {
                assert(scan.published == previous && !scan.reported.limited);
                assert(has(scan.json("test", {}, when), "\"radius_m\":30"));
            }
        }
        assert(samples == NearbyLimit);
        return scan.finish(ids, when);
    };
    assert(run() && scan.reported.limited && scan.published.size() == NearbyLimit);
    for (size_t i = 0; i < NearbyLimit; ++i) {
        assert(sameEntity(scan.published[i].target.entity, bystander(expected[i])));
        assert(scan.published[i].scales.model == 0.942f && scan.published[i].scales.instance == 1.125f);
    }
    assert(!run()); // identical result can wait for the regular heartbeat
    put(crowd[expected.back()].ped, 0x5c, 0.2f); // discarded candidate
    assert(!run());
    put(crowd[expected[0]].ped, 0x5c, 0.2f);
    assert(run() && !scan.published[0].scales.instance);
    populate(NearbyLimit + 1);
    crowd.back().human = false;
    scan.begin(actor, 30, when);
    do { scan.step(actor, when += 16); } while (scan.cursor.next);
    assert(scan.busy() && scan.nextScale == ScanBatch);
    auto* replaced = lookup(scan.working.back().target.entity);
    put(replaced->ped, 0x9c, Ecs ^ 0x400000u);
    while (scan.busy()) scan.step(actor, when += 16);
    assert(scan.finish(ids, when) && !scan.reported.limited);
    assert(!scan.published.back().scales.model && !scan.published.back().scales.instance);
    scan.begin(actor, 30, when);
    do { scan.step(actor, when += 16); } while (scan.cursor.next);
    imageChecks = 0;
    scan.step(actor, when += 5001);
    assert(!scan.busy() && !imageChecks && scan.finish(ids, when));
    assert(scan.reported.status == "inactive" && scan.published.empty());
    crowd.clear();
    std::puts("PASS bounded nearest 32, stable ties, per-tick scales, atomic publication, changed ECS and scan expiry.");
}

void scaleTests() {
    const Target target{Ref, Model, Source::NearbyRequest, Ecs};
    const auto check = [&](float model, float a, float b, float expectedModel, float expectedInstance) {
        put(world->model, 0x1CC, model);
        put(world->game_ped, 0x5C, a);
        put(world->game_ped, 0x6C, b);
        const auto scales = readScales(target);
        assert(scales.model == expectedModel && scales.instance == expectedInstance);
        return personFields(1, Model, 3, scales);
    };
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    const auto inf = std::numeric_limits<float>::infinity();
    assert(has(check(nan, 0, 0, 0, 1), "\"model_scale\":null,\"instance_scale\":1"));
    assert(has(check(1, 0, nan, 1, 0), "\"model_scale\":1,\"instance_scale\":null"));
    assert(has(check(0, inf, inf, 0, 0), "\"model_scale\":null,\"instance_scale\":null"));
    check(0.8f, 0, 1e-5f, 0.8f, 0);
    check(1.25f, -0.125f, -0.125f, 1.25f, 0.875f);
    check(0.799f, nan, 0, 0, 0);
    check(1.251f, -0.3f, -0.3f, 0, 0);
    check(inf, 0.299999f, 0.300001f, 0, 0);
    check(1, 0.125f, 0.1f, 1, 0);
    check(1, 0.125f, 0.125001f, 1, 1.125f);
    const auto rejected = [](Target who) {
        const auto value = readScales(who);
        assert(!value.model && !value.instance);
    };
    rejected({Other, Model, Source::NearbyRequest, Ecs});
    rejected({Ref, Model ^ 1u, Source::NearbyRequest, Ecs});
    rejected({Ref, Model, Source::NearbyRequest, Ecs ^ 0x400000u});
    put(world->image, 0x80 + offsetof(IMAGE_NT_HEADERS64, FileHeader.TimeDateStamp), TitleBuild + 1);
    rejected(target);
    put(world->image, 0x80 + offsetof(IMAGE_NT_HEADERS64, FileHeader.TimeDateStamp), TitleBuild);
    changeEcsAfter = 2;
    rejected(target);
    assert(!changeEcsAfter);
    put(world->game_ped, 0x9c, Ecs);
    allowed = false;
    rejected(target);
    allowed = true;
    configure();
    std::puts("PASS model/instance independence, finite paired slots, bounds, build, identity change and revocation.");
}

void tests() {
    scaleTests();
    nearbyTests();
    const auto original = sandbox;
    sandbox.clear();
    assert(step() && !reader); // file access is independent of live eligibility
    sandbox = original;
    step();
    assert(reader && reader->nearby.published.size() == 1);
    const auto paths = reader->store;
    assert(has(get(paths.nearbyPath), "NPC-000001"));
    constexpr auto scales = "\"model_scale\":0.942,\"instance_scale\":1.125";
    assert(has(get(paths.nearbyPath), scales));
    auto send = [&](const std::string& token, const char* mode = "nearby", bool old = false,
                    const FILETIME* stamp = nullptr) {
        const auto& path = mode ? paths.makeupRequestPath : paths.requestPath;
        const auto text = reader->store.session + "\nNPC-000001\n" + modelHex(Model) + "\n" +
                          token + "\n" + (mode ? std::string(mode) + "\n" : "");
        assert(writeFile(path, text));
        if (old || stamp) {
            HANDLE file = CreateFileW(path.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            FILETIME stale{1,0};
            assert(file != INVALID_HANDLE_VALUE && SetFileTime(file, nullptr, nullptr, old ? &stale : stamp));
            CloseHandle(file);
        }
    };
    auto token = [](char c) { return std::string(32, c); };
    auto response = [&]() { return get(paths.makeupResultPath); };

    step(true);
    step(true, true);
    step(true, true);
    step(false, true);
    step(true, true, false);
    step(true, true);
    step(true, true);
    assert(!outfits);
    collide = true;
    lockOn();
    assert(!outfits);
    collide = false;
    step(true, true);
    changeProbe = probes + 3; // changes after the kit snapshot but before publication
    step(true, true);
    assert(outfits == 1 && get(paths.latestPath).empty() && get(paths.historyPath).empty());
    step();
    std::puts("PASS ordered Z/right, focus edges, simultaneous lock conflict and final target change.");

    send(token('a'));
    step();
    const auto result = response();
    assert(has(result, "partial") && has(result, "0x00000014") && !has(result, "outfit") &&
           !has(result, "0xCC0BA891") && !has(result, "raw_key"));
    send(token('A'), nullptr);
    step();
    send(token('A'), "lock");
    step();
    assert(outfits == 1 && response() == result && get(paths.historyPath).empty());
    send(token('b'), "nearby", true);
    step();
    assert(has(response(), "expired"));
    send(token('c'), nullptr, true);
    step();
    assert(outfits == 1);
    send(token('C'), nullptr);
    step();
    assert(outfits == 1); // replacing an expired token must not refresh its authority
    send("short");
    step();
    assert(has(response(), "expired"));
    FILETIME stamp{};
    GetSystemTimeAsFileTime(&stamp);
    const auto first = std::string(31, '9') + "a", second = std::string(31, '9') + "b";
    send(first, "nearby", false, &stamp);
    step();
    assert(has(response(), first.c_str()));
    const auto busy = CreateFileW(paths.makeupResultPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(busy != INVALID_HANDLE_VALUE);
    send(second, "nearby", false, &stamp); // same name, timestamp and size
    step();
    assert(has(reader->store.makeupPending, second.c_str()) && has(response(), first.c_str()));
    CloseHandle(busy);
    step();
    assert(reader->store.makeupPending.empty() && has(response(), second.c_str()));
    send(first, "nearby", false, &stamp);
    step();
    assert(has(response(), second.c_str()));
    std::puts("PASS same-time replacement, stale-token replay, sharing conflict and publication retry.");
    send(token('d'));
    moveAway = true;
    step();
    moveAway = false;
    distance = 3;
    assert(has(response(), "out_of_range"));
    step(false, false, true, 1100);
    send(token('e'));
    put(world->game_ped, 0x9c, Ecs ^ 0x400000u);
    step();
    assert(has(response(), "target_lost"));
    put(world->game_ped, 0x9c, Ecs);
    step(false, false, true, 1100);
    send(token('f'));
    world->kit(4, 30, makeup::categories[0], makeup::defaultState, makeup::defaultState);
    step();
    assert(has(response(), "ambiguous") && !has(response(), "0x00000014"));
    configure();
    world->kit(4, 30, makeup::categories[2], makeup::defaultState, 0);
    send(token('0'));
    step();
    assert(has(response(), "\"unverified_layers\":true") && !has(response(), "0x0000001E"));
    configure();
    const auto state = makeup::defaultState;
    world->kit(6, 50, makeup::categories[1], state, state);
    world->kit(7, 60, makeup::categories[4], state, state);
    world->kit(8, 70, makeup::categories[5], state, state);
    put(world->owner, KitCount, uint32_t{9});
    send(token('8'));
    step();
    assert(has(response(), "\"appearance_status\":\"captured\"") && has(response(), "0x00000046"));
    put(world->owner, KitCount, uint32_t{3});
    send(token('9'));
    step();
    assert(has(response(), "\"appearance_status\":\"none\""));
    configure();
    assert(outfits == 1 && get(paths.historyPath).empty() && get(paths.latestPath).empty());
    std::puts("PASS makeup isolation, duplicate/cross-channel token, stale and malformed requests, range, ECS and layers.");

    step(false, true);
    step(true, true);
    send(token('1'));
    step(true, true);
    step(true, true);
    assert(has(response(), token('1').c_str()) && outfits == 1);
    lockOn();
    const auto latest = get(paths.latestPath);
    assert(has(latest, scales) && has(get(paths.historyPath), scales));
    assert(outfits == 2 && has(latest, "\"live\":true") && has(latest, "0xCC0BA891") &&
           has(latest, "0xEA24B45E") && has(latest, "0xE6B50A84") && !get(paths.historyPath).empty());
    send(token('2'), "lock");
    changeProbe = probes + 3;
    step(true, true);
    assert(has(response(), "target_lost") && !reader->lock.id && !reader->active.model);
    lockOn();
    step();
    assert(has(get(paths.latestPath), "\"live\":false"));
    send(token('3'), "lock");
    step();
    assert(has(response(), "partial"));
    send(token('4'), "lock");
    step(false, false, true, 5100);
    assert(has(response(), "target_lost"));
    // A full request must re-read the target instead of copying the nearby sample.
    put(world->game_ped, 0x6C, std::numeric_limits<float>::quiet_NaN());
    send(token('5'), nullptr);
    step();
    assert(has(get(paths.latestPath), token('5').c_str()));
    const auto history = get(paths.historyPath);
    constexpr auto incomplete = "\"model_scale\":0.942,\"instance_scale\":null";
    assert(has(history, incomplete) && has(get(paths.latestPath), incomplete));
    auto old = history.substr(0, history.size() - 1);
    old.erase(old.find(incomplete) - 1, std::strlen(incomplete) + 1);
    const auto refreshed = history.substr(0, history.size() - 1);
    assert(mergeHistory(old + "\n", refreshed) == history);
    old.replace(old.find("NPC-000001"), 10, "NPC-000002");
    assert(mergeHistory(old + "\n", refreshed) == old + "\n" + history);
    std::puts("PASS scale JSON in nearby, lock, fresh request and history; old history preserved across distinct targets.");
    assert(std::count(history.begin(), history.end(), '\n') == 1);
    std::puts("PASS makeup priority, full capture, held-lock recheck, released-lock grace, expiry, history deduplication.");

    send(token('6'), nullptr);
    ++actor.lo;
    assert(!step() && !reader);
    step();
    assert(reader && reader->store.session != paths.session && get(paths.historyPath) == history);
    switched = true;
    assert(!step(false, false, false));
    assert(!reader && has(get(paths.nearbyPath), "inactive"));
    switched = false;
    loading = true;
    assert(!step());
    loading = false;
    dead = true;
    assert(!step());
    dead = false;
    mismatch = true;
    assert(!step());
    assert(!reader);
    mismatch = false;
    step();
    send(token('7'), nullptr);
    revoked = true;
    assert(!step());
    assert(!reader && get(paths.historyPath) == history && !has(get(paths.latestPath), token('7').c_str()));
    assert(!writeFile(paths.historyPath, "denied") && get(paths.historyPath) == history);
    std::puts("PASS actor and session rotation, switch, local mismatch, mid-capture revocation and disconnect.");
    std::puts("PASS background switch, loading and death revoke live eligibility; capture directory failure does not.");
    for (auto path : {paths.nearbyPath, paths.requestPath, paths.makeupRequestPath, paths.makeupResultPath,
                      paths.historyPath, paths.latestPath}) assert(DeleteFileW(path.c_str()));
    assert(RemoveDirectoryW(paths.directoryPath.c_str()) && RemoveDirectoryW(sandbox.c_str()));
}
}

int main(int argc, char** argv) {
    Fixture sample;
    world = &sample;
    configure();
    wchar_t current[1024]{};
    const auto count = GetCurrentDirectoryW(1024, current);
    if (!count || count >= 1024) return 1;
    sandbox = current;
    if (argc == 2 && std::strcmp(argv[1], "--serve") == 0) {
        if (GetFileAttributesW((sandbox + L"\\NuanNuanNpcReader").c_str()) != INVALID_FILE_ATTRIBUTES) return 1;
        return serve();
    }
    if (argc != 1) return 1;
    sandbox += L"\\reader-fixture-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(now);
    if (!CreateDirectoryW(sandbox.c_str(), nullptr)) return 1;
    tests();
}
