#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "../story.hpp"

#include "makeup.hpp"
#include "catalog-kits.hpp"
#include "protocol.hpp"
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <unordered_map>

namespace makeup {

constexpr uint32_t Build = 1794606036u;
constexpr uint32_t ImageSize = 184995840u;
constexpr uint64_t Lucia = 0x6B13B6B43F959856ull;
constexpr uint32_t KitRef = 0x44E21C90u;

inline int expectedMemoryFault(DWORD code) {
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR ||
           code == EXCEPTION_ILLEGAL_INSTRUCTION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

inline bool readBytes(uintptr_t address, void* output, size_t size) {
    MEMORY_BASIC_INFORMATION page{};
    if (address < 0x10000 || !VirtualQuery(reinterpret_cast<void*>(address), &page, sizeof page) ||
        page.State != MEM_COMMIT || (page.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    const auto start = reinterpret_cast<uintptr_t>(page.BaseAddress);
    if (address < start || address - start >= page.RegionSize ||
        size > page.RegionSize - (address - start)) return false;
    __try {
        std::memcpy(output, reinterpret_cast<const void*>(address), size);
        return true;
    } __except(expectedMemoryFault(GetExceptionCode())) {
        return false;
    }
}

template<class T> bool read(uintptr_t address, T& output) {
    return readBytes(address, &output, sizeof output);
}

inline bool textAt(uintptr_t address, std::initializer_list<uint8_t> pattern) {
    uint8_t found[24]{};
    return pattern.size() <= sizeof found && readBytes(address, found, pattern.size()) &&
           std::memcmp(found, pattern.begin(), pattern.size()) == 0;
}

inline bool executable(uintptr_t address) {
    MEMORY_BASIC_INFORMATION page{};
    return VirtualQuery(reinterpret_cast<const void*>(address), &page, sizeof page) &&
           page.State == MEM_COMMIT && !(page.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
           (page.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

inline bool imageAt(uintptr_t address) {
    uint16_t dos{};
    uint32_t offset{}, signature{}, timestamp{}, size{};
    return read(address, dos) && dos == 0x5A4D &&
           read(address + 0x3C, offset) && offset >= 0x40 && offset < 0x1000 &&
           read(address + offset, signature) && signature == 0x4550 &&
           read(address + offset + 8, timestamp) && timestamp == Build &&
           read(address + offset + 80, size) && size == ImageSize;
}

inline bool foreground() {
    const auto window = GetForegroundWindow();
    DWORD pid{};
    return window && !IsIconic(window) && GetWindowThreadProcessId(window, &pid) &&
           pid == GetCurrentProcessId();
}

inline bool nativeHandler(uintptr_t address, uint64_t hash) {
    uint8_t code[48]{};
    if (!executable(address) || !readBytes(address, code, sizeof code)) return false;
    for (size_t offset = 0; offset + 4 <= 32; ++offset) {
        if (std::memcmp(code + offset, "\x83\x79\x10\x00", 4) != 0) continue;
        for (size_t jump = offset + 4; jump + 6 <= sizeof code && jump < offset + 16; ++jump) {
            uintptr_t target{};
            if (code[jump] == 0x78)
                target = address + jump + 2 + static_cast<int8_t>(code[jump + 1]);
            if (code[jump] == 0x0F && code[jump + 1] == 0x88) {
                int32_t delta{};
                std::memcpy(&delta, code + jump + 2, sizeof delta);
                target = address + jump + 6 + delta;
            }
            if (!target) continue;
            uint8_t branch[32]{};
            if (!readBytes(target, branch, sizeof branch)) return false;
            for (size_t i = 0; i + 10 <= sizeof branch; ++i) {
                uint64_t key{};
                if (branch[i] != 0x48 || branch[i + 1] < 0xB8 || branch[i + 1] > 0xBF) continue;
                std::memcpy(&key, branch + i + 2, sizeof key);
                if (key == hash) return true;
            }
            return false;
        }
        return false;
    }
    return false;
}

enum EngineCall {
    Category, Collection, Copy, Insert, Remove, Appearance, Loaded, Apply, Release,
    RemoveWorn, ItemInfo, ReleaseModelLook, EngineCount
};
enum class Dispatch { Skipped, Interrupted, Completed };
struct EngineSite { const char* name; uintptr_t offset; uint64_t hash; };
inline constexpr EngineSite sites[] = {
    {"_GET_KIT_CATEGORY", 0x03E862D0, 0xDD880D8F2B9452E2ull},
    {"_REQUEST_OUTFIT_COLLECTION", 0x03E8F4A0, 0xF3C87E2F9F2FF6B1ull},
    {"_COPY_PED_OUTFIT_TO_COLLECTION", 0x03E83710, 0xB50C7619AE6B8700ull},
    {"_INSERT_OUTFIT_COLLECTION_ITEM", 0x03E82810, 0x702229C7017811F7ull},
    {"_REMOVE_OUTFIT_COLLECTION_ITEM", 0x03E8F0B0, 0x015459341C6A1F83ull},
    {"_GET_APPEARANCE_OF_OUTFIT_COLLECTION", 0x03E84BB0, 0xAFA09F8BEEEE7FB7ull},
    {"_HAS_OUTFIT_REQUEST_LOADED", 0x03E89020, 0xFCB8DFE9665755DBull},
    {"_APPLY_INVENTORY_ITEM_TO_PED", 0x03E82A30, 0x33E80177B03DA5B6ull},
    {"_RELEASE_OUTFIT_COLLECTION", 0x03E8EE50, 0x8D7FC24751107432ull},
    {"_REMOVE_OUTFIT_KIT_FROM_PED", 0x03E8F1D0, 0xD91AA37E72B91618ull},
    {"ITEMDATABASE_FILLOUT_ITEM_INFO", 0x03E8CF10, 0x4023EC4D016F5443ull},
    {"_RELEASE_OUTFIT_REQUEST", 0x03E8EEA0, 0x73D9CF64D8561193ull},
};
static_assert(std::size(sites) == EngineCount);
inline constexpr uint8_t widths[]{1, 0, 3, 2, 2, 1, 2, 5, 1, 3, 3, 2};
static_assert(std::size(widths) == EngineCount);

template<class Result, class Function, class... Args>
bool guardedCall(Result& value, Function function, Args... args) {
    __try {
        value = function(args...);
        return true;
    } __except(expectedMemoryFault(GetExceptionCode())) {
        return false;
    }
}

template<class Function, class... Args>
bool guardedAction(Function function, Args... args) {
    __try {
        function(args...);
        return true;
    } __except(expectedMemoryFault(GetExceptionCode())) {
        return false;
    }
}

struct Request {
    uint64_t lo{};
    uint32_t hi{};
    explicit operator bool() const { return lo || hi; }
    bool operator==(const Request&) const = default;
};

struct Ped {
    nn::Entity ref{};
    uintptr_t object{};
    uint32_t wearer{};
    explicit operator bool() const { return object != 0; }
    bool operator==(const Ped& rhs) const {
        return ref.lo == rhs.ref.lo && ref.hi == rhs.ref.hi && object == rhs.object && wearer == rhs.wearer;
    }
};

struct Snapshot {
    Kits cosmetics;
    std::vector<uint32_t> clothing;
    std::vector<uint32_t> otherParts;
    Kits unknownNative;
    std::vector<std::array<uint32_t, 5>> variants;
    bool operator==(const Snapshot&) const = default;
    bool sameNonMakeup(const Snapshot& other) const {
        return clothing == other.clothing && otherParts == other.otherParts &&
               unknownNative == other.unknownNative && variants == other.variants;
    }
    void add(Kit kit, bool loose) {
        if (cosmetic(kit)) cosmetics.push_back(kit);
        else {
            if (nativeOnly(kit.category)) unknownNative.push_back(kit);
            (loose ? otherParts : clothing).push_back(kit.key);
        }
    }
};

// Same bounds and state mirrors as the studio's read-only wardrobe view.
// A busy, truncated or changing list is never a usable preimage for restore.
struct WardrobeRows {
    struct Row {
        uint32_t key{}, category{}, variant{}, worn{}, mirror{};
        bool operator==(const Row&) const = default;
    };
    std::array<Row, 128> kits{};
    std::array<uint32_t, 256> parts{};
    uint32_t count{}, extras{};
    bool operator==(const WardrobeRows&) const = default;

    bool sample(uintptr_t list) {
        uint8_t busy{};
        uintptr_t loose{};
        if (!read(list + 0x288, busy) || busy || !read(list + 0x98, count) || !count ||
            count > kits.size() || !read(list + 0x1FC, extras) || extras > parts.size() ||
            (extras && (!read(list + 0x200, loose) || !loose))) return false;
        for (uint32_t i = 0; i < count; ++i) {
            uintptr_t block{}, def{}, record{};
            auto& row = kits[i];
            if (!read(list + 0xA0 + (i/3)*8, block) || !block ||
                !read(block + (i%3)*0x28, def) || !def ||
                !read(block + (i%3)*0x28 + 8, record) ||
                !read(def + 0x50, row.key) || !row.key || row.key == UINT32_MAX ||
                !read(def + 0x54, row.category) || !read(def + 0x3c, row.variant) ||
                (record && (!read(record, row.worn) || !read(record + 8, row.mirror)))) return false;
        }
        for (uint32_t i = 0; i < extras; ++i) {
            uintptr_t part{};
            if (!read(loose + i*8, part) || !part || !read(part, parts[i]) ||
                !parts[i] || parts[i] == UINT32_MAX) return false;
        }
        return read(list + 0x288, busy) && !busy;
    }

    bool classify(Snapshot& found) const {
        for (uint32_t i = 0; i < count; ++i) {
            const auto& row = kits[i];
            const Kit kit{row.key, row.category};
            if (cosmetic(kit)) {
                // Only the default kit state can be reconstructed by collection insertion.
                if (row.worn != row.key || row.variant != KitRef || row.mirror != row.variant) return false;
            } else {
                found.variants.push_back({row.key,row.category,row.variant,row.worn,row.mirror});
            }
            found.add(kit, false);
        }
        std::sort(found.variants.begin(), found.variants.end());
        return true;
    }
};

// One summary on completion, never a log per poll or per game frame.
struct LoadTrace {
    uint64_t started{};
    const char* phase{"candidate"};
    const char* reason{"begin"};
    uint32_t key{}, actual{}, expected{}, collection{};
    unsigned samples{}, unavailable{}, drift{}, beforeCount{}, wantedCount{}, seenCount{};
    uint32_t missing{}, extra{}, clothingBefore{}, clothingNow{}, partBefore{}, partNow{};
    bool restore{};

    static void difference(const std::vector<uint32_t>& a, const std::vector<uint32_t>& b,
                           uint32_t& removed, uint32_t& added) {
        auto pair = std::mismatch(a.begin(), a.end(), b.begin(), b.end());
        removed = pair.first == a.end() ? 0 : *pair.first;
        added = pair.second == b.end() ? 0 : *pair.second;
    }

    template<class Wardrobe>
    void sample(const Wardrobe& before, const Wardrobe& current, const Kits& goal, bool changed) {
        ++samples;
        beforeCount = before.cosmetics.size();
        wantedCount = goal.size();
        seenCount = current.cosmetics.size();
        missing = extra = 0;
        for (auto kit : goal)
            if (!contains(current.cosmetics, kit)) { missing = kit.key; break; }
        for (auto kit : current.cosmetics)
            if (!contains(goal, kit)) { extra = kit.key; break; }
        if (changed) {
            ++drift;
            if constexpr (requires { current.clothing; current.otherParts; }) {
                difference(before.clothing, current.clothing, clothingBefore, clothingNow);
                difference(before.otherParts, current.otherParts, partBefore, partNow);
            }
        }
    }

    void detail(const char* why, uint32_t id = 0, uint32_t got = 0, uint32_t want = 0) {
        reason = why;
        key = id;
        actual = got;
        expected = want;
    }
    void stage(const char* name, uint32_t id = 0) {
        phase = name;
        collection = id;
        detail("begin");
    }
    void format(char* line, size_t size, const live::Command& command, live::Result result, uint64_t now) const {
        std::snprintf(line, size, "NuanNuanLiveMakeup: nonce=%016llX op=%u item=%08X result=%d "
                      "stage=%s detail=%s key=%08X value=%08X expected=%08X collection=%08X elapsed_ms=%llu "
                      "read=%u busy=%u changed=%u makeup_before_goal_seen=%u/%u/%u missing=%08X extra=%08X "
                      "kit_diff=%08X/%08X part_diff=%08X/%08X restore=%d",
                      static_cast<unsigned long long>(command.nonce), static_cast<unsigned>(command.operation),
                      command.item, static_cast<int>(result), phase, reason, key, actual, expected, collection,
                      static_cast<unsigned long long>(now - started), samples, unavailable, drift, beforeCount,
                      wantedCount, seenCount, missing, extra, clothingBefore, clothingNow, partBefore, partNow, restore);
    }
};

template<class CategoryOf>
Kits decodeLook(uint32_t item, uint64_t named, uintptr_t row, CategoryOf categoryOf, LoadTrace& trace) {
    auto fail = [&](const char* reason, uint32_t id, uint32_t value = 0, uint32_t expected = 0) -> Kits {
        trace.detail(reason, id, value, expected);
        return {};
    };
    const auto look = std::ranges::find(NativeLooks, item, &CatalogLook::item);
    if (look == std::end(NativeLooks)) return fail("unknown-item", item);
    if (named >> 32) return fail("item-ref-tag", item, static_cast<uint32_t>(named >> 32));
    if (named != item) return fail("item-ref-key", item, static_cast<uint32_t>(named), item);
    if (look->direct == bool(row)) return fail("outfit-row-present", item, bool(row), !look->direct);
    uint32_t count{1};
    uintptr_t items{};
    if (row) {
        uint32_t rowKey{}, capacity{};
        if (!read(row, rowKey) || rowKey != item) return fail("row-key", item, rowKey, item);
        // 141d8e120 reads the number of used references at +3c, not the +38 allocation.
        if (!read(row + 0x3c, count) || count != look->count)
            return fail("row-count", item, count, look->count);
        if (!read(row + 0x38, capacity) || capacity < count || capacity > 16)
            return fail("row-capacity", item, capacity, count);
        if (!read(row + 0x40, items) || !items) return fail("row-elements", item);
    }
    Kits kits;
    for (uint32_t i = 0; i < count; ++i) {
        uint64_t ref = named;
        if (row && !read(items + i * 8, ref)) return fail("row-element-read", item, i);
        const auto id = static_cast<uint32_t>(ref);
        if (row && ref >> 32 != KitRef) return fail("kit-tag", id, static_cast<uint32_t>(ref >> 32), KitRef);
        const auto end = look->kits + look->count;
        const auto expected = std::find_if(look->kits, end, [id](Kit kit) { return kit.key == id; });
        if (expected == end) return fail("kit-not-in-item", id, i);
        if (contains(kits, *expected)) return fail("duplicate-kit", id, i);
        const auto type = categoryOf(id);
        if (type != expected->category || !cosmetic({id, type}))
            return fail("kit-category", id, type, expected->category);
        kits.push_back({id, type});
    }
    normalize(kits);
    return kits;
}

class Game {
    static constexpr uintptr_t Wearer = 0x00FE83B0;
    static constexpr uintptr_t FindOutfit = 0x03E22FC0;
    static constexpr uintptr_t LoadCollection = 0x027993D0;
    static constexpr uintptr_t ModelInfo = 0x00FB4C70;
    static constexpr uintptr_t ModelOutfit = 0x027946F0;
    static constexpr uintptr_t LoadModelOutfit = 0x007A0E80;
    uintptr_t image_{};
    bool donorSupported_{};
    bool cameraLayout_{};
    mutable bool faulted_{};
    mutable std::unordered_map<uint32_t, uint32_t> categories_;

    struct Context {
        uint64_t* args;
        uint64_t* result;
        int32_t count;
        int32_t reserved;
    };
    using Handler = void (*)(Context*);

    bool guard(bool ok) const {
        if (!ok && !faulted_) {
            faulted_ = true;
            nn::log("NuanNuanLiveMakeup: native fault trapped. Further engine writes disabled.");
        }
        return ok;
    }

public:
    mutable LoadTrace trace{};
    void report(const live::Command& command, live::Result result) const {
        char line[640]{};
        trace.format(line, sizeof line, command, result, GetTickCount64());
        nn::log(line);
    }

    bool bind() {
        image_ = nn::image();
        if (!image_ || !imageAt(image_) || !executable(image_ + Wearer) ||
            !executable(image_ + FindOutfit) || !executable(image_ + LoadCollection) ||
            !textAt(image_ + Wearer, {0x89,0xC8,0x25,0x00,0x00,0x3E,0x00,0x3D,0x00,0x00,0x06,0x00}) ||
            !textAt(image_ + FindOutfit, {0x56,0x57,0x53,0x80,0x79,0x28,0x01,0x0F,0x85,0xB1,0x00,0x00,0x00}) ||
            !textAt(image_ + LoadCollection, {0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x98,0x00,0x00,0x00,0x89,0xCE,0x48,0x8D,0x0D}))
            return false;
        for (const auto& site : sites) {
            if (!nativeHandler(image_ + site.offset, site.hash)) {
                nn::log(site.name);
                return false;
            }
        }
        donorSupported_ =
            executable(image_ + ModelInfo) && executable(image_ + ModelOutfit) && executable(image_ + LoadModelOutfit) &&
            textAt(image_ + ModelInfo, {0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x8B,0x3D}) &&
            textAt(image_ + ModelOutfit, {0x56,0x48,0x83,0xEC,0x20,0x48,0x89,0xCE,0x48,0xB8}) &&
            textAt(image_ + LoadModelOutfit, {0x56,0x57,0x48,0x83,0xEC,0x78,0x4C,0x89,0xC8,0x4C,0x8B,0x8C,0x24});
        // Same scene director getters and state fields as the supported 038/Studio renderers.
        cameraLayout_ = textAt(image_ + 0x4E74840, {0x48,0x8B,0x05,0x69,0xCC,0xA4,4,0xC3}) &&
                        textAt(image_ + 0x4E74850, {0x48,0x8B,0x05,0x61,0xCC,0xA4,4,0xC3}) &&
                        textAt(image_ + 0x04F6210, {0x48,0x8B,0x05,0xA9,0xB2,0x3C,9,0xC3});
        return cameraLayout_;
    }
    bool donorSupported() const { return donorSupported_; }

    live::Reason sceneCheck() const {
        if (!cameraLayout_) return live::Reason::Native;
        for (const auto offset : {0x98C14B0, 0x98C14B8, 0x98C14C0}) {
            uintptr_t director{};
            uint8_t inactive{};
            uint32_t phase{};
            if (!read(image_ + offset, director)) return live::Reason::Native;
            if (!director) continue;
            if (!read(director + 606, inactive) || !read(director + 600, phase)) return live::Reason::Native;
            if (!inactive && phase < 3) return live::Reason::Camera;
        }
        return live::Reason::Ready;
    }

    std::array<uint64_t, 2> call(EngineCall native, std::initializer_list<uint64_t> args = {},
                                 Dispatch* dispatch = nullptr) const {
        if (dispatch) *dispatch = Dispatch::Skipped;
        if (faulted_ || !nn::valid() || native >= EngineCount || args.size() != widths[native]) return {};
        const auto& site = sites[native];
        if (!guard(nativeHandler(image_ + site.offset, site.hash))) return {};
        uint64_t input[8]{}, output[8]{};
        std::copy(args.begin(), args.end(), input);
        Context call{input, output, static_cast<int32_t>(args.size()), 0};
        if (!nn::valid()) return {};
        if (dispatch) *dispatch = Dispatch::Interrupted;
        if (!guard(guardedAction(reinterpret_cast<Handler>(image_ + site.offset), &call)) ||
            !nn::valid()) return {};
        if (dispatch) *dispatch = Dispatch::Completed;
        return {output[0], output[1]};
    }
    bool healthy() const { return !faulted_; }
    void reset() { categories_.clear(); }

    static Ped lucia(nn::Entity ref, uintptr_t object, live::Reason& reason) {
        uintptr_t model{};
        uint64_t hash{};
        uint32_t wearer{};
        reason = live::Reason::NoPlayer;
        if (!ref.lo) return {};
        reason = live::Reason::Object;
        if (!object || !read(object + 0x20, model) || !read(model + 0x60, hash)) return {};
        reason = live::Reason::NotLucia;
        if (hash != Lucia) return {};
        reason = live::Reason::Wearer;
        if (!read(object + 0x9C, wearer) || (wearer & 0x3e0000u) != 0x60000u ||
            (wearer & 0x1ffffu) == 0x1ffffu) return {};
        reason = live::Reason::Ready;
        return {ref, object, wearer};
    }

    uint32_t liveCategory(uint32_t id) const {
        return static_cast<uint32_t>(call(Category, {id})[0]);
    }
    uint32_t category(uint32_t id) const {
        const auto known = categories_.find(id);
        if (known != categories_.end()) return known->second;
        const auto type = liveCategory(id);
        // A zero result can mean the game's resources have not arrived yet.
        if (type && categories_.size() < 8192) categories_.emplace(id, type);
        return type;
    }

    uintptr_t wardrobe(Ped who) const {
        uintptr_t resolved{}, local{}, owner{};
        if (faulted_ || !nn::valid() || !who || !nn::localActor(who.ref) ||
            !read(image_ + 0x0AB56E38, local) || local != who.object ||
            !guard(guardedCall(resolved, reinterpret_cast<uintptr_t (*)(uint32_t)>(image_ + Wearer), who.wearer)) ||
            !resolved || !read(resolved + 8, owner) || (owner & ~uintptr_t{15}) != who.object || !nn::valid()) return 0;
        return resolved + 0xC8;
    }

    bool snapshot(Ped who, Snapshot& out, live::Reason* failure = nullptr) const {
        if (failure) *failure = live::Reason::Wardrobe;
        const auto list = wardrobe(who);
        WardrobeRows first{}, second{};
        if (!list || !first.sample(list)) return false;
        if (failure) *failure = live::Reason::SnapshotFailed;
        Snapshot found;
        if (!first.classify(found)) return false;
        for (const auto kit : found.cosmetics) {
            if (liveCategory(kit.key) != kit.category) return false;
        }
        for (uint32_t i = 0; i < first.extras; ++i) {
            const auto id = first.parts[i];
            found.add({id, category(id)}, true);
        }
        if (wardrobe(who) != list || !second.sample(list) || first != second || wardrobe(who) != list) return false;
        normalize(found.cosmetics);
        normalize(found.unknownNative);
        std::sort(found.clothing.begin(), found.clothing.end());
        std::sort(found.otherParts.begin(), found.otherParts.end());
        if (faulted_ || !nn::valid() || found.clothing.empty() || found.cosmetics.size() > 32) return false;
        out = std::move(found);
        if (failure) *failure = live::Reason::Ready;
        return true;
    }

    Kits candidate(uint32_t item) const {
        alignas(16) uint64_t info[32]{};
        trace.detail("item-info", item);
        if (!(call(ItemInfo, {item, reinterpret_cast<uintptr_t>(info), 0})[0] & 0xFF)) return {};
        trace.detail("outfit-table", item);
        uintptr_t table{};
        if (!read(image_ + 0x0AB56730, table) || !table) return {};
        uintptr_t row{};
        trace.detail("outfit-lookup", item);
        if (!nn::valid() || !guard(guardedCall(row, reinterpret_cast<uintptr_t (*)(uintptr_t, uint32_t)>(image_ + FindOutfit),
                              table, item))) return {};
        return decodeLook(item, info[3], row, [this](uint32_t id) { return liveCategory(id); }, trace);
    }

    uint32_t collection(Ped who, const Snapshot& before, const Kits& desired) const {
        if (!writable(who)) return 0;
        for (auto unknown : before.unknownNative)
            if (std::ranges::find(desired, unknown.category, &Kit::category) != desired.end()) {
                trace.detail("unknown-worn-kit-in-slot", unknown.key, unknown.category);
                return 0;
            }
        const auto id = static_cast<uint32_t>(call(Collection)[0]);
        trace.collection = id;
        if (!id || (id & 0xffffu) == 0xffffu) {
            trace.detail("collection-id", id);
            return 0;
        }
        if (!(call(Copy, {who.ref.lo, who.ref.hi, id})[0] & 0xFF)) {
            trace.detail("copy-wearer", who.wearer);
            releaseCollection(id);
            return 0;
        }
        for (const auto& remove : outside(before.cosmetics, desired)) {
            // Copy may omit a transient loose layer. A confirmed surplus can later be removed from the wearer.
            const auto actual = liveCategory(remove.key);
            if (!cosmetic(remove) || actual != remove.category) {
                trace.detail("remove-category", remove.key, actual, remove.category);
                releaseCollection(id);
                return 0;
            }
            call(Remove, {id, remove.key});
        }
        for (const auto& addition : outside(desired, before.cosmetics)) {
            const auto actual = liveCategory(addition.key);
            if (!cosmetic(addition) || actual != addition.category) {
                trace.detail("insert-category", addition.key, actual, addition.category);
                releaseCollection(id);
                return 0;
            }
            if (!(call(Insert, {id, (static_cast<uint64_t>(KitRef) << 32) | addition.key})[0] & 0xFF)) {
                trace.detail("insert-rejected", addition.key, actual);
                releaseCollection(id);
                return 0;
            }
        }
        alignas(32) const uint8_t loaded[32]{}, failed[32]{};
        bool accepted{};
        if (faulted_ || !nn::valid() || !guard(guardedCall(accepted,
                reinterpret_cast<bool (*)(uint32_t, uint8_t, const void*, const void*)>(image_ + LoadCollection),
                id, static_cast<uint8_t>(6), loaded, failed)) || !accepted) {
            trace.detail(faulted_ ? "load-fault" : "load-rejected", id);
            releaseCollection(id);
            return 0;
        }
        return id;
    }

    Request request(uint32_t id) const {
        if (!id) return {};
        const auto value = call(Appearance, {id});
        return {value[0], static_cast<uint32_t>(value[1])};
    }

    bool loaded(Request request) const { return request && (call(Loaded, {request.lo, request.hi})[0] & 0xFF); }
    bool writable(Ped who) const {
        uint8_t busy{};
        const auto list = wardrobe(who);
        return list && read(list + 0x288, busy) && !busy && foreground() &&
               sceneCheck() == live::Reason::Ready && nn::valid();
    }
    bool apply(Ped target, Request request, Dispatch& dispatch) const {
        dispatch = Dispatch::Skipped;
        return loaded(request) && writable(target) &&
               (call(Apply, {target.ref.lo, target.ref.hi, request.lo, request.hi, 0}, &dispatch)[0] & 0xFF);
    }
    bool remove(Ped who, Kit kit) const {
        if (!cosmetic(kit) || liveCategory(kit.key) != kit.category || !writable(who)) return false;
        Dispatch dispatch{};
        call(RemoveWorn, {who.ref.lo, who.ref.hi, kit.key}, &dispatch);
        return dispatch == Dispatch::Completed;
    }
    void releaseCollection(uint32_t id) const { if (id) call(Release, {id}); }

    Request donor(uint64_t model) const {
        if (faulted_ || !nn::valid() || !donorSupported_ || !model) return {};
        uintptr_t info{};
        if (!guard(guardedCall(info, reinterpret_cast<uintptr_t (*)(uint64_t)>(image_ + ModelInfo), model)))
            return {};
        uint32_t count{}, outfit{};
        uintptr_t rows{};
        if (!info || !read(info + 4, count) || !count || count > 4096 ||
            !read(info + 8, rows) || !read(rows, outfit) || !outfit) return {};
        Request id{};
        Request* result{};
        if (!nn::valid() || !guard(guardedCall(result,
                reinterpret_cast<Request* (*)(Request*, uint64_t, uint32_t)>(image_ + ModelOutfit), &id, model, outfit))
            || !id) return {};
        alignas(32) uint8_t position[32]{}, done[32]{}, fail[32]{};
        Request taken{};
        if (!nn::valid() || !guard(guardedCall(result,
                reinterpret_cast<Request* (*)(Request*, const Request*, uint8_t, const void*, const void*, const void*)>(
                    image_ + LoadModelOutfit), &taken, &id, static_cast<uint8_t>(6), position, done, fail)))
            return {};
        if (taken == id) return taken;
        releaseDonor(taken);
        return {};
    }
    void releaseDonor(Request request) const { if (request) call(ReleaseModelLook, {request.lo, request.hi}); }
};
} // namespace makeup
