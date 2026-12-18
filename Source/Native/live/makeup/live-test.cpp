// SPDX-License-Identifier: GPL-3.0-only
#include "session.hpp"

#undef NDEBUG
#include <cassert>
#include <map>
#include <string>
#include <fstream>
#include <set>
#include <thread>

// All game-facing operations in this test target go to a synthetic story world.
// No module lookup, game process discovery, or DLL loading.
namespace nn {
namespace {
alignas(16) uint8_t actor[0xA0], model[0x70];
uint32_t clockTick{};
uint64_t identity{1};
bool allowed{}, switching{}, dead{}, loading{}, playing{true}, fadedIn{true};
bool local{true};
unsigned calls{};
}
bool valid() { return allowed; }
bool localActor(Entity ref) {
    if (allowed && local && ref.lo == identity && ref.hi == 7) return true;
    allowed = false;
    return false;
}
void log(const char*) {}
uintptr_t entity(Entity ref) {
    assert(allowed && ref.lo == identity && ref.hi == 7);
    return reinterpret_cast<uintptr_t>(actor);
}
const uint64_t* call(uint64_t id, std::initializer_list<uint64_t> args) {
    assert(allowed);
    ++calls;
    static uint64_t result[2];
    result[1] = 0;
    switch (id) {
    case 0x6471F11FF69D8A77ull: result[0] = identity; result[1] = 7; break;
    case 0x26A8372BB81C7A4Full: result[0] = 0; break;
    case 0x93551A734004CA67ull: assert(args.size() == 1 && !*args.begin()); result[0] = playing; break;
    case 0x582C0998B0981713ull: result[0] = clockTick; break;
    case 0xAD6886E212DF34E0ull: result[0] = switching; break;
    case 0x0430B50DC8065BD9ull: result[0] = fadedIn; break;
    case 0x6F9A64F38E2B40A7ull: result[0] = loading; break;
    case 0x18AFB44582A4E077ull:
        assert(args.size() == 2 && *args.begin() == identity && args.begin()[1] == 7);
        result[0] = dead; break;
    default: assert(false); return nullptr;
    }
    return result;
}
} // namespace nn

namespace {
using namespace makeup;
using namespace live;

const Kit Original{10, Blush};
const Kit Picked{20, Blush};
const Kit Manual{30, Lipstick};

struct Ped {
    unsigned id{};
    explicit operator bool() const { return id != 0; }
    bool operator==(const Ped&) const = default;
};
struct Look {
    Kits cosmetics{Original};
    unsigned body{42}, hair{12}, clothes{23};
    bool operator==(const Look&) const = default;
    bool sameNonMakeup(const Look& other) const {
        return body == other.body && hair == other.hair && clothes == other.clothes;
    }
};

template<class Ped, class Look>
struct FakeGame {
    LoadTrace trace{};
    void report(const Command&, Result) {}
    Look look;
    bool supported{true}, camera{};
    bool bind() const { return supported; }
    bool healthy() const { return true; }
    Reason sceneCheck() const { return camera ? Reason::Camera : Reason::Ready; }
    void reset() { collections.clear(); resources.clear(); }
    std::map<uint32_t, Kits> collections;
    bool loading{}, reject{}, partial{}, changedClothing{};
    unsigned stallId{}, failId{};
    Kits requested{Picked};
    mutable unsigned snapshots{};
    bool assembling{}, assembleAfterRemoval{}, blocked{}, delayedRemoval{}, interrupted{};
    unsigned applies{}, removes{}, releases{}, nextCollection{1};
    std::map<uint32_t, uint32_t> categories;
    std::map<uint64_t, bool> resources;
    unsigned streamed{}, freed{};
    uint64_t rejectedModel{};

    uint32_t liveCategory(uint32_t key) { return categories[key]; }
    Request donor(uint64_t model) {
        if (model == rejectedModel) return {};
        assert(model && !resources.contains(model));
        resources[model] = false;
        ++streamed;
        return {model, 42};
    }
    bool loaded(Request r) const { assert(r.hi == 42); return resources.at(r.lo); }
    void releaseDonor(Request r) {
        assert(r.hi == 42 && resources.erase(r.lo) == 1);
        ++freed;
    }

    bool snapshot(Ped, Look& out, Reason* = nullptr) const {
        ++snapshots;
        if (assembling) return false;
        out = look;
        return true;
    }
    Kits candidate(uint32_t item) const {
        if (item == 1) return requested;
        for (const auto& entry : NativeLooks)
            if (entry.item == item) {
                Kits result(entry.kits, entry.kits + entry.count);
                normalize(result);
                return result;
            }
        return {};
    }
    uint32_t collection(Ped, const Look&, const Kits& kits) {
        if (nextCollection == failId) return 0;
        collections[nextCollection] = kits;
        return nextCollection++;
    }
    uint32_t request(uint32_t id) const { assert(id && collections.contains(id)); return id; }
    bool loaded(uint32_t request) const { return request && !loading && request != stallId; }
    bool apply(Ped, uint32_t request, Dispatch& dispatch) {
        dispatch = blocked ? Dispatch::Skipped : interrupted ? Dispatch::Interrupted : Dispatch::Completed;
        if (blocked) return false;
        ++applies;
        const auto& desired = collections.at(request);
        if (partial) {
            look.cosmetics.insert(look.cosmetics.end(), desired.begin(), desired.end());
            normalize(look.cosmetics);
            partial = false;
        } else if (!reject) look.cosmetics = desired;
        if constexpr (requires { look.clothes; }) {
            if (changedClothing) ++look.clothes;
        }
        return !reject && !interrupted;
    }
    bool remove(Ped, Kit kit) {
        if (assembling) return false;
        ++removes;
        if (!delayedRemoval) std::erase(look.cosmetics, kit);
        assembling = assembleAfterRemoval;
        return true;
    }
    void releaseCollection(uint32_t id) { if (id) { assert(collections.erase(id) == 1); ++releases; } }
};

template<class Ped>
struct FakeBridge {
    bool active{true}, available{true};
    bool focused() const { return active; }
    bool ready(Ped = {}) const { return available; }
    uint64_t clock{};
    bool enabled{}, renderReady{true}, reject{};
    unsigned enters{}, leaves{};
    int enter(Ped) {
        if (reject) return 0;
        ++enters;
        if (enabled) return 2;
        enabled = true;
        return 1;
    }
    bool confirmed(Ped) const { return renderReady && enabled; }
    bool leave(Ped) { ++leaves; enabled = false; return true; }
    uint64_t now() const { return clock; }
};

using Response = std::optional<std::pair<Command, Result>>;
struct Fixture {
    FakeGame<Ped, Look> game;
    FakeBridge<Ped> bridge;
    Worker<decltype(game), decltype(bridge), Ped, Look> worker{game, bridge};
    Ped player{1};
    uint64_t clock{100};
    static constexpr uint64_t Session = 0xAC60;

