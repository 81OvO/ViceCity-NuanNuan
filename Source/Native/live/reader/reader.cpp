// Fixed-build story callback. All game access happens on the host's validated
// script tick. No worker thread, input hook, wait or plugin entry point.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "../story.hpp"
#include <bit>
#include <memory>
#include <unordered_set>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "npc_appearance_repair.h"
#include "npc_makeup.h"
#include "npc_models.h"

namespace {

using nn::Entity;
constexpr uint64_t PollMs = 40;
constexpr uint64_t StableMs = 150;
constexpr uint64_t AppearanceRetryMs = 350;
constexpr uint64_t HeartbeatMs = 1000;
constexpr uint64_t NearbyRefreshMs = 1000;
constexpr uint64_t RefRetentionMs = 120000;
constexpr unsigned DefaultRadius = 30;
constexpr unsigned MinRadius = 1;
constexpr unsigned MaxRadius = 100;
constexpr int ScanBatch = 12;
constexpr size_t NearbyLimit = 32;
constexpr size_t HistoryLimit = 64;
constexpr DWORD MaximumFileSize = 2 * 1024 * 1024;
constexpr std::string_view JsonPrefix = "{\"schema_version\":1,\"live\":";
constexpr std::string_view IdentityMarker = ",\"session_id\":";
constexpr std::string_view IdentityEnd = ",\"distance_m\":";

enum class Source { None, InteractionLock, AimLock, FreeAim, NearbyRequest };

const char* sourceName(Source source) {
    switch (source) {
    case Source::InteractionLock: return "interaction_lock";
    case Source::AimLock: return "aim_lock";
    case Source::FreeAim: return "free_aim";
    case Source::NearbyRequest: return "nearby_request";
    default: return "none";
    }
}

struct Target {
    Entity entity{};
    uint64_t model{};
    Source source{};
    uint32_t ecs{};

    bool samePerson(const Target& other) const {
        return entity.lo == other.entity.lo && entity.hi == other.entity.hi &&
               model == other.model && ecs == other.ecs;
    }

    bool operator==(const Target& other) const {
        return samePerson(other) && source == other.source;
    }
};

bool sameEntity(Entity a, Entity b) {
    return a.lo == b.lo && a.hi == b.hi;
}

bool isEmpty(Entity entity) {
    return !entity.lo;
}

enum Native : uint64_t {
    PlayerIndex = 0x26A8372BB81C7A4FULL,
    PlayerPed = 0x6471F11FF69D8A77ULL,
    Playing = 0x93551A734004CA67ULL,
    Switching = 0xAD6886E212DF34E0ULL,
    FadedIn = 0x0430B50DC8065BD9ULL,
    Loading = 0x6F9A64F38E2B40A7ULL,
    Dead = 0x18AFB44582A4E077ULL,
    Interaction = 0x3CD0DB1EC11E0857ULL,
    AimLock = 0x6637598F5199C222ULL,
    FreeAim = 0xF47CF152597E83EEULL,
    Exists = 0xD1F0E9882BD42914ULL,
    IsPed = 0xD225B15A307E896EULL,
    IsPlayer = 0x73934974EDACB3CBULL,
    IsHuman = 0x566D8862467FF9E2ULL,
    ModelKey = 0x6DEF2C9A2589560CULL,
    Coords = 0x6C660BB25792A0F9ULL,
    Outfit = 0xC876053467457493ULL
};

bool truth(const uint64_t* result) {
    return result && (result[0] & 0xFFU) != 0;
}

Entity localPlayer() {
    const auto* local = nn::call(PlayerPed);
    const Entity ref = local ? Entity{local[0], local[1]} : Entity{};
    return nn::localActor(ref) ? ref : Entity{};
}

bool ready(Entity local) {
    const auto negative = [](const uint64_t* value) { return value && !truth(value); };
    const auto* index = nn::call(PlayerIndex);
    return index && static_cast<uint32_t>(index[0]) == 0 &&
           negative(nn::call(Switching)) && truth(nn::call(FadedIn)) && negative(nn::call(Loading)) &&
           truth(nn::call(Playing, {0})) && truth(nn::call(IsPlayer, {local.lo, local.hi})) &&
           negative(nn::call(Dead, {local.lo, local.hi}));
}

Target identify(Entity ref, Entity local, Source source) {
    if (isEmpty(local) || isEmpty(ref) || sameEntity(ref, local)) return {};
    const auto args = {ref.lo, ref.hi};
    if (!truth(nn::call(Exists, args)) || !truth(nn::call(IsPed, args))) return {};
    const auto* player = nn::call(IsPlayer, args);
    if (!player || truth(player) || !truth(nn::call(IsHuman, args))) return {};
    // GET_ENTITY_MODEL returns the whole 64-bit cell. The generated SDK's
    // uint32_t return type would alias different archetypes.
    const auto* result = nn::call(ModelKey, args);
    const uint64_t model = result ? result[0] : 0;
    nuannuan_npc_appearance::PedIdentity ped{};
    if (!model || model == UINT64_MAX ||
        !nuannuan_npc_appearance::ped_identity(nn::entity(ref), model, ped)) return {};
    return {ref, model, source, ped.ecs};
}

bool current(const Target& target, Entity local) {
    return target.model && nn::valid() && sameEntity(local, localPlayer()) &&
           identify(target.entity, local, target.source) == target;
}

float asFloat(uint64_t bits) {
    return std::bit_cast<float>(static_cast<uint32_t>(bits));
}

struct Position {
    float x{}, y{}, z{};
};

bool getPosition(Entity entity, Position& position) {
    if (isEmpty(entity)) return false;
    const auto* result = nn::call(Coords, {entity.lo, entity.hi, 1});
    if (!result) return false;
    position = {asFloat(result[0]), asFloat(result[0] >> 32), asFloat(result[1])};
    return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z) &&
           (position.x != 0.0f || position.y != 0.0f || position.z != 0.0f);
}

