#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shvi/shvi.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include "npc_appearance.h"
#include "npc_appearance_repair.h"
#include "npc_makeup.h"
#include "npc_models.h"

namespace {

constexpr uint32_t SupportedBuild = 1794606036;
constexpr uint64_t PollMs = 40;
constexpr uint64_t StableMs = 150;
constexpr uint64_t AppearanceRetryMs = 350;
constexpr uint64_t HeartbeatMs = 1000;
constexpr uint64_t HintMs = 1600;
constexpr uint64_t NearbyRefreshMs = 1000;
constexpr uint64_t RefRetentionMs = 120000;
constexpr unsigned DefaultRadius = 30;
constexpr unsigned MinRadius = 1;
constexpr unsigned MaxRadius = 100;
constexpr int PoolLimit = 768;
constexpr int ScanBatch = 48;
constexpr size_t NearbyLimit = 32;
constexpr size_t HistoryLimit = 64;
constexpr DWORD MaximumFileSize = 2 * 1024 * 1024;
constexpr std::string_view JsonPrefix = "{\"schema_version\":1,\"live\":";
constexpr std::string_view IdentityMarker = ",\"session_id\":";
constexpr std::string_view IdentityEnd = ",\"distance_m\":";

const shvi_api* api;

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
    shvi_entity_ref entity{};
    uint64_t model{};
    Source source{};

    bool operator==(const Target& other) const {
        return entity.lo == other.entity.lo && entity.hi == other.entity.hi &&
               model == other.model && source == other.source;
    }
};

bool sameEntity(shvi_entity_ref a, shvi_entity_ref b) {
    return a.lo == b.lo && a.hi == b.hi;
}

bool isEmpty(shvi_entity_ref entity) {
    return !entity.lo && !entity.hi;
}

struct NativeIds {
    uint64_t playerIndex{}, playerPed{}, interaction{}, aimLock{}, freeAim{};
    uint64_t entityExists{}, entityIsPed{}, entityIsPlayer{}, entityIsHuman{}, entityModel{}, entityCoords{}, drawText{};
};

uint64_t boundNative(const char* name, uint64_t numeric = 0) {
    const auto named = shvi_engine_hash(name);
    if (api->native_exists(named)) return named;
    return numeric && api->native_exists(numeric) ? numeric : 0;
}

NativeIds resolveNatives() {
    return {
        boundNative("GET_PLAYER_INDEX", 0x26A8372BB81C7A4FULL),
        boundNative("PLAYER_PED_ID", 0x6471F11FF69D8A77ULL),
        boundNative("GET_PLAYER_INTERACTION_TARGET_ENTITY", 0x3CD0DB1EC11E0857ULL),
        boundNative("GET_PLAYER_TARGET_ENTITY", 0x6637598F5199C222ULL),
        boundNative("GET_ENTITY_PLAYER_IS_FREE_AIMING_AT", 0xF47CF152597E83EEULL),
        boundNative("DOES_ENTITY_EXIST", 0xD1F0E9882BD42914ULL),
        boundNative("IS_ENTITY_A_PED", 0xD225B15A307E896EULL),
        boundNative("IS_PED_A_PLAYER", 0x73934974EDACB3CBULL),
        boundNative("IS_PED_HUMAN", 0x566D8862467FF9E2ULL),
        boundNative("GET_ENTITY_MODEL", 0x6DEF2C9A2589560CULL),
        boundNative("GET_ENTITY_COORDS", 0x6C660BB25792A0F9ULL),
        boundNative("UI_DRAW_TEXT")
    };
}

template <typename... Args>
const uint64_t* call(uint64_t native, Args... args) {
    if (!native) return nullptr;
    api->native_init(native);
    (api->native_push64(static_cast<uint64_t>(args)), ...);
    return api->native_call();
}

bool truth(const uint64_t* result) {
    return result && (result[0] & 0xFFU) != 0;
}

bool validNpc(const NativeIds& ids, shvi_entity_ref target, shvi_entity_ref localPed) {
    if (isEmpty(target) || sameEntity(target, localPed)) return false;
    if (!truth(call(ids.entityExists, target.lo, target.hi)) || !truth(call(ids.entityIsPed, target.lo, target.hi))) {
        return false;
    }
    const auto* player = call(ids.entityIsPlayer, target.lo, target.hi);
    return player && !truth(player) && truth(call(ids.entityIsHuman, target.lo, target.hi));
}