    Fixture() { observe(); }
    Command command(uint64_t nonce = 1, Op op = Op::Apply) {
        return {op, nonce, Session, worker.token(), clock + 14000, op == Op::Apply ? 1u : 0u};
    }
    Command capture(std::initializer_list<Layer> layers, uint64_t nonce = 1, Op op = Op::Whole) {
        auto cmd = command(nonce, op);
        cmd.item = layers.size();
        std::copy(layers.begin(), layers.end(), cmd.layers.begin());
        return cmd;
    }
    void expect(Result result) {
        assert(!advance());
        assert(!advance());
        auto response = advance(150);
        assert(response && response->second == result);
    }
    Response observe(bool safe = true) {
        auto response = worker.observe(player);
        if (player && safe && !worker.busy()) worker.observeWardrobe(game.look);
        return response;
    }
    Response start(Command request, const Look* whenQueued = nullptr) {
        bridge.clock = clock;
        return worker.start(request, player, true, Session, clock, request.item == 1, true, whenQueued);
    }
    Response advance(uint64_t duration = 1, bool safe = true) {
        clock += duration;
        bridge.clock = clock;
        if (auto response = observe(safe)) return response;
        return worker.advance(player, safe, true, clock);
    }
    void apply() {
        assert(!start(command()));
        assert(!advance());
        assert(!advance());
        assert(advance(150)->second == Result::Applied);
        assert(game.look.cosmetics == Kits{Picked} && worker.canRestore() && bridge.enabled);
    }
};

void nativeTests() {
    struct Row {
        uint32_t item;
        uint8_t padding[52];
        uint32_t capacity, count;
        uint64_t* elements;
    };
    static_assert(offsetof(Row, capacity) == 0x38 && offsetof(Row, count) == 0x3c && offsetof(Row, elements) == 0x40);
    size_t direct{}, total{}, priorRejected{};
    for (const auto& look : NativeLooks) {
        assert(look.item && (!total || look.item > NativeLooks[total-1].item));
        ++total;
        direct += look.direct;
        uint64_t refs[5]{};
        std::map<uint32_t,uint32_t> categories;
        for (unsigned i = 0; i < look.count; ++i) {
            const auto kit = look.kits[i];
            refs[i] = (uint64_t(KitRef) << 32) | kit.key;
            assert(categories.emplace(kit.key, kit.category).second);
        }
        Row row{look.item, {}, 5, look.count, refs};
        auto ptr = reinterpret_cast<uintptr_t>(&row);
        LoadTrace trace{123};
        auto decode = [&] {
            return decodeLook(look.item, look.item, look.direct ? 0 : ptr,
                              [&](auto id) { return categories.at(id); }, trace);
        };
        Kits expected(look.kits, look.kits + look.count);
        normalize(expected);
        assert(decode() == expected);
        priorRejected += std::ranges::any_of(expected, [](Kit kit){ return !layer(kit.category); });
        Snapshot s;
        for (auto kit : expected) {
            s.add(kit, false);
            s.add(kit, true);
        }
        normalize(s.cosmetics);
        assert(s.cosmetics == expected && s.clothing.empty() && s.otherParts.empty() && s.unknownNative.empty());
        Fixture f;
        f.game.requested = expected;
        assert(!f.start(f.command()));
        f.expect(Result::Applied);
        assert(f.game.look.cosmetics == expected && f.game.look.sameNonMakeup(Look{}));
        assert(!f.start(f.command(2, Op::Restore)));
        f.expect(Result::Restored);
        assert(f.game.look == Look{} && f.game.releases == 4);
        if (!look.direct) {
            ++row.count;
            assert(decode().empty() && !std::strcmp(trace.reason, "row-count"));
            --row.count;
            auto first = refs[0];
            refs[0] ^= (uint64_t(1) << 32);
            assert(decode().empty() && !std::strcmp(trace.reason, "kit-tag"));
            refs[0] = (uint64_t(KitRef) << 32) | 0xDEADBEEFu;
            assert(decode().empty() && !std::strcmp(trace.reason, "kit-not-in-item"));
            refs[0] = first;
            if (look.count > 1) {
                std::swap(refs[0], refs[1]);
                assert(decode() == expected);
                refs[1] = refs[0];
                assert(decode().empty() && !std::strcmp(trace.reason, "duplicate-kit"));
                refs[1] = first;
            }
        }
        if (look.item == 0x23A9FB35u) {
            assert((expected == Kits{{0x0C88E1B8u,0xD45CC3CEu}, {0x17401627u,0xA9B16C2Eu},
                                     {0xDC1FC815u,0x0242A48Fu}, {0xF0ABA826u,0x637BC818u}}));
            categories[0x0C88E1B8u] = Blush;
            assert(decode().empty() && !std::strcmp(trace.reason, "kit-category"));
            char log[384]{};
            trace.format(log, sizeof log, {Op::Apply, 0x44, 1, 2, 300, look.item}, Result::LoadFailed, 145);
            assert(std::strstr(log, "nonce=0000000000000044") && std::strstr(log, "item=23A9FB35 result=9") &&
                   std::strstr(log, "key=0C88E1B8 value=83973CBA expected=D45CC3CE") && std::strstr(log, "elapsed_ms=22"));
            std::puts(log);
        }
        categories[look.kits[0].key] = 0;
        assert(decode().empty() && !std::strcmp(trace.reason, "kit-category"));
    }
    assert(total == 69 && direct == 4 && priorRejected == 69);
    for (uint32_t type : {0xD45CC3CEu,0xA9B16C2Eu,0xDFB2BD42u,0xB451C220u}) {
        Snapshot s;
        s.add({0x11223344u,type}, false);
        assert(s.cosmetics.empty() && s.clothing.size() == 1 && s.unknownNative.size() == 1);
        Fixture f;
        assert(f.start(f.capture({{0x11223344u,type,0}}))->second == Result::Invalid);
    }
    for (unsigned id : {1u,2u}) {
        Fixture f;
        f.game.failId = id;
        assert(f.start(f.command())->second == Result::LoadFailed);
        assert(!std::strcmp(f.game.trace.phase, id == 1 ? "prepare-target" : "prepare-undo"));
        assert(f.game.releases == id - 1 && !f.game.applies && !f.bridge.enters);
        Fixture g;
        g.game.stallId = id;
        assert(!g.start(g.command()) && !g.advance());
        assert(g.advance(6500)->second == Result::LoadFailed);
        assert(!std::strcmp(g.game.trace.phase, id == 1 ? "wait-target" : "wait-undo"));
        assert(g.game.releases == 2 && !g.game.applies && !g.bridge.enters);
    }
    std::puts("All 69 native look fixtures (65 rows, 4 direct), exact kit validation, apply / restore, unknown slot, failure stages passed.");
}

void transactionTests() {
    {
        Fixture f;
        f.apply();
        assert(!f.start(f.command(2, Op::Restore)));
        assert(!f.advance());
        assert(!f.advance());
        assert(f.advance(150)->second == Result::Restored);
        assert(f.game.look == Look{} && !f.bridge.enabled && !f.worker.canRestore());
        assert(f.game.applies == 2 && f.game.releases == 4);
    }
    {
        Fixture f;
        const Command cmd = f.command();
        f.apply();
        assert(f.start(cmd)->second == Result::Duplicate);
        f.clock = cmd.expires;
        assert(f.start(cmd)->second == Result::Expired);
        auto wrongSession = f.command(2);
        ++wrongSession.session;
        assert(f.start(wrongSession)->second == Result::Expired);
        assert(f.game.applies == 1);
    }
    {
        Fixture f;
        auto command = f.command();
        assert(!f.start(command));
        f.player = {2};
        assert(f.advance()->second == Result::TargetChanged);
        command.nonce++;
        assert(f.start(command)->second == Result::TargetChanged);
        assert(f.game.applies == 0 && f.game.releases == 2);
    }
    {
        Fixture f;
        f.game.loading = true;
        assert(!f.start(f.command()));
        assert(!f.advance(6400));
        assert(f.advance(100)->second == Result::LoadFailed);
        assert(f.game.applies == 0 && f.game.look == Look{} && f.game.releases == 2);
    }
    {
        Fixture f;
        auto command = f.command();
        command.expires = f.clock + 5;
        assert(!f.start(command));
        assert(f.advance(5)->second == Result::Expired);
        assert(f.game.applies == 0 && f.bridge.enters == 0 && f.game.releases == 2);
    }
    {
        Fixture f;
        f.game.reject = f.game.partial = true;
        assert(!f.start(f.command()));
        assert(!f.advance());
        f.game.reject = false;
        assert(!f.advance(3500));
        assert(!f.advance());
        assert(f.advance(150)->second == Result::RolledBack);
        assert(f.game.look == Look{} && f.game.applies == 2 && f.game.releases == 2 && !f.bridge.enabled);
    }
    {
        Fixture f;
        f.apply();
        f.game.look.cosmetics.clear();
        f.clock += 260;
        assert(!f.observe());
        assert(!f.worker.canRestore());
        assert(f.start(f.command(2, Op::Restore))->second == Result::External);
        assert(f.game.look.cosmetics.empty() && f.bridge.enabled && f.game.applies == 1);
        assert(!f.start(f.command(3)));
        assert(!f.advance());
        assert(!f.advance());
        assert(f.advance(150)->second == Result::Applied);
        assert(!f.start(f.command(4, Op::Restore)));
        assert(!f.advance());
        assert(!f.advance());
        assert(f.advance(150)->second == Result::Restored);
        assert(f.game.look.cosmetics.empty() && f.bridge.enabled);
    }
    {
        Fixture f;
        f.bridge.renderReady = false;
        assert(!f.start(f.command()));
        assert(!f.advance());
        assert(!f.advance());
        f.game.look.cosmetics.clear();
        assert(f.advance()->second == Result::External);
        assert(f.game.look.cosmetics.empty() && f.game.applies == 1 && f.bridge.enabled);
    }
    {
        Fixture f;
        const Look queued = f.game.look;
        f.game.look.cosmetics = {Manual};
        assert(f.start(f.command(), &queued)->second == Result::External);
        assert(f.game.look.cosmetics == Kits{Manual} && f.game.applies == 0);
    }
    {
        Fixture f;
        assert(!f.start(f.command()));
        assert(!f.advance());
        f.game.look.cosmetics = {Manual};
        assert(f.advance(1, false)->second == Result::Unconfirmed);
        assert(f.game.look.cosmetics == Kits{Manual} && f.game.applies == 1 && f.game.releases == 2);
    }
    {
        Fixture f;
        f.game.changedClothing = true;
        assert(!f.start(f.command()));
        assert(!f.advance());
        assert(!f.advance() && !f.advance(175));
        assert(f.advance(175)->second == Result::Unconfirmed);
        assert(f.game.look.clothes != Look{}.clothes && f.game.applies == 1 && f.game.removes == 0);
        assert(f.worker.canRestore() && f.game.trace.restore && f.game.trace.drift == 3);
        f.game.changedClothing = false;
        const auto changed = f.game.look;
        assert(!f.start(f.command(2, Op::Restore)));
        f.expect(Result::Restored);
        assert(f.game.look.sameNonMakeup(changed) && f.game.look.cosmetics == Kits{Original});
    }
    {
        Fixture f;
        f.bridge.reject = true;
        assert(!f.start(f.command()));
        assert(f.advance()->second == Result::BridgeUnavailable);
        assert(f.game.look == Look{} && f.game.applies == 0 && f.game.releases == 2);
    }
    for (const auto op : {Op::Parts, Op::Whole, Op::Apply}) {
        Fixture f;
        f.game.look.cosmetics = {Picked};
        f.game.categories[Picked.key] = Picked.category;
        const auto cmd = op == Op::Apply ? f.command() : f.capture({{Picked.key, Blush, 0}}, 1, op);
        assert(!f.start(cmd));
        assert(!f.advance());
        assert(!f.advance());
        assert(f.advance(150)->second == Result::Already);
        assert(f.worker.canRestore() && f.bridge.enabled);
        assert(!f.start(f.command(2, Op::Restore)));
        assert(!f.advance());
        assert(!f.advance());
        assert(f.advance(150)->second == Result::Restored);
        assert(f.game.collections.empty() && f.game.applies == 0 && f.game.releases == 0 && !f.bridge.enabled);
    }
    {
        Fixture f;
        f.game.look.cosmetics = {Picked};
        f.bridge.enabled = true;
        assert(!f.start(f.command()));
        assert(!f.advance());
        assert(!f.advance());
        assert(f.advance(150)->second == Result::Already);
        assert(!f.worker.canRestore() && f.game.collections.empty() && f.game.applies == 0 && f.bridge.enabled);
    }
}

void recoveryTests() {
    {
        Fixture f;
        f.game.interrupted = true;
        assert(!f.start(f.command()));
        assert(f.advance()->second == Result::Unconfirmed && !f.worker.canRestore());
        assert(f.game.applies == 1 && !f.bridge.leaves && f.game.releases == 2);
        assert(f.game.look.cosmetics == Kits{Picked});
    }
    for (bool interrupted : {false, true}) {
        Fixture f;
        f.game.reject = f.game.partial = true;
        assert(!f.start(f.command()) && !f.advance());
        f.game.interrupted = interrupted;
        f.game.blocked = !interrupted;
        assert(f.advance(3500)->second == Result::Unconfirmed && !f.worker.canRestore());
        assert(f.game.applies == (interrupted ? 2 : 1) && !f.game.removes);
    }
    {
        Fixture f;
        f.game.blocked = true;
        assert(!f.start(f.command()));
        assert(f.advance()->second == Result::NotReady && !f.worker.canRestore());
        assert(!f.game.applies && !f.bridge.enabled && f.game.releases == 2);
    }
    for (unsigned i = 0; i < 4; ++i) {
        Fixture f;
        f.game.reject = true;
        assert(!f.start(f.command()) && !f.advance());
        f.game.look.cosmetics = {Picked};
        assert(!f.advance() && !f.advance(175));
        if (i == 0) {
            f.bridge.renderReady = false;
            assert(!f.advance(175));
            f.bridge.renderReady = true;
            assert(!f.advance(175));
            assert(f.advance(3500)->second == Result::Unconfirmed);
        } else if (i == 1) {
            f.player = {2};
            assert(f.advance(175)->second == Result::TargetChanged);
        } else if (i == 2) {
            assert(f.advance(175, false)->second == Result::Unconfirmed);
        } else {
            assert(f.advance(14000)->second == Result::Unconfirmed);
        }
        assert(!f.worker.canRestore() && f.game.applies == 1 && !f.game.removes);
    }
    for (bool all : {false, true}) {
        Fixture f;
        f.game.partial = f.game.delayedRemoval = true;
        f.game.look.cosmetics = {Original, Manual};
        assert(!f.start(f.command()) && !f.advance() && !f.advance() && !f.advance(50));
        assert(f.game.removes == 1);
        std::erase(f.game.look.cosmetics, Manual);
        if (all) std::erase(f.game.look.cosmetics, Original);
        assert(f.advance()->second == Result::External && f.game.removes == 1);
    }
    for (const auto op : {Op::Parts, Op::Whole, Op::Apply}) {
        Fixture f;
        f.game.categories[Picked.key] = Picked.category;
        const auto cmd = op == Op::Apply ? f.command() : f.capture({{Picked.key, Blush, 0}}, 1, op);
        f.game.reject = true;
        assert(!f.start(cmd) && !f.advance());
        f.game.reject = false;
        f.game.look.cosmetics = {Picked};
        assert(!f.advance() && !f.advance(175));
        const auto outcome = f.advance(175);
        if (!outcome) {
            // Reproduce the original timeout and compensation before failing.
            assert(!f.advance(3200) && !f.advance());
            const auto rollback = f.advance(150);
            assert(rollback && rollback->second == Result::RolledBack && f.game.look == Look{});
            std::fprintf(stderr, "Exact delayed readback was undone (apply calls=%u)\n", f.game.applies);
        }
        assert(outcome && outcome->second == Result::Unconfirmed && f.worker.canRestore());
        assert(f.game.look.cosmetics == Kits{Picked} && f.game.applies == 1);
        assert(!f.start(f.command(2, Op::Restore)));
        f.expect(Result::Restored);
        assert(f.game.look == Look{} && !f.bridge.enabled);
    }
    for (const auto op : {Op::Parts, Op::Whole, Op::Apply}) {
        Fixture f;
        f.game.categories[Picked.key] = Picked.category;
        f.game.look.cosmetics = {Original, Manual};
        const auto original = f.game.look;
        const auto cmd = op == Op::Apply ? f.command() : f.capture({{Picked.key, Blush, 0}}, 1, op);
        f.game.partial = f.game.assembleAfterRemoval = true;
        assert(!f.start(cmd) && !f.advance() && !f.advance());
        assert(f.game.removes == 1 && f.game.assembling);
        assert(!f.advance(10));
        f.game.assembling = false;
        assert(!f.advance(100));
        if (op != Op::Parts) {
            assert(f.game.removes == 2 && f.game.assembling);
            f.game.assembling = false;
            assert(!f.advance());
        }
        assert(f.advance(150)->second == Result::Applied && f.worker.canRestore());
        assert(f.game.look.cosmetics == (op == Op::Parts ? Kits{Picked, Manual} : Kits{Picked}));
        assert(!f.start(f.command(2, Op::Restore)));
        f.expect(Result::Restored);
        assert(f.game.look == original && f.game.applies == 2 && f.game.releases == 4);
    }
    std::puts("Separate wardrobe assembly per surplus layer, all three operations and restore passed.");
    {
        Fixture f;
        auto cmd = f.command();
        cmd.expires = f.clock + 10;
        f.game.partial = f.game.reject = true;
        assert(!f.start(cmd) && !f.advance());
        f.game.reject = false;
        assert(f.advance(3500)->second == Result::Unconfirmed);
        assert(f.game.applies == 1 && !f.game.removes && !f.worker.canRestore());
    }
    const Kits no48{{0x17401627u,0xA9B16C2Eu},{0xA91A1D63u,0xD45CC3CEu}};
    const Kits no19{{0x0C88E1B8u,0xD45CC3CEu},{0x17401627u,0xA9B16C2Eu},
                    {0xDC1FC815u,0x0242A48Fu},{0xF0ABA826u,0x637BC818u}};
    for (const auto& initial : {no48, Kits{}}) {
        Fixture f;
        f.game.look.cosmetics = initial;
        f.game.requested = no19;
        assert(!f.start(f.command()) && !f.advance());
        f.game.assembling = true;
        assert(!f.advance(300));
        f.game.assembling = false;
        f.game.look.hair++;
        assert(!f.advance(100) && !f.worker.canRestore());
        const auto count = f.game.snapshots;
        for (unsigned i = 0; i < 100; ++i) assert(!f.advance());
        assert(f.game.snapshots == count && f.game.applies == 1 && !f.game.removes);
        f.game.look.hair--;
        assert(!f.advance(25));
        assert(f.advance(150)->second == Result::Applied && f.worker.canRestore());
        assert(f.game.trace.samples == 3 && f.game.trace.unavailable == 1 && f.game.trace.drift == 1);
        f.game.requested = {{0x1B3FCBDDu,0xD45CC3CEu}};
        assert(!f.start(f.command(2)));
        f.expect(Result::Applied);
        ++f.game.look.clothes;
        assert(!f.start(f.command(3, Op::Restore)));
        f.expect(Result::Restored);
        assert(!f.worker.canRestore() && f.game.look.cosmetics == initial && f.game.look.clothes == Look{}.clothes + 1);
    }
    for (unsigned i = 0; i < 4; ++i) {
        Fixture f;
        f.game.requested = no19;
        f.game.changedClothing = true;
        assert(!f.start(f.command()) && !f.advance() && !f.advance());
        if (i == 0 || i == 1) {
            f.game.look.cosmetics = i ? Kits{} : no48;
            assert(f.advance(150)->second == Result::External);
        } else if (i == 2) {
            f.player = {2};
            assert(f.advance(150)->second == Result::TargetChanged);
        } else {
            assert(f.advance(150, false)->second == Result::Unconfirmed);
        }
        assert(!f.worker.canRestore() && f.game.applies == 1 && f.game.removes == 0);
    }
    {
        Fixture f;
        f.game.partial = f.game.changedClothing = true;
        assert(!f.start(f.command()) && !f.advance());
        assert(!f.advance(200) && !f.advance(200) && !f.advance(200));
        assert(f.advance(3000)->second == Result::Unconfirmed);
        assert(!f.worker.canRestore() && f.game.applies == 1 && f.game.removes == 0);
    }
    {
        Fixture f;
        f.game.changedClothing = true;
        assert(!f.start(f.command()) && !f.advance() && !f.advance());
        assert(!f.advance(200));
        f.game.look.hair++;
        assert(!f.advance(200) && !f.advance(200));
        assert(f.advance(200)->second == Result::Unconfirmed && f.worker.canRestore());
        f.game.look.cosmetics.clear();
        assert(f.start(f.command(2, Op::Restore))->second == Result::External);
        assert(f.game.applies == 1 && !f.worker.canRestore());
    }
    std::puts("Reassembly, #48 and bare baselines, changed wardrobe, partial readback, takeover and throttling passed.");
}

void capturedTests() {
    constexpr uint64_t A = 0x8877665544332211ull, B = 0x1111222233334444ull;
    constexpr Layer blush{20, Blush, A}, lip{30, Lipstick, A}, liner{40, EyeLiner, B};
    {
        Fixture f;
        auto malformed = f.capture({blush, lip});
        malformed.item = 7;
        assert(f.start(malformed)->second == Result::Invalid);
        assert(f.start(f.capture({}, 2))->second == Result::Invalid);
        assert(f.start(f.capture({{42, 0x378ad10c, A}}, 3))->second == Result::Invalid);
        assert(f.start(f.capture({{0, Blush, A}}, 4))->second == Result::Invalid);
        assert(f.start(f.capture({blush, {50, Blush, A}}, 5))->second == Result::Invalid);
        assert(f.start(f.capture({blush, {20, Lipstick, B}}, 6))->second == Result::Invalid);
        malformed.item = 1; malformed.nonce = 7;
        assert(f.start(malformed)->second == Result::Invalid);
        assert(f.start(f.capture({{99, Blush, 0}}, 8))->second == Result::LayerUnavailable);
        f.game.categories[30] = 0x864b03ae;
        assert(f.start(f.capture({blush, lip}, 9))->second == Result::LayerUnavailable);
        assert(f.start(f.capture({{UINT32_MAX,Blush,A}},10))->second == Result::Invalid);
        assert(f.start(f.capture({{30,Lipstick,UINT64_MAX}},11))->second == Result::Invalid);
        assert(!f.game.streamed && !f.game.applies && !f.bridge.enters && !f.game.releases);
    }
    {
        Fixture f;
        const auto original = f.game.look;
        f.game.categories = {{20,Blush},{30,Lipstick},{40,EyeLiner},{50,EyeShadow},
                             {60,MakeupBrows},{70,MakeupLashes}};
        auto all = f.capture({blush,lip,liner,{50,EyeShadow,A},{60,MakeupBrows,A},{70,MakeupLashes,B}});
        assert(!f.start(all));
        f.expect(Result::Applied);
        assert(f.game.look.cosmetics.size() == 6 && f.game.look.sameNonMakeup(original));
        assert(f.start(all)->second == Result::Duplicate);
        assert(!f.start(f.capture({lip}, 2)));
        f.expect(Result::Applied);
        assert(f.game.look.cosmetics == Kits{Manual});
        assert(!f.start(f.capture({blush}, 3, Op::Parts)));
        f.expect(Result::Applied);
        assert(f.game.look.cosmetics == (Kits{Picked,Manual}));
        assert(!f.start(f.capture({blush,lip}, 4)));
        f.expect(Result::Already);
        assert(f.game.applies == 3);
        assert(!f.start(f.command(5)));
        f.expect(Result::Applied);
        assert(!f.start(f.command(6, Op::Restore)));
        f.expect(Result::Restored);
        assert(f.game.look == original && !f.worker.canRestore() && f.game.collections.empty());
        assert(!f.game.streamed && f.bridge.enters == 5 && f.bridge.leaves == 1);
    }
    {
        Fixture f;
        assert(!f.start(f.capture({blush,lip,liner})));
        assert(f.game.streamed == 2 && !f.game.applies && f.game.collections.empty());
        f.game.resources[A] = true;
        assert(!f.advance(100) && !f.game.applies);
        f.game.resources[B] = true;
        f.game.categories = {{20,Blush},{30,Lipstick},{40,EyeLiner}};
        assert(!f.advance() && f.game.collections.size() == 2);
        f.expect(Result::Applied);
        assert(!f.game.freed);
        assert(!f.start(f.capture({lip},2)));
        f.expect(Result::Applied);
        assert(f.game.freed == 1 && f.game.resources.contains(A));
        assert(!f.start(f.command(3, Op::Restore)));
        f.expect(Result::Restored);
        assert(f.game.resources.empty() && f.game.freed == 2 && f.game.look == Look{});
    }
    {
        Fixture f;
        f.game.rejectedModel = B;
        assert(f.start(f.capture({blush,liner}))->second == Result::DonorUnavailable);
        assert(f.game.streamed == 1 && f.game.freed == 1);
        assert(!f.start(f.capture({blush},2)));
        assert(f.advance(6500)->second == Result::DonorUnavailable);
        assert(f.game.freed == 2 && !f.game.applies && !f.bridge.enters);
        assert(!f.start(f.capture({blush},3)));
        f.game.resources[A] = true;
        f.game.categories[20] = 0x378ad10c;
        assert(f.advance()->second == Result::LayerUnavailable);
        assert(f.game.freed == 3 && f.game.collections.empty() && f.game.look == Look{});
    }
    {
        Fixture f;
        auto expired = f.capture({blush});
        expired.expires = f.clock + 10;
        assert(!f.start(expired));
        assert(f.advance(10)->second == Result::Expired && f.game.freed == 1);
        assert(!f.start(f.capture({blush},2)));
        f.player = {2};
        assert(f.advance()->second == Result::TargetChanged && f.game.freed == 2);
        assert(!f.start(f.capture({blush},3)));
        f.game.resources[A] = true;
        f.game.categories[20] = Blush;
        f.game.look.cosmetics = {Manual};
        assert(f.advance()->second == Result::External && f.game.freed == 3);
        assert(!f.start(f.capture({blush},4)));
        f.game.categories[20] = 0;
        assert(f.advance()->second == Result::LayerUnavailable);
        assert(f.game.look.cosmetics == Kits{Manual} && f.game.collections.empty() && !f.game.applies);
    }
    {
        Fixture f;
        assert(!f.start(f.capture({blush})));
        f.game.resources[A] = true;
        f.game.categories[20] = Blush;
        assert(!f.advance());
        f.expect(Result::Applied);
        f.game.look.cosmetics.clear();
        assert(!f.advance(300));
        assert(f.game.freed == 1 && !f.worker.canRestore());
        assert(f.start(f.command(2,Op::Restore))->second == Result::External);
        assert(f.game.look.cosmetics.empty() && f.game.applies == 1 && !f.bridge.leaves);
    }
    {
        Fixture f;
        f.apply();
        f.game.look.cosmetics = {Manual};
        assert(f.start(f.capture({blush},2))->second == Result::External);
        assert(!f.worker.canRestore() && !f.game.streamed && f.game.applies == 1);
        assert(f.game.look.cosmetics == Kits{Manual});
    }
    {
        Fixture f;
        assert(!f.start(f.capture({blush,lip,liner})));
        f.game.resources[A] = f.game.resources[B] = true;
        f.game.categories = {{20,Blush},{30,Lipstick},{40,EyeLiner}};
        assert(!f.advance() && f.game.collections.size() == 2);
        assert(f.worker.stop(true)->second == Result::NotReady && !f.worker.busy());
        assert(f.game.freed == 2 && f.game.resources.empty() && f.game.collections.empty());
        assert(!f.game.applies && !f.bridge.enters && !f.worker.stop(true));
    }
    std::puts("Six-layer NPC previews, subsets, switching, streaming, revalidation, shutdown and takeover passed.");
}

void eligibilityTests() {
    GameClock timer;
    assert(!timer.advancing(100, true));
    assert(!timer.advancing(100, true));
    assert(timer.advancing(103, true));
    assert(!timer.advancing(107, false));
    assert(!timer.advancing(110, true));
    assert(timer.advancing(120, true));
    assert(!timer.advancing(1, true));
    timer.reset();
    assert(!timer.advancing(0xFFFFFFFF, true));
    assert(timer.advancing(1, true));
    Reason why{};
    alignas(16) uint8_t actor[0xA0]{}, model[0x70]{};
    const auto object = reinterpret_cast<uintptr_t>(actor);
    const auto meta = reinterpret_cast<uintptr_t>(model);
    const nn::Entity ref{45, 2};
    const uint32_t handle = 0x00460001u;
    assert(!Game::lucia({}, object, why) && why == Reason::NoPlayer);
    assert(!Game::lucia(ref, 0, why) && why == Reason::Object);
    std::memcpy(actor + 0x20, &meta, 8);
    assert(!Game::lucia(ref, object, why) && why == Reason::NotLucia);
    std::memcpy(model + 0x60, &Lucia, 8);
    assert(!Game::lucia(ref, object, why) && why == Reason::Wearer);
    std::memcpy(actor + 0x9C, &handle, 4);
    assert(Game::lucia(ref, object, why) && why == Reason::Ready);

    Fixture f;
    Eligibility<Look> gate;
    const auto id = f.worker.token();
    auto refresh = [&](Reason reason, uint64_t now) {
        return gate.refresh(f.game, f.player, id, now, reason, false);
    };
    auto cmd = f.command();
    assert(refresh(Reason::Paused, 100) == Reason::Paused && !gate.previous(id, 100));
    assert(!gate.wait(cmd, id, f.Session, 100, Reason::Paused));
    assert(refresh(Reason::Ready, 200) == Reason::Ready);
    assert(gate.previous(id, 200) && !gate.previous(id + 1, 200));
    assert(!gate.previous(id, 15201));
    assert(refresh(Reason::Paused, 500) == Reason::Paused);
    assert(gate.wait(cmd, id, f.Session, 500, Reason::Paused));
    assert(!gate.wait(cmd, id + 1, f.Session, 500, Reason::Paused));
    assert(!gate.wait(cmd, id, f.Session + 1, 500, Reason::Paused));
    assert(!gate.wait(cmd, id, f.Session, cmd.expires, Reason::Paused));
    assert(!gate.wait(cmd, id, f.Session, 500, Reason::Switching));
    f.game.look.cosmetics = {Manual};
    assert(f.start(cmd, gate.previous(id, 550))->second == Result::External && !f.game.applies);
    assert(refresh(Reason::Paused, 800) == Reason::Wardrobe && !gate.previous(id, 800));
    assert(refresh(Reason::Paused, 900) == Reason::Paused && !gate.previous(id, 900));
    assert(refresh(Reason::Ready, 1000) == Reason::Ready && gate.previous(id, 1000));
    assert(refresh(Reason::Camera, 1010) == Reason::Camera && !gate.previous(id, 1010));
    assert(!gate.wait(cmd, id, f.Session, 1010, Reason::Paused));
    assert(refresh(Reason::Ready, 1100) == Reason::Ready);
    ++f.game.look.hair;
    assert(refresh(Reason::Paused, 1400) == Reason::Wardrobe && !gate.previous(id, 1400));
    assert(refresh(Reason::Ready, 1500) == Reason::Ready);
    assert(refresh(Reason::Paused, 1900) == Reason::Paused);
    f.clock = 1910;
    assert(!f.start(f.command(2), gate.previous(id, f.clock)));
    f.expect(Result::Applied);
    assert(f.game.applies == 1 && f.game.look.hair == 13);
    std::puts("Eligibility, timer wrap, player identity, queue lifetime, rejection and unchanged resume passed.");
}

void channelTests() {
    Channel server;
    assert(server.open());
    wchar_t name[64]{};
    std::swprintf(name, std::size(name), L"Local\\NuanNuanLiveMakeupV2_%lu", static_cast<unsigned long>(GetCurrentProcessId()));
    const HANDLE client = OpenFileMappingW(FILE_MAP_WRITE, FALSE, name);
    assert(client);
    auto* wire = static_cast<Wire*>(MapViewOfFile(client, FILE_MAP_WRITE, 0, 0, sizeof(Wire)));
    assert(wire && wire->magic == Magic && wire->pid == GetCurrentProcessId() && wire->session == server.session());
    assert(wire->version == 2);
    server.status(1, 42, true, 1000, Reason::Paused);
    assert(wire->heartbeat == 1000 && wire->target == 42 && wire->canRestore == 1 && wire->reserved == 10);
    wire->operation = static_cast<uint32_t>(Op::Apply);
    wire->nonce = 1234;
    wire->requestSession = wire->session;
    wire->requestTarget = wire->target;
    wire->expires = 2000;
    wire->item = 9876;
    store(wire->state, static_cast<int32_t>(State::Canceled));
    assert(!server.take());
    store(wire->state, static_cast<int32_t>(State::Submitted));
    auto command = server.take();
    assert(command && command->nonce == wire->nonce && !server.take());
    server.status(1, 83, false, 1010);
    assert(wire->reserved == 0);
    server.answer(*command, Result::TargetChanged);
    assert(wire->state == static_cast<int32_t>(State::Response) && wire->result == 5 &&
           wire->target == 83 && wire->responseTarget == 42 && wire->responseNonce == 1234 &&
           wire->responseItem == 9876 && wire->responseOperation == wire->operation &&
           wire->responseSession == wire->session);
    wire->operation = static_cast<uint32_t>(Op::Parts);
    wire->item = 1;
    wire->layers[0] = {20,Blush,0xFFEEDDCCBBAA9988ull};
    const auto submitted = wire->layers;
    store(wire->state, static_cast<int32_t>(State::Submitted));
    command = server.take();
    wire->layers[0].key++;
    assert(command && command->captured() && command->layers == submitted);
    server.answer(*command, Result::Applied);
    assert(wire->responseLayers == submitted && wire->responseOperation == 4 && wire->responseItem == 1);
    server.close();
    assert(wire->heartbeat == 0 && wire->ready == 0 && wire->target == 0);
    UnmapViewOfFile(wire);
    CloseHandle(client);
}

struct StoryFixture {
    FakeGame<makeup::Ped, Snapshot> game;
    FakeBridge<makeup::Ped> bridge;
    MakeupSession<decltype(game), decltype(bridge)> session{game, bridge};
    StoryFixture() {
        const uintptr_t meta = reinterpret_cast<uintptr_t>(nn::model);
        const uint32_t handle = 0x00460001u;
        std::memcpy(nn::actor + 0x20, &meta, 8);
        std::memcpy(nn::model + 0x60, &Lucia, 8);
        std::memcpy(nn::actor + 0x9c, &handle, 4);
        game.look.clothing = {1010, 1020};
        game.look.cosmetics = {Original};
        game.categories = {{10,Blush}, {20,Blush}, {30,Lipstick}, {40,EyeLiner}, {999,0xdead}};
        nn::allowed = true;
    }
    void tick(uint64_t now, bool advance = true) {
        bridge.clock = now;
        if (advance) ++nn::clockTick;
        constexpr auto source = 0x95460BFDB3907738ull;
        if (auto it = game.resources.find(source); it != game.resources.end()) {
            it->second = true;
            game.categories[50] = EyeShadow;
            game.categories[60] = MakeupBrows;
            game.categories[70] = MakeupLashes;
        } else {
            for (auto id : {50,60,70}) game.categories.erase(id);
        }
        session.tick(now);
    }
    void revoke() {
        nn::allowed = false;
        session.reset();
        nn::allowed = true;
    }
};

void rowTests() {
    alignas(16) uint8_t list[0x290]{}, block[0x78]{}, def[0x58]{}, kit[0x10]{};
    auto put = [](uint8_t* data, size_t offset, auto value) {
        std::memcpy(data + offset, &value, sizeof value);
    };
    put(list, 0x98, 1u);
    put(list, 0xa0, block);
    put(block, 0, def);
    put(block, 8, kit);
    put(def, 0x3c, KitRef);
    put(def, 0x50, Original.key);
    put(def, 0x54, Original.category);
    put(kit, 0, Original.key);
    put(kit, 8, KitRef);
    const auto address = reinterpret_cast<uintptr_t>(list);
    WardrobeRows first{}, check{};
    Snapshot found{};
    assert(first.sample(address) && first.classify(found) && found.cosmetics == Kits{Original});
    assert(check.sample(address) && check == first);
    put(kit, 8, 0u);
    assert(check.sample(address) && check != first && !check.classify(found));
    put(list, 0x288, uint8_t{1});
    assert(!check.sample(address));
    put(list, 0x288, uint8_t{0});
    put(list, 0x98, 129u);
    assert(!check.sample(address));
    put(list, 0x98, 1u);
    put(list, 0x1fc, 257u);
    assert(!check.sample(address));
    std::puts("Bounded wardrobe rows, busy marker, mirrored variants and changed samples passed.");
}

void sessionTests() {
    StoryFixture world;
    uint64_t now = 10000;
    world.tick(now);
    wchar_t name[96]{};
    std::swprintf(name, std::size(name), L"Local\\NuanNuanLiveMakeupV2_%lu", GetCurrentProcessId());
    auto map = OpenFileMappingW(FILE_MAP_WRITE, FALSE, name);
    assert(map);
    auto* wire = static_cast<Wire*>(MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, sizeof(Wire)));
    assert(wire && wire->session && !wire->target && !nn::calls);
    std::swprintf(name, std::size(name), L"Local\\NuanNuanLiveMakeupV2Writer_%lu", GetCurrentProcessId());
    const auto writer = CreateMutexW(nullptr, FALSE, name);
    assert(writer);
    auto step = [&](bool advance = true, uint64_t ms = 600) {
        // The sender holds the mutex on the test thread, just as in the workbench.
        std::thread callback([&] { world.tick(now += ms, advance); });
        callback.join();
    };
    auto submit = [&](uint64_t nonce) {
        assert(wire->target);
        wire->operation = static_cast<uint32_t>(Op::Apply);
        wire->nonce = nonce;
        wire->requestSession = wire->session;
        wire->requestTarget = wire->target;
        wire->expires = now + 15000;
        wire->item = NativeLooks[0].item;
        store(wire->state, static_cast<int32_t>(State::Submitted));
    };
    auto answer = [&](Result result) {
        assert(wire->state == static_cast<int32_t>(State::Response));
        assert(wire->responseNonce == wire->nonce && wire->result == static_cast<int32_t>(result));
        assert(!world.game.applies && !world.bridge.enters);
    };
    step();
    assert(wire->target && wire->reserved == static_cast<int32_t>(Reason::Paused));
    step();
    assert(wire->target && wire->reserved == static_cast<int32_t>(Reason::Ready));
    submit(1); // the mutex exists but is not held
    step();
    answer(Result::BridgeUnavailable);
    step(); step();
    assert(WaitForSingleObject(writer, 0) == WAIT_OBJECT_0);
    submit(10);
    world.bridge.active = false;
    wire->expires = UINT64_MAX;
    step();
    answer(Result::Expired);
    world.bridge.active = true;
    step(); step();
    submit(11);
    step();
    ++wire->item; // mutate the mapped request after acceptance
    step();
    answer(Result::BridgeUnavailable);
    assert(wire->responseItem == NativeLooks[0].item);
    step(); step();
    submit(2);
    step(); step(false);
    assert(wire->state == static_cast<int32_t>(State::Accepted) && world.game.collections.empty());
    step();
    assert(world.game.collections.size() == 2);
    assert(ReleaseMutex(writer));
    step();
    answer(Result::BridgeUnavailable);
    assert(world.game.collections.empty() && world.game.releases == 2);
    step(); step();
    assert(WaitForSingleObject(writer, 0) == WAIT_OBJECT_0);
    submit(3);
    step();
    ++nn::identity;
    step();
    answer(Result::TargetChanged);
    submit(4);
    world.bridge.active = false;
    step();
    now = wire->expires;
    step();
    answer(Result::Expired);
    world.bridge.active = true;
    step(); step();
    const auto oldSession = wire->session;
    submit(5);
    step(); step();
    assert(world.game.collections.size() == 2);
    nn::local = false;
    step();
    assert(!wire->session && !wire->heartbeat && !wire->target && !nn::allowed);
    assert(!world.game.applies && world.game.releases == 2);
    nn::allowed = nn::local = true;
    step(); step();
    assert(oldSession && wire->session && wire->session != oldSession);
    submit(6);
    wire->requestSession = oldSession;
    step();
    answer(Result::Expired);
    for (auto* flag : {&nn::switching, &nn::loading, &nn::dead, &nn::playing, &nn::fadedIn}) {
        step(); step();
        submit(wire->nonce + 1);
        *flag = !*flag;
        step();
        answer(Result::NotReady);
        *flag = !*flag;
    }
    // A single eligible story callback can see an intervening switch even
    // if both the ref and the wardrobe are unchanged by the next callback.
    uint64_t nonce = 100;
    for (auto* flag : {&nn::switching, &nn::loading, &nn::dead, &nn::playing, &nn::fadedIn, &world.game.camera}) {
        for (bool alreadyQueued : {true, false}) {
            step(); step();
            world.bridge.active = false;
            submit(++nonce);
            if (alreadyQueued) {
                step();
                assert(wire->state == static_cast<int32_t>(State::Accepted));
            }
            *flag = !*flag;
            step(false, 16);
            *flag = !*flag;
            world.bridge.active = true;
            for (int i = 0; i < 5; ++i) step();
            if (world.game.applies || world.bridge.enters) {
                std::fprintf(stderr, "Stale background request resumed: nonce=%llu, writes=%u, enters=%u\n",
                             static_cast<unsigned long long>(nonce), world.game.applies, world.bridge.enters);
                std::exit(1);
            }
            answer(Result::NotReady);
        }
    }
    submit(nonce);
    step(); step();
    answer(Result::Duplicate);
    std::puts("Background queue: transient switch, fade, loading, death, lost play and camera before/after acceptance rejected within one 16ms callback. No resume or replay.");
    assert(ReleaseMutex(writer));
    CloseHandle(writer);
    UnmapViewOfFile(wire);
    CloseHandle(map);
    std::puts("Win32 session, sender ownership, pause, disconnect, identity, reset, replay and story gates passed.");
}