float distanceBetween(Position a, Position b) {
    const auto x = a.x - b.x;
    const auto y = a.y - b.y;
    const auto z = a.z - b.z;
    return std::sqrt(x*x + y*y + z*z);
}

Target readTarget(Entity local) {
    if (isEmpty(local)) return {};
    const auto* index = nn::call(PlayerIndex);
    if (!index || static_cast<uint32_t>(index[0]) != 0) return {};
    const auto player = static_cast<uint32_t>(index[0]);
    Entity chosen{};
    Source via{};
    for (const auto& [native, source] : std::array{
            std::pair{Interaction, Source::InteractionLock},
            std::pair{AimLock, Source::AimLock},
            std::pair{FreeAim, Source::FreeAim}}) {
        alignas(16) Entity target{};
        const auto address = reinterpret_cast<uintptr_t>(&target);
        const auto* found = source == Source::InteractionLock
            ? nn::call(native, {player, address, 0, 0})
            : nn::call(native, {player, address});
        if (!found) return {};
        if (!truth(found)) continue;
        if (isEmpty(target) || (!isEmpty(chosen) && !sameEntity(chosen, target))) return {};
        if (isEmpty(chosen)) { chosen = target; via = source; }
    }
    return identify(chosen, local, via);
}

struct CaptureChord {
    bool armed{}, active{};

    void sample(bool focused, bool right, bool modifier) {
        // A previous focused sample must have seen Z alone. Holding right
        // first, a simultaneous press, or refocusing during a hold cannot arm.
        active = focused && right && modifier && (active || armed);
        armed = focused && !right && modifier;
    }
};

struct SessionIds {
    struct Entry {
        Target target{};
        uint64_t id{}, seenAt{};
    };
    std::vector<Entry> entries;
    uint64_t nextId = 0;

    uint64_t forNpc(const Target& target, uint64_t now) {
        for (auto& entry : entries) {
            if (entry.target.samePerson(target) && now - entry.seenAt <= RefRetentionMs) {
                entry.seenAt = now;
                return entry.id;
            }
        }
        std::erase_if(entries, [now](const Entry& entry) { return now - entry.seenAt > RefRetentionMs; });
        if (entries.size() >= 1024) {
            const auto oldest = std::min_element(entries.begin(), entries.end(), [](const auto& left, const auto& right) {
                return left.seenAt < right.seenAt;
            });
            entries.erase(oldest);
        }
        const uint64_t id = ++nextId;
        entries.push_back({target, id, now});
        return id;
    }
};

struct StableTarget {
    Target pending;
    uint64_t since{};

    bool update(Target next, uint64_t now) {
        if (!(pending == next)) {
            pending = next;
            since = now;
        }
        return pending.model && now - since >= StableMs;
    }
};