shvi_entity_ref localPlayer(const NativeIds& ids) {
    const auto* local = call(ids.playerPed);
    return local ? shvi_entity_ref{local[0], local[1]} : shvi_entity_ref{};
}

uint64_t entityModel(const NativeIds& ids, shvi_entity_ref entity) {
    const auto* model = call(ids.entityModel, entity.lo, entity.hi);
    return model ? model[0] : 0;
}

struct Position {
    float x{}, y{}, z{};
};

bool getPosition(const NativeIds& ids, shvi_entity_ref entity, Position& position) {
    if (isEmpty(entity)) return false;
    const auto* result = call(ids.entityCoords, entity.lo, entity.hi, 1);
    if (!result) return false;
    position = {shvi_u2f(result[0]), shvi_u2f(result[0] >> 32), shvi_u2f(result[1])};
    return std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z) &&
           (position.x != 0.0f || position.y != 0.0f || position.z != 0.0f);
}

float distanceBetween(Position a, Position b) {
    const auto x = a.x - b.x;
    const auto y = a.y - b.y;
    const auto z = a.z - b.z;
    return std::sqrt(x*x + y*y + z*z);
}

Target readTarget(const NativeIds& ids) {
    const auto localPed = localPlayer(ids);
    if (isEmpty(localPed)) return {};
    const auto* index = call(ids.playerIndex);
    if (!index || static_cast<int32_t>(index[0]) < 0) return {};
    const auto player = static_cast<uint32_t>(index[0]);
    for (const auto& [native, source] : std::array{
            std::pair{ids.interaction, Source::InteractionLock},
            std::pair{ids.aimLock, Source::AimLock},
            std::pair{ids.freeAim, Source::FreeAim}}) {
        alignas(16) shvi_entity_ref target{};
        const auto* found = source == Source::InteractionLock
            ? call(native, player, shvi_p2u(&target), 0, 0)
            : call(native, player, shvi_p2u(&target));
        if (!truth(found) || !validNpc(ids, target, localPed)) continue;
        const auto model = entityModel(ids, target);
        if (model) return {target, model, source};
    }
    return {};
}

struct CaptureChord {
    bool rightWasDown{}, active{};

    Target sample(const NativeIds& ids, bool focused, bool right, bool modifier) {
        // Never adopt an ordinary right click part-way through a hold. Once
        // focus or either key is lost, a fresh right press is required.
        active = focused && right && modifier && (active || !rightWasDown);
        rightWasDown = !focused || right;
        return active ? readTarget(ids) : Target{};
    }
};

struct SessionIds {
    struct Entry {
        shvi_entity_ref entity{};
        uint64_t model{}, id{}, seenAt{};
    };
    std::vector<Entry> entries;
    uint64_t nextId = 0;

