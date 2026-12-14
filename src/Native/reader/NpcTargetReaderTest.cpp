#undef NDEBUG
#include "NpcTargetReader.cpp"

#include <cassert>
#include "fixture.hpp"

namespace {

constexpr shvi_entity_ref Player{1, 99}, NpcA{2, 91}, NpcB{3, 92}, Animal{4, 93}, Car{5, 94}, FarNpc{6, 95};
constexpr uint64_t Model = 0xFEDCBA9887654321ULL;
const char* names[] = {
    "GET_PLAYER_INDEX", "PLAYER_PED_ID", "GET_PLAYER_INTERACTION_TARGET_ENTITY", "GET_PLAYER_TARGET_ENTITY",
    "GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", "DOES_ENTITY_EXIST", "IS_ENTITY_A_PED", "IS_PED_A_PLAYER",
    "IS_PED_HUMAN", "GET_ENTITY_MODEL", "GET_ENTITY_COORDS", "UI_DRAW_TEXT", "_0xC876053467457493"
};
std::vector<uint64_t> arguments;
uint64_t current{}, result[16]{};
bool playerLookupFails = false;
unsigned appearancesLogged{};
unsigned outfitReads{};
unsigned nativeCalls{};
shvi_entity_ref interaction = NpcA, aim = NpcB, freeAim = NpcB;

int namedOnly(uint64_t hash) {
    for (const auto* name : names) {
        if (shvi_engine_hash(name) == hash) return 1;
    }
    return 0;
}

void beginMock(uint64_t hash) {
    ++nativeCalls;
    assert(namedOnly(hash));
    current = hash;
    arguments.clear();
    std::fill(std::begin(result), std::end(result), 0);
}

void pushMock(uint64_t arg) { arguments.push_back(arg); }

bool is(const char* name) { return current == shvi_engine_hash(name); }

void returnRef(shvi_entity_ref ref, size_t slots) {
    assert(arguments.size() == slots && arguments[0] == 0);
    auto* out = reinterpret_cast<shvi_entity_ref*>(arguments[1]);
    assert(reinterpret_cast<uintptr_t>(out) % 16 == 0);
    if (slots == 4) assert(arguments[2] == 0 && arguments[3] == 0);
    *out = ref;
    result[0] = !isEmpty(ref);
}

uint64_t* callMock() {
    if (is("PLAYER_PED_ID")) {
        result[0] = Player.lo;
        result[1] = Player.hi;
    } else if (is("GET_PLAYER_INDEX")) {
        assert(arguments.empty());
    } else if (is("GET_PLAYER_INTERACTION_TARGET_ENTITY")) {
        returnRef(interaction, 4);
    } else if (is("GET_PLAYER_TARGET_ENTITY")) {
        returnRef(aim, 2);
    } else if (is("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT")) {
        returnRef(freeAim, 2);
    } else {
        assert(arguments.size() >= 2);
        const shvi_entity_ref ped{arguments[0], arguments[1]};
        if (is("DOES_ENTITY_EXIST")) result[0] = !isEmpty(ped);
        else if (is("IS_ENTITY_A_PED")) result[0] = !sameEntity(ped, Car);
        else if (is("IS_PED_A_PLAYER")) {
            if (playerLookupFails) return nullptr;
            result[0] = sameEntity(ped, Player);
        } else if (is("IS_PED_HUMAN")) result[0] = !sameEntity(ped, Animal);
        else if (is("GET_ENTITY_MODEL")) result[0] = Model;
        else if (is("_0xC876053467457493")) { ++outfitReads; result[0] = 0xA1B2C3D4; }
        else if (is("GET_ENTITY_COORDS")) {
            assert(arguments.size() == 3 && arguments[2] == 1);
            float x = 100.0f;
            if (sameEntity(ped, NpcA)) x += 6.0f;
            if (sameEntity(ped, NpcB)) x += 5.0f;
            if (sameEntity(ped, FarNpc)) x += 32.0f;
            result[0] = shvi_f2u(x) | (shvi_f2u(100.0f) << 32);
            result[1] = shvi_f2u(100.0f);
        }
    }
    return result;
}

int mockPool(uint32_t kind, shvi_entity_ref* output, int maxCount) {
    assert(kind == SHVI_ENTITY_PED && maxCount >= 8);
    const shvi_entity_ref refs[] = {Player, NpcA, NpcB, Animal, Car, FarNpc, NpcA, {}};
    std::copy(std::begin(refs), std::end(refs), output);
    return static_cast<int>(std::size(refs));
}

uint32_t mockBuild() { return SupportedBuild; }

void mockLog(const char* line) {
    if (std::string_view(line).starts_with("NpcTargetReader: live appearance ")) ++appearancesLogged;
}

void checkTargeting(const NativeIds& ids) {
    assert(ids.interaction == shvi_engine_hash("GET_PLAYER_INTERACTION_TARGET_ENTITY"));
    auto target = readTarget(ids);
    assert(target.source == Source::InteractionLock && sameEntity(target.entity, NpcA) && target.model == Model);
    interaction = Car;
    target = readTarget(ids);
    assert(target.source == Source::AimLock && sameEntity(target.entity, NpcB));
    aim = Animal;
    target = readTarget(ids);
    assert(target.source == Source::FreeAim && sameEntity(target.entity, NpcB));
    freeAim = Player;
    assert(!readTarget(ids).model);
    interaction = NpcA;
    playerLookupFails = true;
    assert(!readTarget(ids).model);
    playerLookupFails = false;

    StableTarget stable;
    const auto candidate = readTarget(ids);
    assert(!stable.update(candidate, 100) && !stable.update(candidate, 249));
    assert(stable.update(candidate, 250));
    assert(!stable.update({}, 251));
}

void checkChord(const NativeIds& ids) {
    CaptureChord chord{};
    StableTarget stable{};
    MakeupLock lock{};
    const auto blocked = [&](bool focused, bool right, bool modifier, uint64_t now) {
        const auto before = nativeCalls;
        const auto target = chord.sample(ids, focused, right, modifier);
        assert(!chord.active && !target.model && before == nativeCalls);
        assert(!stable.update(target, now));
        lock.update(chord.active, {}, 0, now);
    };
    blocked(true, false, false, 0);
    for (unsigned i = 1; i <= 25; ++i) blocked(true, true, false, i * 40);
    blocked(true, true, true, 1040);
    blocked(true, false, true, 1080);
    const auto target = chord.sample(ids, true, true, true);
    assert(chord.active && target.model == Model && !stable.update(target, 1120));
    assert(!stable.update(chord.sample(ids, true, true, true), 1269));
    assert(stable.update(chord.sample(ids, true, true, true), 1280));
    lock.update(chord.active, target, 7, 1280);
    blocked(true, true, false, 1320);
    blocked(true, true, true, 1360);
    blocked(true, false, false, 1400);
    blocked(true, true, false, 6280);
    assert(lock.id == 7 && lock.lastSeen == 1280);
    blocked(true, true, false, 6281);
    assert(!lock.id && !lock.target.model);
    blocked(true, false, true, 6320);
    assert(chord.sample(ids, true, true, true).model == Model);
    blocked(false, true, true, 6400);
    blocked(true, true, true, 6440);
    blocked(true, false, true, 6480);
    assert(chord.sample(ids, true, true, true).model == Model);
    blocked(true, false, true, 6560);
    assert(chord.sample(ids, true, true, true).model == Model);
    std::puts("Chord fixture passed: right only zero natives, Z first, release either, focus loss, stable lock, 5s manual grace.");
}

void checkSnapshots(const NativeIds& ids) {
    SessionIds unique;
    NearbyScan nearby;
    nearby.begin(ids, DefaultRadius);
    assert(nearby.busy());
    nearby.step(ids);
    assert(!nearby.busy());
    const auto json = nearby.finish(unique, 100, "fixture");
    assert(nearby.published.size() == 2);
    const auto& first = nearby.published[0];
    const auto& second = nearby.published[1];
    assert(first.model == second.model && first.id != second.id && first.distance == 5.0f && second.distance == 6.0f);
    assert(sameEntity(first.entity, NpcB) && sameEntity(second.entity, NpcA));
    assert(json.find("0xFEDCBA9887654321") != std::string::npos && json.find("appearance_items") == std::string::npos);
    assert(unique.forNpc(first.entity, first.model, 150) == first.id);

    const auto firstTarget = Target{first.entity, first.model, Source::FreeAim};
    const auto secondTarget = Target{second.entity, second.model, Source::InteractionLock};
    const auto firstCapture = captureTarget(firstTarget, first.id, first.distance, "fixture");
    const auto secondCapture = captureTarget(secondTarget, second.id, second.distance, "fixture");
    const auto a = firstCapture.json(false, firstCapture.capturedAt);
    const auto b = secondCapture.json(false, secondCapture.capturedAt);
    assert(a.find("\"outfit_id\":\"0xA1B2C3D4\"") != std::string::npos);
    assert(a.find("\"appearance_status\":\"unavailable\"") != std::string::npos);
    assert(a.find("\"appearance_error\":\"") != std::string::npos);
    assert(a.find("\"appearance_parts_complete\":null") != std::string::npos);
    assert(a.find("\"appearance_items\":[]") != std::string::npos);
    assert(appearancesLogged == 1);
    assert(mergeHistory(a + '\n' + b + '\n', a) == b + '\n' + a + '\n');

    std::string history;
    for (uint64_t id = 1; id <= 80; ++id) {
        const auto capture = captureTarget(firstTarget, id, first.distance, "fixture");
        history = mergeHistory(history, capture.json(false, capture.capturedAt));
    }
    assert(std::count(history.begin(), history.end(), '\n') == HistoryLimit);

    std::array<std::string_view, 4> request;
    const std::string valid = "fixture\nNPC-000001\n0xFEDCBA9887654321\n34db21a07abb0123ed45678912345678\n";
    assert(parseRequest(valid, request));
    assert(request[0] == "fixture" && request[1] == "NPC-000001" && request[2] == "0xFEDCBA9887654321");
    assert(!parseRequest(valid + "extra\n", request));
    assert(!parseRequest("fixture\nNPC-000001\n0xFEDCBA9887654321\nnot-a-token\n", request));
    assert(parseRadius("1\n", 30) == 1 && parseRadius("100\r\n", 30) == 100);
    assert(parseRadius("0\n", 14) == 14 && parseRadius("101\n", 14) == 14);
    assert(parseRadius("15.5\n", 14) == 14 && parseRadius("\n", 14) == 14 && parseRadius("01\n", 14) == 14);
    nearby.begin(ids, 1);
    nearby.step(ids);
    const auto minimum = nearby.finish(unique, 200, "fixture");
    assert(nearby.published.empty() && minimum.find("\"radius_m\":1,") != std::string::npos);
}

void checkAppearanceJson() {
    NpcAppearance appearance{};
    appearance.count = 2;
    auto& kit = appearance.items[0];
    kit.kind = NPC_APPEARANCE_KIT;
    kit.kit = kit.item_id = 0x6D3B10EF;
    kit.state = 0x44E21C90;
    kit.category = 0x378AD10C;
    kit.state_known = true;
    auto& part = appearance.items[1];
    part.kind = NPC_APPEARANCE_PART;
    part.item_id = 0xF1234567;
    part.pack = 0xB3D1CCDE;
    part.state = 0xB3D1CCDE; // even nonzero data does not become a claimed state
    const uint8_t raw[12] = {0x67, 0x45, 0x23, 0xF1, 0xDE, 0xCC, 0xD1, 0xB3, 0x11, 0x04, 0xAA, 0xFF};
    std::copy(std::begin(raw), std::end(raw), std::begin(part.raw_key));
    part.key_known = true;
    const auto json = appearanceItemsJson(appearance);
    assert(json.find("\"item_id\":\"0x6D3B10EF\",\"kit\":\"0x6D3B10EF\",\"state\":\"0x44E21C90\",\"state_status\":\"known\",\"category\":\"0x378AD10C\"") != std::string::npos);
    assert(json.find("\"kind\":\"part\",\"item_id\":\"0xF1234567\",\"kit\":null,\"state\":null,\"state_status\":\"unverified\"") != std::string::npos);
    assert(json.find("\"pack\":\"0xB3D1CCDE\",\"raw_key\":\"0x674523F1DECCD1B31104AAFF\"") != std::string::npos);
}

void checkAppearanceRetry() {
    AppearanceRetry retry;
    retry.start(NPC_APPEARANCE_TITLE_UNVERIFIED, 0);
    assert(!retry.pending());
    retry.start(NPC_APPEARANCE_NO_COMPONENTS, 100);
    assert(retry.pending() && !retry.due(449) && retry.due(450));
    retry.advance(NPC_APPEARANCE_TARGET_CHANGED, 450);
    assert(retry.pending() && !retry.due(799) && retry.due(800));
    retry.advance(NPC_APPEARANCE_TARGET_UNAVAILABLE, 800);
    assert(!retry.pending() && !retry.due(5000));
    retry.start(NPC_APPEARANCE_OWNER_UNAVAILABLE, 2000);
    retry.advance(NPC_APPEARANCE_CAPTURED, 2350);
    assert(!retry.pending());
}

wardrobe_fixture::Fixture* mockWardrobe{};
shvi_entity_ref expectedRef{};
unsigned mockReads{}, dropAt{}, changeAt{};
void* lookupNpc(const shvi_entity_ref* ref) {
    assert(sameEntity(*ref, expectedRef));
    ++mockReads;
    if (mockReads == changeAt) wardrobe_fixture::put(mockWardrobe->kits[1], 8, uint32_t{0});
    if (mockReads == dropAt) return nullptr;
    return mockWardrobe->game_ped;
}

void checkMakeup(shvi_api& host, const NativeIds& ids) {
    using wardrobe_fixture::put;
    wardrobe_fixture::Fixture test;
    put(test.model, 0x60, Model);
    mockWardrobe = &test;
    host.entity_ptr = lookupNpc;
    const auto outfitsBefore = outfitReads;
    SessionIds unique;
    NearbyScan nearby;
    nearby.begin(ids, DefaultRadius);
    nearby.step(ids);
    auto now = GetTickCount64();
    store.session = timeUtc();
    nearby.finish(unique, now, store.session);
    MakeupLock lock{};
    const Target target{NpcA, Model, Source::InteractionLock};
    lock.update(true, target, 2, now);
    assert(nearby.finish(unique, now, store.session, lock).find("\"makeup_lock\":{\"npc_id\":\"NPC-000002\"") != std::string::npos);
    const std::string token = "123456789abcdef0123456789abcdef0";
    const std::string base = store.session + "\nNPC-000001\n0xFEDCBA9887654321\n" + token + "\n";
    const auto request = base + "nearby\n";
    MakeupRequest f{};
    assert(parseRequest(request, f));
    assert(!parseRequest(base, f) && !parseRequest(request + "extra\n", f));
    assert(parseRequest(request, f));
    auto expect = [&](const std::string& status, unsigned radius = 30) {
        mockReads = 0;
        const auto json = readMakeup(ids, nearby, lock, f, radius);
        assert(json.find("\"appearance_status\":\"" + status + "\"") != std::string::npos);
        assert(json.find(token) != std::string::npos && json.find("0xCC0BA891") == std::string::npos);
        for (const auto omitted : {"outfit", "raw_key", "pack", "part\"", "model_name", "distance_m"})
            assert(json.find(omitted) == std::string::npos);
        return json;
    };
    expectedRef = NpcB;
    // Deliberately unreadable non-makeup records must have no effect.
    put(test.block, 8, uintptr_t{1});
    put(test.owner, vodka_npc_appearance::PartArray, uintptr_t{1});
    expect("none");
    for (const auto category : makeup::categories) {
        test.kit(1, 0x1234ABCD, category, makeup::defaultState, makeup::defaultState);
        const auto json = expect("partial");
        assert(mockReads == 3 && json.find(outfitHex(category)) != std::string::npos &&
               json.find("0x1234ABCD") != std::string::npos);
    }
    dropAt = 3;
    expect("target_lost");
    dropAt = 0;
    changeAt = 2;
    expect("target_lost");
    changeAt = 0;
    expect("unavailable");
    test.kit(1, 123, makeup::categories[0], makeup::defaultState, makeup::defaultState);
    test.kit(0, 456, makeup::categories[0], makeup::defaultState, makeup::defaultState);
    expect("ambiguous");
    test.kit(0, 123, makeup::categories[0], makeup::defaultState, makeup::defaultState);
    const auto json = expect("partial");
    assert(json.find("\"kit\":") == json.rfind("\"kit\":"));
    test.kit(0, 321, makeup::categories[1], makeup::defaultState, 0u);
    assert(expect("partial").find("\"unverified_layers\":true") != std::string::npos);
    put(test.owner, vodka_npc_appearance::KitCount, uint32_t{6});
    put(test.owner, vodka_npc_appearance::KitBlocks + 8, reinterpret_cast<uintptr_t>(test.block + 3 * 0x28));
    for (size_t i = 0; i < 6; ++i)
        test.kit(i, 1000 + i, makeup::categories[i], makeup::defaultState, makeup::defaultState);
    const auto all = expect("captured");
    for (const auto category : makeup::categories) assert(all.find(outfitHex(category)) != std::string::npos);
    put(test.owner, vodka_npc_appearance::KitCount, uint32_t{2});
    expect("out_of_range", 4);
    f[0] = "old"; expect("expired");
    f[0] = store.session;
    f[2] = "0x0000000000000001"; expect("target_lost");
    f[2] = "0xFEDCBA9887654321";
    f[4] = "wrong"; expect("invalid");
    f[4] = "lock"; expect("target_lost");
    f[1] = "NPC-000002"; expectedRef = NpcA;
    lock.update(false, {}, 0, now + 4000); expect("partial");
    lock.update(false, {}, 0, now + 5001); expect("target_lost");
    lock.update(true, target, 2, now);
    lock.update(true, {}, 0, now + 100); expect("target_lost");
    std::wstring directory = L"reader-fixture-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(now);
    assert(CreateDirectoryW(directory.c_str(), nullptr));
    store.init(directory);
    expectedRef = NpcB;
    std::string processed, response;
    assert(writeFile(store.makeupRequestPath, request));
    assert(captureMakeup(ids, nearby, lock, processed));
    store.flush();
    assert(readFile(store.makeupResultPath, response) && response.find("\"partial\"") != std::string::npos);
    assert(!captureMakeup(ids, nearby, lock, processed));
    auto file = CreateFileW(store.makeupRequestPath.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    FILETIME old{0, 1};
    assert(file != INVALID_HANDLE_VALUE && SetFileTime(file, nullptr, nullptr, &old) && CloseHandle(file));
    processed.clear();
    assert(!captureMakeup(ids, nearby, lock, processed) && store.makeupPending.find("\"expired\"") != std::string::npos);
    assert(outfitsBefore == outfitReads && store.latest.empty() && store.historyPending.empty());
    assert(GetFileAttributesW(store.latestPath.c_str()) == INVALID_FILE_ATTRIBUTES);
    assert(GetFileAttributesW(store.historyPath.c_str()) == INVALID_FILE_ATTRIBUTES);
    assert(DeleteFileW(store.makeupRequestPath.c_str()) && DeleteFileW(store.makeupResultPath.c_str()));
    assert(RemoveDirectoryW(directory.c_str()));
    host.entity_ptr = nullptr;
    std::puts("Makeup fixture passed: 6 categories, strict live state, ignored face & parts, duplicate/conflict, exact entity/session, loss, TTL, blur, isolation.");
}
}  // namespace

int main() {
    shvi_api host{};
    host.size = sizeof(host);
    host.game_build = mockBuild;
    host.log = mockLog;
    host.native_exists = namedOnly;
    host.native_init = beginMock;
    host.native_push64 = pushMock;
    host.native_call = callMock;
    host.world_get_all = mockPool;
    api = &host;
    const auto ids = resolveNatives();
    checkTargeting(ids);
    checkChord(ids);
    checkSnapshots(ids);
    checkAppearanceJson();
    checkAppearanceRetry();
    checkMakeup(host, ids);
    std::puts("Offline SDK fixture passed: targeting, range, history, requests, failure diagnostics and truthful appearance JSON.");
}