uint64_t ticks(FILETIME t) {
    return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

std::string timeUtc(bool session = false) {
    SYSTEMTIME now{};
    if (session) {
        // Keep the original ISO millisecond format expected by the workbench.
        // A reset and restart in one clock tick must not reuse request IDs.
        static uint64_t previous{};
        FILETIME clock{};
        GetSystemTimeAsFileTime(&clock);
        previous = std::max(ticks(clock), previous + 10000);
        clock = {static_cast<DWORD>(previous), static_cast<DWORD>(previous >> 32)};
        FileTimeToSystemTime(&clock, &now);
    } else GetSystemTime(&now);
    char text[40];
    std::snprintf(text, sizeof(text), "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",
                  now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    return text;
}

std::string modelHex(uint64_t model) {
    char text[19];
    std::snprintf(text, sizeof(text), "0x%016llX", static_cast<unsigned long long>(model));
    return text;
}

std::string npcId(uint64_t id) {
    char text[26];
    std::snprintf(text, sizeof(text), "NPC-%06llu", static_cast<unsigned long long>(id));
    return text;
}

std::string distanceText(float meters) {
    if (!std::isfinite(meters) || meters < 0.0f || meters >= 10000000.0f) return "null";
    const auto tenths = static_cast<unsigned>(std::round(meters * 10.0f));
    char text[16];
    std::snprintf(text, sizeof(text), "%u.%u", tenths / 10, tenths % 10);
    return text;
}

std::string outfitHex(uint32_t outfit) {
    char text[11];
    std::snprintf(text, sizeof(text), "0x%08X", static_cast<unsigned>(outfit));
    return text;
}

std::string componentKey(const uint8_t (&key)[12]) {
    static constexpr char digits[] = "0123456789ABCDEF";
    std::string text = "0x";
    text.reserve(26);
    for (const auto byte : key) {
        text += digits[byte >> 4];
        text += digits[byte & 0x0F];
    }
    return text;
}

std::string quote(std::string_view value) {
    std::string escaped = "\"";
    for (const unsigned char byte : value) {
        if (byte == '"' || byte == '\\') escaped += '\\';
        if (byte < 0x20) {
            char code[7];
            std::snprintf(code, sizeof(code), "\\u%04X", static_cast<unsigned>(byte));
            escaped += code;
        } else {
            escaped += static_cast<char>(byte);
        }
    }
    return escaped + '"';
}

struct Capture {
    std::string capturedAt, fields, requestId;
    Source source{};
    NpcAppearanceStatus appearanceStatus = NPC_APPEARANCE_HOST_UNAVAILABLE;

    std::string json(bool live, const std::string& observedAt) const {
        std::string json(JsonPrefix);
        json += live ? "true" : "false";
        json += ",\"captured_at\":" + quote(capturedAt);
        json += ",\"observed_at\":" + quote(observedAt);
        json += ",\"target_source\":" + quote(sourceName(source));
        json += ",\"request_id\":" + (requestId.empty() ? "null" : quote(requestId));
        return json + fields + '}';
    }
};

bool transientAppearance(NpcAppearanceStatus status) {
    return status == NPC_APPEARANCE_TARGET_UNAVAILABLE || status == NPC_APPEARANCE_OWNER_UNAVAILABLE ||
           status == NPC_APPEARANCE_NO_COMPONENTS || status == NPC_APPEARANCE_TARGET_CHANGED;
}

struct AppearanceRetry {
    unsigned remaining{};
    uint64_t nextAt{};

    bool pending() const { return remaining > 0; }
    bool due(uint64_t now) const { return pending() && now >= nextAt; }

    void start(NpcAppearanceStatus status, uint64_t now) {
        remaining = transientAppearance(status) ? 2 : 0;
        nextAt = now + AppearanceRetryMs;
    }

    void advance(NpcAppearanceStatus status, uint64_t now) {
        remaining = transientAppearance(status) ? remaining - 1 : 0;
        nextAt = now + AppearanceRetryMs;
    }
};

// Fixed 1.0.2.1 layout. Zero is an internal missing-value sentinel, never
// serialized as a scale. A neutral instance has two zero deltas and scale 1.
struct Scales {
    float model{}, instance{};
    bool operator==(const Scales&) const = default;
};

Scales readScales(const Target& target) {
    using namespace nuannuan_npc_appearance;
    PedIdentity ped{}, after{};
    if (!target.model || !nn::valid() || !ped_identity(nn::entity(target.entity), target.model, ped) ||
        ped.ecs != target.ecs || !nn::image() || title_image(ped.vtable) != nn::image()) return {};

    // Sample twice within this callback. Keep neither pointer across ticks.
    // The archetype multiplier and live matrix can legitimately differ.
    const auto sample = [&]() {
        Scales result{};
        float factor{}, a{}, b{};
        if (read(ped.archetype, 0x1CC, factor) && std::isfinite(factor) && factor >= 0.8f && factor <= 1.25f)
            result.model = factor;
        if (read(ped.object, 0x5C, a) && read(ped.object, 0x6C, b) &&
            std::isfinite(a) && std::isfinite(b) && std::fabs(a) < 0.3f && std::fabs(b) < 0.3f &&
            std::fabs(a - b) < 1e-5f) result.instance = 1.f + a;
        return result;
    };
    auto first = sample();
    const auto second = sample();
    if (!ped_identity(nn::entity(target.entity), target.model, after) || after.object != ped.object ||
        after.vtable != ped.vtable || after.archetype != ped.archetype || after.ecs != ped.ecs ||
        !nn::valid()) return {};
    if (first.model != second.model) first.model = 0;
    if (first.instance != second.instance) first.instance = 0;
    return first;
}

std::string scaleJson(float value) {
    if (!std::isfinite(value) || value <= 0) return "null";
    char buffer[32];
    const auto result = std::to_chars(buffer, buffer + sizeof buffer, value, std::chars_format::fixed);
    return result.ec == std::errc{} ? std::string(buffer, result.ptr) : "null";
}

std::string personFields(uint64_t id, uint64_t model, float distance, Scales scales) {
    const char* name = npc_model_name(model);
    std::string fields = ",\"npc_id\":" + quote(npcId(id));
    fields += ",\"model_key\":" + quote(modelHex(model));
    fields += ",\"distance_m\":" + distanceText(distance);
    fields += ",\"model_name\":" + (name ? quote(name) : "null");
    fields += ",\"model_scale\":" + scaleJson(scales.model);
    fields += ",\"instance_scale\":" + scaleJson(scales.instance);
    return fields;
}

void logAppearanceOnce(NpcAppearanceStatus status, size_t componentCount) {
    static std::vector<NpcAppearanceStatus> reported;
    if (reported.size() >= 12 || std::find(reported.begin(), reported.end(), status) != reported.end()) return;
    reported.push_back(status);
    char message[200];
    if (status == NPC_APPEARANCE_CAPTURED) {
        std::snprintf(message, sizeof(message), "NuanNuanNpcReader: live appearance read returned %zu components.", componentCount);
    } else {
        std::snprintf(message, sizeof(message), "NuanNuanNpcReader: live appearance unavailable (%s).",
                      npc_appearance_status_code(status));
    }
    nn::log(message);
}

std::string appearanceItemsJson(const NpcAppearance& appearance) {
    std::string items;
    for (size_t i = 0; i < appearance.count; ++i) {
        const auto& item = appearance.items[i];
        if (!items.empty()) items += ',';
        items += "{\"kind\":" + quote(item.kind == NPC_APPEARANCE_KIT ? "kit" : "part");
        items += ",\"item_id\":" + (item.item_id ? quote(outfitHex(item.item_id)) : "null");
        items += ",\"kit\":" + (item.kit ? quote(outfitHex(item.kit)) : "null");
        items += ",\"state\":" + (item.state_known ? quote(outfitHex(item.state)) : "null");
        items += ",\"state_status\":" + quote(item.state_known ? "known" : "unverified");
        items += ",\"category\":" + (item.category ? quote(outfitHex(item.category)) : "null");
        items += ",\"pack\":" + (item.pack ? quote(outfitHex(item.pack)) : "null");
        items += ",\"raw_key\":" + (item.key_known ? quote(componentKey(item.raw_key)) : "null") + '}';
    }
    return items;
}

Capture captureTarget(Target target, uint64_t id, float distance, const std::string& session, std::string requestId = {}) {
    const auto* value = nn::call(Outfit, {target.entity.lo, target.entity.hi});
    const bool outfitRead = value && static_cast<uint32_t>(value[0]) != UINT32_MAX;
    const uint32_t outfit = outfitRead ? static_cast<uint32_t>(value[0]) : 0;
    auto appearance = std::make_unique<NpcAppearance>();
    const auto appearanceResult = npc_get_appearance_items(target.entity, target.model, appearance.get());
    const bool appearanceRead = appearanceResult == NPC_APPEARANCE_CAPTURED;
    logAppearanceOnce(appearanceResult, appearance->count);
    if (appearanceResult == NPC_APPEARANCE_TARGET_CHANGED || appearanceResult == NPC_APPEARANCE_TARGET_UNAVAILABLE ||
        appearanceResult == NPC_APPEARANCE_TITLE_UNVERIFIED || appearanceResult == NPC_APPEARANCE_HOST_UNAVAILABLE)
        return {};
    std::string fields(IdentityMarker);
    fields += quote(session);
    fields += personFields(id, target.model, distance, readScales(target));
    fields += ",\"outfit_id\":" + (outfitRead && outfit ? quote(outfitHex(outfit)) : "null");
    fields += ",\"outfit_status\":" + quote(outfitRead ? (outfit ? "captured" : "none") : "unavailable");
    fields += ",\"appearance_status\":" + quote(appearanceRead ? "captured" : "unavailable");
    fields += ",\"appearance_source\":\"metaped_live\"";
    fields += ",\"appearance_error\":" + (appearanceRead ? "null" : quote(npc_appearance_status_code(appearanceResult)));
    fields += ",\"appearance_parts_complete\":";
    fields += appearanceRead ? (appearance->parts_complete ? "true" : "false") : "null";
    fields += ",\"appearance_message\":";
    if (!appearanceRead) fields += quote(npc_appearance_status_message(appearanceResult));
    else if (!appearance->parts_complete) fields += quote("部分散件暂不可读，已保留校验通过的套件。");
    else fields += "null";
    fields += ",\"appearance_items\":[";
    if (appearanceRead) fields += appearanceItemsJson(*appearance);
    fields += ']';
    return {timeUtc(), std::move(fields), std::move(requestId), target.source, appearanceResult};
}

struct NearbyNpc {
    Target target{};
    uint64_t id{};
    float distance{};
    Scales scales{};
    bool operator==(const NearbyNpc&) const = default;
};

struct MakeupLock {
    Target target{};
    uint64_t id{}, lastSeen{};
    std::string observed;

    void update(bool tracking, const Target& active, uint64_t activeId, uint64_t now) {
        if (tracking && active.model) {
            target = active;
            id = activeId;
            lastSeen = now;
            observed = timeUtc();
        } else if (tracking || now - lastSeen > 5000) *this = {};
    }

    std::string json() const {
        if (!target.model) return "null";
        return "{\"npc_id\":" + quote(npcId(id)) + ",\"model_key\":" + quote(modelHex(target.model)) +
            ",\"observed_at\":" + quote(observed) + "}";
    }
};

struct NearbyScan {
    struct Info {
        unsigned radius = DefaultRadius;
        bool limited{};
        std::string_view status = "inactive";
        bool operator==(const Info&) const = default;
    } pending, reported;
    nn::PedCursor cursor{};
    std::vector<NearbyNpc> working, published;
    Position origin{};
    size_t nextScale{};
    uint64_t started{}, publishedAt{};
    bool scanning{};

    bool busy() const { return scanning || nextScale < working.size(); }

    void begin(Entity local, unsigned meters, uint64_t now) {
        cursor = {};
        pending = {meters, false, "ready"};
        started = now;
        working.clear();
        nextScale = 0;
        scanning = getPosition(local, origin);
        if (!scanning) pending.status = "unavailable";
    }

    void collect(Entity local) {
        std::array<Entity, ScanBatch> refs{};
        const int found = nn::peds(refs.data(), ScanBatch, cursor);
        if (found < 0) {
            pending.status = "unavailable";
            working.clear();
            scanning = false;
            return;
        }
        pending.limited |= cursor.limited;
        scanning = cursor.next != 0;
        for (int next = 0; next < found; ++next) {
            const auto ref = refs[next];
            if (isEmpty(ref) || sameEntity(ref, local)) continue;
            if (std::any_of(working.begin(), working.end(), [ref](const auto& npc) {
                return sameEntity(ref, npc.target.entity);
            })) continue;
            if (!truth(nn::call(Exists, {ref.lo, ref.hi}))) continue;
            Position position{};
            if (!getPosition(ref, position)) continue;
            const auto distance = distanceBetween(origin, position);
            if (!std::isfinite(distance) || distance > static_cast<float>(pending.radius)) continue;
            // Preserve encounter order on equal distances. Only skip validation
            // of a non-contender once we already know the list is incomplete.
            if (pending.limited && working.size() == NearbyLimit && distance >= working.back().distance) continue;
            const auto target = identify(ref, local, Source::NearbyRequest);
            if (!target.model) continue;
            if (working.size() == NearbyLimit) {
                pending.limited = true;
                if (distance >= working.back().distance) continue;
                working.pop_back();
            }
            const auto at = std::upper_bound(working.begin(), working.end(), distance,
                [](float value, const NearbyNpc& npc) { return value < npc.distance; });
            working.insert(at, NearbyNpc{target, 0, distance, {}});
        }
    }

    void step(Entity local, uint64_t now) {
        if (now - started > 5000) {
            scanning = false;
            working.clear();
            pending.status = "inactive";
            return;
        }
        if (scanning) collect(local);
        if (scanning) return;
        // Re-resolve each shortlisted entity in its sampling tick. Retain no
        // object pointers, and never spend more than one batch on scales.
        const auto end = std::min(working.size(), nextScale + ScanBatch);
        while (nextScale < end) {
            auto& npc = working[nextScale++];
            npc.scales = readScales(npc.target);
        }
    }

    bool finish(SessionIds& unique, uint64_t now) {
        for (auto& npc : working) npc.id = unique.forNpc(npc.target, now);
        const bool changed = now - publishedAt > 5000 || pending != reported || working != published;
        published.swap(working);
        working.clear();
        reported = pending;
        publishedAt = now;
        return changed;
    }

    const NearbyNpc* find(std::string_view id, std::string_view model, uint64_t now) const {
        if (now - publishedAt > 5000) return nullptr;
        for (const auto& npc : published)
            if (id == npcId(npc.id) && model == modelHex(npc.target.model)) return &npc;
        return nullptr;
    }

    std::string json(const std::string& session, const MakeupLock& lock, uint64_t now) const {
        const bool stale = now - publishedAt > 5000;
        std::string json = "{\"schema_version\":1,\"observed_at\":" + quote(timeUtc());
        json += ",\"session_id\":" + quote(session) + ",\"status\":" + quote(stale ? "inactive" : reported.status);
        json += ",\"radius_m\":" + std::to_string(reported.radius) + ",\"scan_limited\":";
        json += reported.limited ? "true" : "false";
        json += ",\"makeup_lock\":" + lock.json() + ",\"npcs\":[";
        if (!stale) for (const auto& npc : published) {
            if (json.back() == '}') json += ',';
            const auto fields = personFields(npc.id, npc.target.model, npc.distance, npc.scales);
            json += '{' + fields.substr(1) + '}';
        }
        return json + "]}";
    }
};

bool safeDirectory(const std::wstring& directory) {
    const auto attrs = GetFileAttributesW(directory.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
}

bool readerDirectory(std::wstring& directory) {
    const auto* root = nn::root();
    if (!root || !*root) return false;
    directory = root;
    directory += L"\\NuanNuanNpcReader";
    if (CreateDirectoryW(directory.c_str(), nullptr)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS && safeDirectory(directory);
}

bool readFile(const std::wstring& path, std::string& data, DWORD maxBytes = MaximumFileSize, FILETIME* modified = nullptr) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    DWORD read{};
    bool ok = false;
    BY_HANDLE_FILE_INFORMATION info{};
    // One handle query supplies attributes, size and timestamp together.
    // Always read the payload, including replacements with identical metadata.
    if (GetFileInformationByHandle(file, &info) && !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
        !info.nFileSizeHigh && info.nFileSizeLow <= maxBytes) {
        if (modified) *modified = info.ftLastWriteTime;
        data.resize(info.nFileSizeLow);
        ok = data.empty() || (ReadFile(file, data.data(), info.nFileSizeLow, &read, nullptr) && read == data.size());
    }
    CloseHandle(file);
    return ok;
}

unsigned parseRadius(std::string_view text, unsigned previous) {
    if (text.ends_with('\n')) text.remove_suffix(1);
    if (text.ends_with('\r')) text.remove_suffix(1);
    if (text.empty() || text.size() > 3 || (text.front() == '0' && text.size() > 1)) return previous;
    unsigned result{};
    const auto end = text.data() + text.size();
    const auto conversion = std::from_chars(text.data(), end, result);
    return conversion.ec == std::errc{} && conversion.ptr == end && result >= MinRadius && result <= MaxRadius
        ? result : previous;
}

bool writeFile(const std::wstring& path, const std::string& data, bool publishing = true) {
    static LONG serial{};
    const std::wstring temporary = path + L"." + std::to_wstring(GetCurrentProcessId()) + L"." +
        std::to_wstring(GetTickCount64()) + L"." + std::to_wstring(InterlockedIncrement(&serial)) + L".tmp";
    const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written{};
    const bool ok = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                    written == data.size();
    const bool closed = CloseHandle(file) != 0;
    if (ok && closed && (!publishing || nn::valid()) &&
        MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        return true;
    }
    DeleteFileW(temporary.c_str());
    return false;
}

using CaptureKey = std::pair<std::string_view, std::string_view>;

CaptureKey identity(std::string_view json) {
    if (!json.starts_with(JsonPrefix) || !json.ends_with('}')) return {};
    const auto first = json.find(IdentityMarker);
    const auto last = json.find(IdentityEnd, first);
    const auto outfit = json.find(",\"outfit_id\":", last);
    if (outfit == std::string_view::npos) return {};
    return {json.substr(first, last - first), json.substr(outfit)};
}

std::string mergeHistory(std::string_view data, const std::string& capture) {
    std::vector<std::string_view> records;
    const auto key = identity(capture);
    while (!data.empty()) {
        const auto end = data.find('\n');
        auto line = data.substr(0, end);
        if (line.ends_with('\r')) line.remove_suffix(1);
        const auto previous = identity(line);
        // Earlier workbench versions can order fields differently. Preserve
        // those records verbatim, even if only new records can be deduplicated.
        if (!line.empty() && previous != key) records.push_back(line);
        if (end == std::string_view::npos) break;
        data.remove_prefix(end + 1);
    }
    size_t start = records.size();
    size_t bytes = capture.size() + 1;
    while (start > 0 && records.size() - start < HistoryLimit - 1 &&
           bytes + records[start - 1].size() + 1 <= MaximumFileSize) {
        bytes += records[--start].size() + 1;
    }
    std::string merged;
    merged.reserve(bytes);
    for (size_t i = start; i < records.size(); ++i) {
        merged += records[i];
        merged += '\n';
    }
    return merged + capture + '\n';
}

struct Store {
    std::wstring directoryPath, latestPath, historyPath, nearbyPath, requestPath, radiusPath;
    std::wstring makeupRequestPath, makeupResultPath;
    std::string makeupPending;
    std::string latest, nearbyPending, session;
    std::vector<std::string> historyPending;
    unsigned radius = DefaultRadius;
    bool latestPending{};

    void init(const std::wstring& directory) {
        directoryPath = directory;
        latestPath = directory + L"\\latest.json";
        historyPath = directory + L"\\history.jsonl";
        nearbyPath = directory + L"\\nearby.json";
        requestPath = directory + L"\\request.txt";
        makeupRequestPath = directory + L"\\makeup-request.txt";
        makeupResultPath = directory + L"\\makeup-result.json";
        radiusPath = directory + L"\\radius.txt";
        if (readFile(latestPath, latest)) historical();
        else latest.clear();
    }

    void refreshRadius() {
        std::string text;
        if (readFile(radiusPath, text, 5)) radius = parseRadius(text, radius);
    }

    std::string emptyNearby(const char* status) const {
        return "{\"schema_version\":1,\"observed_at\":" + quote(timeUtc()) + ",\"session_id\":" + quote(session) +
               ",\"status\":" + quote(status) + ",\"radius_m\":" + std::to_string(radius) +
               ",\"scan_limited\":false,\"npcs\":[]}";
    }

    void historical() {
        if (latest.starts_with(JsonPrefix) && latest.compare(JsonPrefix.size(), 4, "true") == 0) {
            latest.replace(JsonPrefix.size(), 4, "false");
            latestPending = true;
        }
    }

    void record(std::string capture) {
        if (historyPending.size() == HistoryLimit) historyPending.erase(historyPending.begin());
        historyPending.push_back(std::move(capture));
    }

    void flush() {
        if (!safeDirectory(directoryPath)) return;
        if (!makeupPending.empty() && writeFile(makeupResultPath, makeupPending)) makeupPending.clear();
        if (latestPending && writeFile(latestPath, latest)) latestPending = false;
        if (!nearbyPending.empty() && writeFile(nearbyPath, nearbyPending)) nearbyPending.clear();
        if (historyPending.empty()) return;
        std::string history;
        if (!readFile(historyPath, history)) return;
        for (const auto& capture : historyPending) history = mergeHistory(history, capture);
        if (writeFile(historyPath, history)) historyPending.clear();
    }
};


bool gameHasFocus() {
    const HWND window = GetForegroundWindow();
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process == GetCurrentProcessId();
}

float targetDistance(Entity local, Entity target) {
    Position origin{}, position{};
    if (!getPosition(local, origin) || !getPosition(target, position)) {
        return std::numeric_limits<float>::quiet_NaN();
    }
    return distanceBetween(origin, position);
}

template<size_t N>
bool parseRequest(std::string_view text, std::array<std::string_view, N>& fields) {
    static_assert(N == 4 || N == 5);
    for (auto& field : fields) {
        const auto newline = text.find('\n');
        field = text.substr(0, newline);
        if (field.ends_with('\r')) field.remove_suffix(1);
        if (field.empty() || !std::all_of(field.begin(), field.end(), [](char c) { return c >= 32 && c <= 126; })) return false;
        text = newline == std::string_view::npos ? std::string_view{} : text.substr(newline + 1);
    }
    const auto isHex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); };
    return text.empty() && fields[3].size() == 32 && std::all_of(fields[3].begin(), fields[3].end(), isHex);
}

using MakeupRequest = std::array<std::string_view, 5>;

std::string makeupResponse(const MakeupRequest& fields, const char* status, const char* message,
                           const makeup::Layers& layers = {}) {
    const auto when = quote(timeUtc());
    std::string json = "{\"schema_version\":1,\"kind\":\"makeup\",\"appearance_source\":\"metaped_live\"";
    json += ",\"request_id\":" + quote(fields[3]) + ",\"session_id\":" + quote(fields[0]);
    json += ",\"npc_id\":" + quote(fields[1]) + ",\"model_key\":" + quote(fields[2]) + ",\"mode\":" + quote(fields[4]);
    json += ",\"captured_at\":" + when + ",\"observed_at\":" + when;
    json += ",\"appearance_status\":" + quote(status) + ",\"appearance_message\":" + quote(message);
    json += layers.rejected ? ",\"unverified_layers\":true" : ",\"unverified_layers\":false";
    json += ",\"appearance_items\":[";
    for (size_t i = 0; i < layers.kit.size(); ++i) {
        if (!layers.kit[i]) continue;
        if (json.back() == '}') json += ',';
        const auto kit = quote(outfitHex(layers.kit[i]));
        json += "{\"kind\":\"kit\",\"kit\":" + kit + ",\"item_id\":" + kit;
        json += ",\"state\":\"0x44E21C90\",\"state_status\":\"known\",\"category\":" +
            quote(outfitHex(makeup::categories[i])) + "}";
    }
    return json + "]}";
}

struct Reader {
    Store store;
    SessionIds unique;
    NearbyScan nearby;
    MakeupLock lock;
    CaptureChord chord;
    StableTarget stable;
    Target active{};
    Capture capture;
    AppearanceRetry retry;
    Entity local{};
    std::unordered_set<std::string> handled;
    uint64_t activeId{}, nextPoll{}, nextHeartbeat{}, nextFlush{}, nextNearby{}, nextRequest{}, nextReport{};
    bool suppressAuto{};

    bool start(Entity player) {
        std::wstring directory;
        if (!readerDirectory(directory)) return false;
        local = player;
        store.init(directory);
        store.session = timeUtc(true);
        return true;
    }

    void stop() {
        // On revocation discard uncommitted results. Retire only the already
        // published lock, leaving prior history and user configuration alone.
        if (!safeDirectory(store.directoryPath)) return;
        store.latest.clear();
        store.latestPending = false;
        if (readFile(store.latestPath, store.latest)) store.historical();
        if (store.latestPending) writeFile(store.latestPath, store.latest, false);
        writeFile(store.nearbyPath, store.emptyNearby("inactive"), false);
    }

    // A token can be consumed only once in this session, across both channels.
    // Replacing the input file or changing its mode does not renew that token.
    template<size_t N>
    bool request(const std::wstring& path, std::string& data,
                 std::array<std::string_view, N>& f, bool& fresh) {
        FILETIME modified{}, now{};
        if (!readFile(path, data, 180, &modified) || !parseRequest(data, f) || f[0] != store.session) return false;
        std::string token(f[3]);
        for (char& c : token) if (c >= 'A' && c <= 'F') c += 'a' - 'A';
        if (!handled.insert(token).second) return false;
        GetSystemTimeAsFileTime(&now);
        fresh = ticks(modified) <= ticks(now) && ticks(now) - ticks(modified) <= 150000000ULL;
        if (fresh) store.refreshRadius();
        return true;
    }

    std::string readMakeup(const MakeupRequest& f, uint64_t now) {
        Target selected{};
        if (f[4] == "nearby") {
            if (const auto* npc = nearby.find(f[1], f[2], now)) selected = npc->target;
        } else if (f[4] == "lock") {
            if (lock.target.model && f[1] == npcId(lock.id) && f[2] == modelHex(lock.target.model) &&
                now - lock.lastSeen <= 5000) selected = lock.target;
        } else return makeupResponse(f, "invalid", "无法识别妆容采集方式。");
        // A released lock has a five-second workbench grace period. While
        // held, require a fresh, unambiguous agreement of all target sources.
        const auto matches = [&]() {
            if (current(selected, local) && (f[4] != "lock" || !chord.active || readTarget(local) == selected))
                return true;
            if (selected.model && selected.samePerson(lock.target)) forget(now);
            return false;
        };
        if (!matches())
            return makeupResponse(f, "target_lost", "目标已离开或锁定已失效，请重新选择。");
        const auto distance = targetDistance(local, selected.entity);
        if (!std::isfinite(distance)) return makeupResponse(f, "unavailable", "无法确认目标距离，请稍后再试。");
        if (distance > static_cast<float>(store.radius)) return makeupResponse(f, "out_of_range", "目标已超出采集范围。");
        makeup::Layers layers{};
        const auto result = makeup::snapshot(selected.entity, selected.model, layers);
        if (!matches() || result == NPC_APPEARANCE_TARGET_UNAVAILABLE ||
            result == NPC_APPEARANCE_TARGET_CHANGED)
            return makeupResponse(f, "target_lost", "目标或妆容已变动，请重新选择。");
        if (!(targetDistance(local, selected.entity) <= static_cast<float>(store.radius)))
            return makeupResponse(f, "out_of_range", "无法确认目标仍在采集范围内。");
        if (result != NPC_APPEARANCE_CAPTURED)
            return makeupResponse(f, "unavailable", npc_appearance_status_message(result));
        if (layers.ambiguous)
            return makeupResponse(f, "ambiguous", "妆容部位或套件存在冲突，请稍后再试。");
        const auto missing = std::count(layers.kit.begin(), layers.kit.end(), 0u);
        if (missing == static_cast<int>(layers.kit.size())) {
            if (layers.rejected) return makeupResponse(f, "unavailable", "妆容套件未通过实时校验，请稍后再试。");
            return makeupResponse(f, "none", "目标没有可采集的妆容。");
        }
        if (missing || layers.rejected) return makeupResponse(f, "partial",
            layers.rejected ? "只保留通过实时校验的妆容部位。" : "已采集目标当前佩戴的部分妆容。", layers);
        return makeupResponse(f, "captured", "已采集目标妆容。", layers);
    }

    bool captureMakeup(uint64_t now) {
        std::string data;
        MakeupRequest f{};
        bool fresh{};
        if (!request(store.makeupRequestPath, data, f, fresh)) return false;
        store.makeupPending = fresh ? readMakeup(f, now)
            : makeupResponse(f, "expired", "本次请求已过期，请重新采集。");
        nextFlush = now;
        return fresh && (f[4] == "nearby" || f[4] == "lock");
    }

    Capture readFull(const Target& target, uint64_t id, std::string requestId = {}) {
        if (!current(target, local) || (target.source != Source::NearbyRequest && !(readTarget(local) == target))) return {};
        const auto distance = targetDistance(local, target.entity);
        if (!std::isfinite(distance) || distance > static_cast<float>(store.radius)) return {};
        auto result = captureTarget(target, id, distance, store.session, std::move(requestId));
        if (!current(target, local) || !(targetDistance(local, target.entity) <= static_cast<float>(store.radius))) return {};
        if (target.source != Source::NearbyRequest && !(readTarget(local) == target)) return {};
        return result;
    }

    void captureRequest(uint64_t now) {
        std::string data;
        std::array<std::string_view, 4> f{};
        bool fresh{};
        if (!request(store.requestPath, data, f, fresh) || !fresh) return;
        const auto* npc = nearby.find(f[1], f[2], now);
        if (!npc) return;
        const auto result = readFull(npc->target, npc->id, std::string(f[3]));
        if (result.fields.empty()) return;
        store.latest = result.json(false, result.capturedAt);
        store.latestPending = true;
        store.record(store.latest);
        nextFlush = now;
    }

    void release(uint64_t now) {
        retry = {};
        active = {};
        store.historical();
        nextFlush = now;
    }

    void forget(uint64_t now) {
        release(now);
        stable = {};
        lock = {};
    }

    void poll(uint64_t now, bool focused) {
        nextPoll = now + PollMs;
        auto target = chord.active ? readTarget(local) : Target{};
        if (active.model && target == active && now >= nextHeartbeat &&
            !(targetDistance(local, target.entity) <= static_cast<float>(store.radius))) target = {};
        const bool confirmed = stable.update(target, now);
        if (active.model && !(target == active)) release(now);
        const auto previous = lock.id;
        const bool resuming = chord.active && !active.model && target.model && target == lock.target &&
                              now - lock.lastSeen <= 5000;
        if (!resuming) lock.update(chord.active, active, activeId, now);
        if (!chord.active) suppressAuto = false;

        // Check pending makeup first. An explicit makeup-only request during
        // acquisition must never fall through to outfit/history capture.
        if (now >= nextRequest || (chord.active && !active.model && !suppressAuto && confirmed)) {
            nextRequest = now + 200;
            if (captureMakeup(now)) {
                if (chord.active) { suppressAuto = true; retry = {}; }
            } else if (focused && !chord.active) captureRequest(now);
        }
        if (confirmed && !suppressAuto && (!active.model || retry.due(now))) {
            const auto id = unique.forNpc(target, now);
            auto result = readFull(target, id);
            if (result.fields.empty()) {
                forget(now);
            } else {
                if (active.model) retry.advance(result.appearanceStatus, now);
                else retry.start(result.appearanceStatus, now);
                capture = std::move(result);
                active = target;
                activeId = id;
                lock.update(true, active, activeId, now);
                if (!retry.pending()) store.record(capture.json(false, capture.capturedAt));
                nextHeartbeat = now;
            }
        }
        if (active.model && now >= nextHeartbeat) {
            store.latest = capture.json(true, timeUtc());
            store.latestPending = true;
            nextHeartbeat = now + HeartbeatMs;
            nextFlush = now;
        }
        if (lock.id != previous) nextReport = now;
    }

    bool step(uint64_t now, bool focused, bool right, bool modifier) {
        const bool wasActive = chord.active;
        chord.sample(focused, right, modifier);
        if (now >= nextPoll || wasActive != chord.active) poll(now, focused);
        if (!nearby.busy() && now >= nextNearby) {
            nextNearby = now + NearbyRefreshMs;
            store.refreshRadius();
            nearby.begin(local, store.radius, now);
            if (!nearby.busy() && nearby.finish(unique, now)) nextReport = now;
        }
        if (nearby.busy()) {
            nearby.step(local, now);
            if (!nearby.busy() && nearby.finish(unique, now)) nextReport = now;
        }
        if (now >= nextReport) {
            store.nearbyPending = nearby.json(store.session, lock, now);
            nextReport = now + HeartbeatMs;
            nextFlush = now;
        }
        if ((store.latestPending || !store.historyPending.empty() || !store.nearbyPending.empty() ||
             !store.makeupPending.empty()) && now >= nextFlush) {
            if (!nn::valid() || !sameEntity(local, localPlayer()) || !ready(local)) return false;
            store.flush();
            nextFlush = now + 250;
        }
        return nn::valid() && sameEntity(local, localPlayer());
    }
};

std::unique_ptr<Reader> reader;

bool tick(uint64_t now, bool focused, bool right, bool modifier) {
    if (!nn::valid()) return false;
    const auto local = localPlayer();
    if (isEmpty(local) || !ready(local) || (reader && !sameEntity(local, reader->local))) return false;
    if (reader && reader->handled.size() >= 4096) nn::readerReset();
    if (!reader) {
        auto candidate = std::make_unique<Reader>();
        if (!candidate->start(local)) return true; // unavailable capture directory only
        reader = std::move(candidate);
    }
    return reader->step(now, focused, right, modifier);
}

} // namespace

bool nn::readerTick(uint64_t now) {
    const bool focused = gameHasFocus();
    return tick(now, focused, focused && (GetAsyncKeyState(VK_RBUTTON) & 0x8000),
                focused && (GetAsyncKeyState('Z') & 0x8000));
}

void nn::readerReset() {
    if (reader) reader->stop();
    reader.reset();
}