    uint64_t forNpc(shvi_entity_ref entity, uint64_t model, uint64_t now) {
        for (auto& entry : entries) {
            if (sameEntity(entry.entity, entity) && entry.model == model && now - entry.seenAt <= RefRetentionMs) {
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
        entries.push_back({entity, model, id, now});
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

std::string timeUtc() {
    SYSTEMTIME now{};
    GetSystemTime(&now);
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

std::string personFields(uint64_t id, uint64_t model, float distance) {
    const char* name = npc_model_name(model);
    std::string fields = ",\"npc_id\":" + quote(npcId(id));
    fields += ",\"model_key\":" + quote(modelHex(model));
    fields += ",\"distance_m\":" + distanceText(distance);
    fields += ",\"model_name\":" + (name ? quote(name) : "null");
    return fields;
}

void logAppearanceOnce(NpcAppearanceStatus status, size_t componentCount) {
    static std::vector<NpcAppearanceStatus> reported;
    if (!api->log || reported.size() >= 12 || std::find(reported.begin(), reported.end(), status) != reported.end()) return;
    reported.push_back(status);
    char message[200];
    if (status == NPC_APPEARANCE_CAPTURED) {
        std::snprintf(message, sizeof(message), "NpcTargetReader: live appearance read returned %zu components.", componentCount);
    } else {
        std::snprintf(message, sizeof(message), "NpcTargetReader: live appearance unavailable (%s).",
                      npc_appearance_status_code(status));
    }
    api->log(message);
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
    uint32_t outfit{};
    const bool outfitRead = npc_get_equipped_outfit(api, target.entity, &outfit) != 0;
    NpcAppearance appearance{};
    const auto appearanceResult = npc_get_appearance_items(api, target.entity, target.model, &appearance);
    const bool appearanceRead = appearanceResult == NPC_APPEARANCE_CAPTURED;
    logAppearanceOnce(appearanceResult, appearance.count);
    std::string fields(IdentityMarker);
    fields += quote(session);
    fields += personFields(id, target.model, distance);
    fields += ",\"outfit_id\":" + (outfitRead && outfit ? quote(outfitHex(outfit)) : "null");
    fields += ",\"outfit_status\":" + quote(outfitRead ? (outfit ? "captured" : "none") : "unavailable");
    fields += ",\"appearance_status\":" + quote(appearanceRead ? "captured" : "unavailable");
    fields += ",\"appearance_source\":\"metaped_live\"";
    fields += ",\"appearance_error\":" + (appearanceRead ? "null" : quote(npc_appearance_status_code(appearanceResult)));
    fields += ",\"appearance_parts_complete\":";
    fields += appearanceRead ? (appearance.parts_complete ? "true" : "false") : "null";
    fields += ",\"appearance_message\":";
    if (!appearanceRead) fields += quote(npc_appearance_status_message(appearanceResult));
    else if (!appearance.parts_complete) fields += quote("部分散件暂不可读，已保留校验通过的套件。");
    else fields += "null";
    fields += ",\"appearance_items\":[";
    if (appearanceRead) fields += appearanceItemsJson(appearance);
    fields += ']';
    return {timeUtc(), std::move(fields), std::move(requestId), target.source, appearanceResult};
}

struct NearbyNpc {
    shvi_entity_ref entity{};
    uint64_t model{}, id{};
    float distance{};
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
    std::array<shvi_entity_ref, PoolLimit> refs{};
    std::vector<NearbyNpc> working, published;
    shvi_entity_ref local{};
    Position origin{};
    int next{}, count{};
    unsigned radius = DefaultRadius;
    bool limited{};
    const char* status = "inactive";

    bool busy() const { return next < count; }

    void begin(const NativeIds& ids, unsigned meters) {
        next = count = 0;
        radius = meters;
        limited = false;
        working.clear();
        if (!ids.entityCoords || !SHVI_API_HAS(api, world_get_all) || !api->world_get_all) {
            status = "unavailable";
            return;
        }
        local = localPlayer(ids);
        if (!getPosition(ids, local, origin)) {
            status = "inactive";
            return;
        }
        const int found = api->world_get_all(SHVI_ENTITY_PED, refs.data(), static_cast<int>(refs.size()));
        if (found < 0) {
            status = found == SHVI_E_NOT_READY ? "inactive" : "unavailable";
            return;
        }
        limited = found > PoolLimit;
        count = std::min(found, PoolLimit);
        status = "ready";
    }

    void step(const NativeIds& ids) {
        const auto end = std::min(next + ScanBatch, count);
        for (; next < end; ++next) {
            const auto entity = refs[next];
            if (isEmpty(entity) || sameEntity(entity, local) || !truth(call(ids.entityExists, entity.lo, entity.hi))) continue;
            Position position{};
            if (!getPosition(ids, entity, position)) continue;
            const auto distance = distanceBetween(origin, position);
            if (distance > static_cast<float>(radius) || !validNpc(ids, entity, local)) continue;
            if (std::any_of(working.begin(), working.end(), [entity](const auto& item) { return sameEntity(entity, item.entity); })) continue;
            const auto model = entityModel(ids, entity);
            if (model) working.push_back({entity, model, 0, distance});
        }
    }

    std::string finish(SessionIds& unique, uint64_t now, const std::string& session, const MakeupLock& lock = {}) {
        std::stable_sort(working.begin(), working.end(), [](const auto& left, const auto& right) {
            return left.distance < right.distance;
        });
        if (working.size() > NearbyLimit) {
            working.resize(NearbyLimit);
            limited = true;
        }
        published = working;
        std::string json = "{\"schema_version\":1,\"observed_at\":" + quote(timeUtc());
        json += ",\"session_id\":" + quote(session) + ",\"status\":" + quote(status);
        json += ",\"radius_m\":" + std::to_string(radius) + ",\"scan_limited\":";
        json += limited ? "true" : "false";
        json += ",\"makeup_lock\":" + lock.json() + ",\"npcs\":[";
        for (auto& npc : published) {
            npc.id = unique.forNpc(npc.entity, npc.model, now);
            if (json.back() == '}') json += ',';
            const auto fields = personFields(npc.id, npc.model, npc.distance);
            json += '{' + fields.substr(1) + '}';
        }
        return json + "]}";
    }
};

bool readerDirectory(std::wstring& directory) {
    wchar_t path[32768];
    const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (!length || length >= std::size(path)) return false;
    directory.assign(path, length);
    const auto slash = directory.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return false;
    directory.resize(slash);
    directory += L"\\shvi\\NpcTargetReader";
    if (CreateDirectoryW(directory.c_str(), nullptr)) return true;
    const auto attrs = GetFileAttributesW(directory.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
}

bool readFile(const std::wstring& path, std::string& data, DWORD maxBytes = MaximumFileSize, FILETIME* modified = nullptr) {
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    LARGE_INTEGER bytes{};
    DWORD read{};
    bool ok = false;
    if ((!modified || GetFileTime(file, nullptr, nullptr, modified)) &&
        GetFileSizeEx(file, &bytes) && bytes.QuadPart >= 0 && bytes.QuadPart <= maxBytes) {
        data.resize(static_cast<size_t>(bytes.QuadPart));
        ok = ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &read, nullptr) && read == data.size();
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

bool writeFile(const std::wstring& path, const std::string& data) {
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
    if (ok && closed && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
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
        if (!previous.first.empty() && previous != key) records.push_back(line);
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
    std::wstring latestPath, historyPath, nearbyPath, requestPath, radiusPath;
    std::wstring makeupRequestPath, makeupResultPath;
    std::string makeupPending;
    std::string latest, nearbyPending, session;
    std::vector<std::string> historyPending;
    unsigned radius = DefaultRadius;
    bool latestPending{};

    void init(const std::wstring& directory) {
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

Store store;

bool gameHasFocus() {
    const HWND window = GetForegroundWindow();
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process == GetCurrentProcessId();
}

float targetDistance(const NativeIds& ids, shvi_entity_ref target) {
    Position origin{}, position{};
    if (!getPosition(ids, localPlayer(ids), origin) || !getPosition(ids, target, position)) {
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
        if (field.empty()) return false;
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

std::string readMakeup(const NativeIds& ids, const NearbyScan& nearby, const MakeupLock& lock,
                       const MakeupRequest& f, unsigned radius) {
    if (f[0] != store.session) return makeupResponse(f, "expired", "游戏会话已变更，请重新选择目标。");
    Target selected{};
    if (f[4] == "nearby") {
        for (const auto& npc : nearby.published) {
            if (f[1] == npcId(npc.id) && f[2] == modelHex(npc.model)) {
                selected = {npc.entity, npc.model, Source::NearbyRequest};
                break;
            }
        }
    } else if (f[4] == "lock") {
        if (lock.target.model && f[1] == npcId(lock.id) && f[2] == modelHex(lock.target.model) &&
            GetTickCount64() - lock.lastSeen <= 5000) selected = lock.target;
    } else return makeupResponse(f, "invalid", "无法识别妆容采集方式。");
    const auto local = localPlayer(ids);
    const auto available = [&]() {
        return !isEmpty(local) && validNpc(ids, selected.entity, local) &&
            entityModel(ids, selected.entity) == selected.model;
    };
    if (!selected.model || !available())
        return makeupResponse(f, "target_lost", "目标已离开或锁定已失效，请重新选择。");
    const auto distance = targetDistance(ids, selected.entity);
    if (!std::isfinite(distance)) return makeupResponse(f, "unavailable", "无法确认目标距离，请稍后再试。");
    if (distance > static_cast<float>(radius)) return makeupResponse(f, "out_of_range", "目标已超出采集范围。");
    makeup::Layers layers{};
    const auto result = makeup::snapshot(api, selected.entity, selected.model, layers);
    if (!available() || !sameEntity(localPlayer(ids), local) || result == NPC_APPEARANCE_TARGET_UNAVAILABLE ||
        result == NPC_APPEARANCE_TARGET_CHANGED)
        return makeupResponse(f, "target_lost", "目标或妆容已变动，请重新选择。");
    if (result != NPC_APPEARANCE_CAPTURED)
        return makeupResponse(f, "unavailable", npc_appearance_status_message(result));
    if (layers.ambiguous)
        return makeupResponse(f, "ambiguous", "同一妆容部位出现多个不同套件，请稍后再试。");
    const auto missing = std::count(layers.kit.begin(), layers.kit.end(), 0u);
    if (missing == static_cast<int>(layers.kit.size())) {
        if (layers.rejected) return makeupResponse(f, "unavailable", "妆容套件未通过实时校验，请稍后再试。");
        return makeupResponse(f, "none", "目标没有可采集的妆容。");
    }
    if (missing || layers.rejected) return makeupResponse(f, "partial",
        layers.rejected ? "只保留通过实时校验的妆容部位。" : "已采集目标当前佩戴的部分妆容。", layers);
    return makeupResponse(f, "captured", "已采集目标妆容。", layers);
}

bool captureMakeup(const NativeIds& ids, const NearbyScan& nearby, const MakeupLock& lock,
                   std::string& processed) {
    std::string request;
    FILETIME modified{}, current{};
    if (!readFile(store.makeupRequestPath, request, 180, &modified) || request.empty() || request == processed)
        return false;
    processed = request;
    MakeupRequest fields{};
    if (!parseRequest(request, fields)) return false;
    GetSystemTimeAsFileTime(&current);
    const auto ticks = [](FILETIME t) { return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    if (ticks(modified) > ticks(current) || ticks(current) - ticks(modified) > 150000000ULL) {
        store.makeupPending = makeupResponse(fields, "expired", "本次请求已过期，请重新采集。");
        return false;
    }
    store.refreshRadius();
    store.makeupPending = readMakeup(ids, nearby, lock, fields, store.radius);
    return fields[0] == store.session && (fields[4] == "nearby" || fields[4] == "lock");
}

bool captureRequest(const NativeIds& ids, const NearbyScan& nearby, const std::string& session,
                    std::string& processed) {
    std::string request;
    if (!readFile(store.requestPath, request, 160) || request.empty() || request == processed) return false;
    processed = request;
    std::array<std::string_view, 4> fields;
    if (!parseRequest(request, fields) || fields[0] != session) return false;
    for (const auto& npc : nearby.published) {
        if (fields[1] != npcId(npc.id) || fields[2] != modelHex(npc.model)) continue;
        if (!validNpc(ids, npc.entity, localPlayer(ids)) || entityModel(ids, npc.entity) != npc.model) return false;
        const auto distance = targetDistance(ids, npc.entity);
        store.refreshRadius();
        if (!std::isfinite(distance) || distance > static_cast<float>(store.radius)) return false;
        const auto capture = captureTarget({npc.entity, npc.model, Source::NearbyRequest}, npc.id, distance,
                                           session, std::string(fields[3]));
        store.latest = capture.json(false, capture.capturedAt);
        store.latestPending = true;
        store.record(store.latest);
        return true;
    }
    return false;
}

void drawHint(uint64_t native, const std::string& text) {
    if (!native || text.empty()) return;
    call(native, shvi_p2u(text.c_str()), shvi_f2u(0.98f), shvi_f2u(0.10f), shvi_f2u(0.36f), 0, 0xFFFFFFFFU, 2);
}

void run(void*) {
    if (api->game_build() != SupportedBuild) {
        api->log("NpcTargetReader: this reader supports Xbox Series title 1.0.2.1 (1794606036).");
        return;
    }
    std::wstring directory;
    if (!readerDirectory(directory)) {
        api->log("NpcTargetReader: could not open shvi\\NpcTargetReader for snapshots.");
        return;
    }
    store.init(directory);
    store.session = timeUtc();
    store.refreshRadius();
    store.flush();
    const auto ids = resolveNatives();
    if (!ids.playerPed || !ids.entityExists || !ids.entityIsPed || !ids.entityIsPlayer || !ids.entityIsHuman || !ids.entityModel) {
        api->log("NpcTargetReader: required target/model natives are unavailable on this ScriptHook VI host.");
        store.nearbyPending = store.emptyNearby("unavailable");
        store.flush();
        return;
    }
    api->log("NpcTargetReader: ready. Live appearance uses the read-only 1.0.2.1 MetaPed layout.");

    CaptureChord chord{};
    StableTarget stable{};
    Target active{};
    Capture capture{};
    AppearanceRetry appearanceRetry{};
    SessionIds unique;
    NearbyScan nearby;
    MakeupLock makeupLock;
    uint64_t nextMakeup{};
    bool suppressAuto{};
    uint64_t activeId{}, nextPoll{}, nextHeartbeat{}, nextFlush{}, hintUntil{}, nextNearby{}, nextRequest{};
    std::string hint, processed, processedMakeup;
    for (;;) {
        const auto now = GetTickCount64();
        if (now >= nextPoll) {
            nextPoll = now + PollMs;
            const bool focused = gameHasFocus();
            const bool right = focused && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
            const bool modifier = right && (GetAsyncKeyState('Z') & 0x8000) != 0;
            const auto next = chord.sample(ids, focused, right, modifier);
            const bool confirmed = stable.update(next, now);
            if (active.model && !(next == active)) {
                if (appearanceRetry.pending()) store.record(capture.json(false, capture.capturedAt));
                appearanceRetry = {};
                active = {};
                hintUntil = 0;
                store.historical();
                nextFlush = now;
            }
            const bool resuming = chord.active && !active.model && next.model && next == makeupLock.target &&
                now - makeupLock.lastSeen <= 5000;
            if (!resuming) makeupLock.update(chord.active, active, activeId, now);
            if (!chord.active) suppressAuto = false;
            if (now >= nextMakeup || (chord.active && !active.model && !suppressAuto)) {
                nextMakeup = now + 200;
                if (captureMakeup(ids, nearby, makeupLock, processedMakeup) && chord.active && !active.model)
                    suppressAuto = true;
                if (!store.makeupPending.empty()) nextFlush = now;
            }
            if (confirmed && !active.model && !suppressAuto) {
                active = next;
                activeId = unique.forNpc(active.entity, active.model, now);
                makeupLock.update(chord.active, active, activeId, now);
                capture = captureTarget(active, activeId, targetDistance(ids, active.entity), store.session);
                appearanceRetry.start(capture.appearanceStatus, now);
                if (!appearanceRetry.pending()) store.record(capture.json(false, capture.capturedAt));
                nextHeartbeat = now;
                hint = "NPC  " + modelHex(active.model);
                hintUntil = now + HintMs;
            } else if (confirmed && active.model && next == active && appearanceRetry.due(now)) {
                capture = captureTarget(active, activeId, targetDistance(ids, active.entity), store.session);
                appearanceRetry.advance(capture.appearanceStatus, now);
                if (!appearanceRetry.pending()) store.record(capture.json(false, capture.capturedAt));
                nextHeartbeat = now;
            }
            if (active.model && now >= nextHeartbeat) {
                store.latest = capture.json(true, timeUtc());
                store.latestPending = true;
                nextHeartbeat = now + HeartbeatMs;
                nextFlush = now;
            }
            if (focused && !chord.active && now >= nextRequest) {
                nextRequest = now + 250;
                if (captureRequest(ids, nearby, store.session, processed)) nextFlush = now;
            }
        }
        if (!nearby.busy() && now >= nextNearby) {
            nextNearby = now + NearbyRefreshMs;
            store.refreshRadius();
            nearby.begin(ids, store.radius);
            if (!nearby.busy()) store.nearbyPending = nearby.finish(unique, now, store.session, makeupLock);
        }
        if (nearby.busy()) {
            nearby.step(ids);
            if (!nearby.busy()) store.nearbyPending = nearby.finish(unique, now, store.session, makeupLock);
        }
        if ((store.latestPending || !store.historyPending.empty() || !store.nearbyPending.empty() ||
             !store.makeupPending.empty()) && now >= nextFlush) {
            store.flush();
            nextFlush = now + 250;
        }
        if (now < hintUntil) drawHint(ids.drawText, hint);
        api->script_wait(now < hintUntil || nearby.busy() ? 0 : static_cast<uint32_t>(PollMs));
    }
}

}  // namespace

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* host) {
    if (!host || host->abi_major != SHVI_ABI_MAJOR || !SHVI_API_HAS(host, native_exists)) return SHVI_E_ABI_MISMATCH;
    if (!host->log || !host->game_build || !host->script_register || !host->script_wait || !host->native_init ||
        !host->native_push64 || !host->native_call || !host->native_exists) return SHVI_E_UNSUPPORTED;
    api = host;
    return api->script_register(SHVI_THIS_MODULE, run, nullptr);
}

extern "C" SHVI_PLUGIN_EXPORT void shvi_plugin_unload() {
    store.historical();
    if (!store.session.empty()) store.nearbyPending = store.emptyNearby("inactive");
    store.flush();
}