// Test-only stdin control for the workbench cross-process checks. Sleeps are
// outside the shipping callback. Time and the V2 mapping use the real Win32 ABI.
int peer() {
    StoryFixture world;
    world.tick(GetTickCount64());
    std::puts("READY");
    std::fflush(stdout);
    char op[64]{};
    while (std::fgets(op, sizeof op, stdin)) {
        op[std::strcspn(op, "\r\n")] = 0;
        const std::string cmd(op);
        if (cmd == "run") {
            const auto until = GetTickCount64() + 1100;
            do {
                Sleep(16);
                world.tick(GetTickCount64());
            } while (GetTickCount64() < until);
        } else if (cmd == "step") {
            Sleep(260);
            world.tick(GetTickCount64());
        } else if (cmd == "pause") world.bridge.active = false;
        else if (cmd == "resume") world.bridge.active = true;
        else if (cmd == "reset") world.revoke();
        else if (cmd == "manual") world.game.look.cosmetics = {{90, Lipstick}};
        else if (cmd == "swap") ++nn::identity;
        else if (cmd != "stop") return 2;
        std::printf("OK %u %zu %u", world.game.applies, world.game.look.cosmetics.size(), world.game.freed);
        for (auto kit : world.game.look.cosmetics) std::printf(" %u", kit.key);
        std::puts("");
        std::fflush(stdout);
        if (cmd == "stop") break;
    }
    return 0;
}

void catalogTests(const char* path) {
    std::ifstream file(path);
    std::set<unsigned> ids;
    unsigned number{}, count{}, id{};
    std::string rest;
    while (file >> std::dec >> number >> std::hex >> id) {
        ++count;
        assert(number == count && ids.insert(id).second);
        std::getline(file, rest);
    }
    assert(file.eof() && ids.size() == std::size(NativeLooks));
    for (const auto& look : NativeLooks) assert(ids.contains(look.item));
    std::puts("All 69 UI catalogue IDs match the native kit list.");
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--peer")) return peer();
    assert(argc == 1 || argc == 2);
    if (argc == 2) catalogTests(argv[1]);
    channelTests();
    nativeTests();
    eligibilityTests();
    transactionTests();
    recoveryTests();
    capturedTests();
    rowTests();
    sessionTests();
    std::puts("NuanNuanLiveMakeup channel and offline wardrobe transactions passed.");
}
