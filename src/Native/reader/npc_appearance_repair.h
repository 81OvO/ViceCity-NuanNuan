#ifndef VODKA_NPC_APPEARANCE_REPAIR_H
#define VODKA_NPC_APPEARANCE_REPAIR_H

#include <npc_appearance.h>
#include <windows.h>
#include <cstring>

enum NpcAppearanceStatus {
    NPC_APPEARANCE_CAPTURED,
    NPC_APPEARANCE_HOST_UNAVAILABLE,
    NPC_APPEARANCE_WRONG_BUILD,
    NPC_APPEARANCE_TARGET_UNAVAILABLE,
    NPC_APPEARANCE_TITLE_UNVERIFIED,
    NPC_APPEARANCE_OWNER_UNAVAILABLE,
    NPC_APPEARANCE_NO_COMPONENTS,
    NPC_APPEARANCE_LAYOUT_INVALID,
    NPC_APPEARANCE_TARGET_CHANGED
};

enum NpcAppearanceItemKind { NPC_APPEARANCE_KIT, NPC_APPEARANCE_PART };

struct NpcAppearanceItem {
    NpcAppearanceItemKind kind;
    uint32_t kit, item_id, state, category, pack;
    bool state_known, key_known;
    uint8_t raw_key[12];
};

constexpr size_t NPC_APPEARANCE_MAX_ITEMS = 128 + 256;

struct NpcAppearance {
    size_t count;
    bool parts_complete;
    NpcAppearanceItem items[NPC_APPEARANCE_MAX_ITEMS];
};

inline const char* npc_appearance_status_code(NpcAppearanceStatus status)
{
    switch (status) {
    case NPC_APPEARANCE_CAPTURED: return nullptr;
    case NPC_APPEARANCE_HOST_UNAVAILABLE: return "entity_api_unavailable";
    case NPC_APPEARANCE_WRONG_BUILD: return "unsupported_build";
    case NPC_APPEARANCE_TARGET_UNAVAILABLE: return "target_unavailable";
    case NPC_APPEARANCE_TITLE_UNVERIFIED: return "image_unverified";
    case NPC_APPEARANCE_OWNER_UNAVAILABLE: return "wardrobe_owner_unverified";
    case NPC_APPEARANCE_NO_COMPONENTS: return "wardrobe_empty";
    case NPC_APPEARANCE_LAYOUT_INVALID: return "wardrobe_unreadable";
    case NPC_APPEARANCE_TARGET_CHANGED: return "target_changed";
    }
    return "unknown";
}

inline const char* npc_appearance_status_message(NpcAppearanceStatus status)
{
    switch (status) {
    case NPC_APPEARANCE_CAPTURED: return nullptr;
    case NPC_APPEARANCE_HOST_UNAVAILABLE: return "当前 ScriptHook VI 未提供实体查询接口。";
    case NPC_APPEARANCE_WRONG_BUILD: return "外观读取仅支持已验证的游戏版本 1.0.2.1。";
    case NPC_APPEARANCE_TARGET_UNAVAILABLE: return "目标已离开或模型已变更，请重新锁定。";
    case NPC_APPEARANCE_TITLE_UNVERIFIED: return "无法确认目标所在游戏映像的版本和布局。";
    case NPC_APPEARANCE_OWNER_UNAVAILABLE: return "未能确认目标衣柜归属，请重新锁定。";
    case NPC_APPEARANCE_NO_COMPONENTS: return "目标外观暂未载入，请稍后重新锁定。";
    case NPC_APPEARANCE_LAYOUT_INVALID: return "目标外观数据暂不可用，请重新锁定。";
    case NPC_APPEARANCE_TARGET_CHANGED: return "读取期间目标或外观有变化，请重新锁定。";
    }
    return "外观读取状态未知。";
}

namespace vodka_npc_appearance {

constexpr uint32_t TitleBuild = 1794606036u;
constexpr uint32_t TitleImageSize = 0x0B06D000u;
constexpr uint32_t PedDomain = 0x00060000u;
constexpr uint32_t DomainMask = 0x003E0000u;
constexpr uint32_t SlotMask = 0x0001FFFFu;
// VISE 1.0.2.1 ECS reference, CPedECS_C07. Both published wearer getters
// resolve this same local slot. Only their data tables are read here.
constexpr size_t PedColumns = 0x0ABBEECC;
constexpr size_t PedIndexTable = 0x0ABBEED8;
constexpr size_t PedSpans = 0x0ABBEEE8;
constexpr size_t WardrobeSlot = 7;
constexpr size_t KitCount = 0x160;
constexpr size_t KitBlocks = 0x168;
constexpr size_t PartCount = 0x2C4;
constexpr size_t PartArray = 0x2C8;
constexpr uint32_t MaxKits = 128;
constexpr uint32_t MaxParts = 256;
static_assert(KitBlocks + ((MaxKits + 2) / 3) * sizeof(uintptr_t) <= PartCount);

inline bool readable(uintptr_t address, size_t size)
{
    if (address < 0x10000u || size > UINTPTR_MAX - address) return false;
    const auto end = address + size;
    while (address < end) {
        MEMORY_BASIC_INFORMATION page{};
        if (!VirtualQuery(reinterpret_cast<const void*>(address), &page, sizeof(page)) ||
            page.State != MEM_COMMIT || (page.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            return false;
        switch (page.Protect & 0xFFu) {
        case PAGE_READONLY:
        case PAGE_READWRITE:
        case PAGE_WRITECOPY:
        case PAGE_EXECUTE_READ:
        case PAGE_EXECUTE_READWRITE:
        case PAGE_EXECUTE_WRITECOPY:
            break;
        default:
            return false;
        }
        const auto region = reinterpret_cast<uintptr_t>(page.BaseAddress);
        if (region > address || page.RegionSize > UINTPTR_MAX - region || region + page.RegionSize <= address)
            return false;
        address = region + page.RegionSize;
    }
    return true;
}

template <typename T>
inline bool read(uintptr_t base, size_t offset, T& value)
{
    if (offset > UINTPTR_MAX - base || !readable(base + offset, sizeof(T))) return false;
    __try {
        std::memcpy(&value, reinterpret_cast<const void*>(base + offset), sizeof(T));
        return true;
    } __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ||
                GetExceptionCode() == EXCEPTION_IN_PAGE_ERROR ?
                EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return false;
    }
}

inline bool aligned(uintptr_t address, size_t alignment = alignof(uintptr_t))
{
    return address >= 0x10000u && (address & (alignment - 1)) == 0;
}

struct PedIdentity {
    uintptr_t object, vtable, archetype;
    uint64_t model;
    uint32_t ecs;
};

inline bool ped_identity(uintptr_t object, uint64_t model, PedIdentity& out)
{
    uint8_t type{};
    out.object = object;
    return aligned(object, 16) && read(object, 0, out.vtable) && aligned(out.vtable) &&
        read(object, 0x30, type) && type == 3 &&
        read(object, 0x20, out.archetype) && aligned(out.archetype) &&
        read(out.archetype, 0x60, out.model) && out.model == model &&
        read(object, 0x9C, out.ecs) && (out.ecs & DomainMask) == PedDomain;
}

inline bool contains(const IMAGE_SECTION_HEADER& section, size_t offset, size_t size)
{
    const size_t start = section.VirtualAddress, span = section.Misc.VirtualSize;
    return span <= TitleImageSize && start <= TitleImageSize - span &&
        offset >= start && offset - start <= span && size <= span - (offset - start);
}

inline uintptr_t title_image(uintptr_t vtable)
{
    MEMORY_BASIC_INFORMATION allocation{};
    if (!VirtualQuery(reinterpret_cast<const void*>(vtable), &allocation, sizeof(allocation)))
        return 0;
    const auto base = reinterpret_cast<uintptr_t>(allocation.AllocationBase);
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 pe{};
    if (!aligned(base) || vtable < base || vtable - base >= TitleImageSize ||
        !read(base, 0, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE ||
        dos.e_lfanew < static_cast<LONG>(sizeof(dos)) || dos.e_lfanew > 0x1000 ||
        !read(base, static_cast<size_t>(dos.e_lfanew), pe) ||
        pe.Signature != IMAGE_NT_SIGNATURE || pe.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        pe.FileHeader.TimeDateStamp != TitleBuild || pe.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
        pe.OptionalHeader.SizeOfImage != TitleImageSize ||
        pe.FileHeader.SizeOfOptionalHeader != sizeof(pe.OptionalHeader) ||
        pe.FileHeader.NumberOfSections == 0 || pe.FileHeader.NumberOfSections > 32)
        return 0;

    bool table_ok = false, vtable_ok = false;
    const size_t sections = static_cast<size_t>(dos.e_lfanew) + sizeof(pe);
    for (size_t i = 0; i < pe.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER section{};
        if (!read(base, sections + i * sizeof(section), section)) return 0;
        const DWORD mode = section.Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE);
        if (mode == (IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE) && section.VirtualAddress == 0x067E2000 &&
            section.Misc.VirtualSize == 0x043EC398 &&
            contains(section, PedColumns, sizeof(uint32_t)) &&
            contains(section, PedIndexTable, sizeof(uintptr_t)) &&
            contains(section, PedSpans, sizeof(uintptr_t)))
            table_ok = true;
        if (mode == IMAGE_SCN_MEM_READ && section.VirtualAddress == 0x05F41000 &&
            section.Misc.VirtualSize == 0x008A0C0C && contains(section, vtable - base, sizeof(uintptr_t)))
            vtable_ok = true;
    }
    return table_ok && vtable_ok ? base : 0;
}

struct Span { uintptr_t base; size_t stride; };

struct Wardrobe {
    uintptr_t owner, index, spans, owner_tag, storage, parts;
    size_t stride;
    uint32_t columns, kits, part_count;
    uint16_t dense;
    bool parts_header;
};

inline bool find_owner(uintptr_t image, const PedIdentity& ped, Wardrobe& out)
{
    Span pool{};
    const auto slot = static_cast<size_t>(ped.ecs & SlotMask);
    if (!read(image, PedColumns, out.columns) || out.columns < 0x4D || out.columns > 0x100 ||
        !read(image, PedIndexTable, out.index) || !aligned(out.index, alignof(uint16_t)) ||
        !read(image, PedSpans, out.spans) || !aligned(out.spans) ||
        !read(out.index, (slot * out.columns + WardrobeSlot) * sizeof(out.dense), out.dense) ||
        out.dense == UINT16_MAX || !read(out.spans, WardrobeSlot * sizeof(Span), pool) ||
        !aligned(pool.base) || pool.stride < PartArray + sizeof(uintptr_t) ||
        pool.stride > 0x4000 || (pool.stride & 7u) != 0)
        return false;
    out.storage = pool.base;
    out.stride = pool.stride;
    const size_t offset = out.stride * out.dense;
    if (offset > UINTPTR_MAX - out.storage) return false;
    out.owner = out.storage + offset;
    // Pricilla current_owner(): the low nibble is an engine tag.
    return read(out.owner, 8, out.owner_tag) && (out.owner_tag & ~uintptr_t(15)) == ped.object;
}

inline bool list_headers(Wardrobe& list)
{
    if (!read(list.owner, KitCount, list.kits) || list.kits > MaxKits) return false;
    list.parts_header = read(list.owner, PartCount, list.part_count) && list.part_count <= MaxParts &&
        (!list.part_count || (read(list.owner, PartArray, list.parts) && aligned(list.parts)));
    return true;
}

inline bool same_wardrobe(const Wardrobe& a, const Wardrobe& b)
{
    return a.owner == b.owner && a.index == b.index && a.spans == b.spans && a.owner_tag == b.owner_tag &&
        a.storage == b.storage && a.stride == b.stride && a.columns == b.columns &&
        a.kits == b.kits && a.dense == b.dense;
}

inline bool same_parts(const Wardrobe& a, const Wardrobe& b)
{
    return a.parts_header && b.parts_header && a.parts == b.parts && a.part_count == b.part_count;
}

inline uint64_t witness(uint64_t hash, uintptr_t address)
{
    return (hash ^ address) * UINT64_C(1099511628211);
}

inline void piece_key(uintptr_t kit_record, NpcAppearanceItem& item)
{
    if (!item.item_id || !kit_record) return;
    uint8_t key_candidate[0x20 + 12]{};
    if (!read(kit_record, 0, key_candidate)) return;

    const uint8_t* match = nullptr;
    for (size_t offset = 0; offset <= 0x20; offset += 4) {
        const uint8_t* key = key_candidate + offset;
        uint32_t id{};
        std::memcpy(&id, key, sizeof(id));
        if (id != item.item_id || key[11] != 0xFF || (key[8] & 0xF) != 1 || (key[8] >> 4) > 1)
            continue;
        if (match && std::memcmp(match, key, sizeof(item.raw_key)) != 0)
            return;
        match = key;
    }
    if (match) {
        std::memcpy(item.raw_key, match, sizeof(item.raw_key));
        std::memcpy(&item.pack, match + 4, sizeof(item.pack));
        item.key_known = true;
    }
}

inline bool kit_item(const Wardrobe& list, uint32_t index, NpcAppearanceItem& item, uint64_t& proof)
{
    uintptr_t block{}, definition{}, record{};
    if (!read(list.owner, KitBlocks + (index / 3) * sizeof(block), block) || !aligned(block))
        return false;
    const size_t entry = (index % 3) * 0x28u;
    if (!read(block, entry, definition) || !aligned(definition) ||
        !read(block, entry + sizeof(definition), record) || (record && !aligned(record, 4)) ||
        !read(definition, 0x50, item.item_id) || !read(definition, 0x54, item.category))
        return false;
    if (record && !read(record, 0, item.kit)) return false;
    if (!item.item_id && !item.kit && !item.category) return false;
    // The live RenderPart definition carries the state at +0x3C. Only join
    // it to a kit if its definition and live kit identify the same item.
    if (item.kit && item.kit == item.item_id) {
        uint32_t definition_state{}, kit_state{};
        if (read(definition, 0x3C, definition_state) && read(record, 8, kit_state) &&
            definition_state && definition_state == kit_state) {
            item.state = definition_state;
            item.state_known = true;
        }
    }
    piece_key(record, item);
    proof = witness(witness(witness(proof, block), definition), record);
    return true;
}

inline bool same_item(const NpcAppearanceItem& a, const NpcAppearanceItem& b)
{
    return a.kind == b.kind && a.kit == b.kit && a.item_id == b.item_id && a.state == b.state &&
        a.category == b.category && a.pack == b.pack && a.state_known == b.state_known &&
        a.key_known == b.key_known && std::memcmp(a.raw_key, b.raw_key, sizeof(a.raw_key)) == 0;
}

inline bool read_kits(const Wardrobe& list, NpcAppearance& out, bool compare, uint64_t& proof)
{
    proof = UINT64_C(14695981039346656037);
    for (uint32_t i = 0; i < list.kits; ++i) {
        NpcAppearanceItem item{};
        item.kind = NPC_APPEARANCE_KIT;
        if (!kit_item(list, i, item, proof)) return false;
        if (compare) {
            if (!same_item(out.items[i], item)) return false;
        } else {
            out.items[i] = item;
        }
    }
    return true;
}

struct PartRead {
    size_t count;
    uint64_t proof;
    bool complete, match;
};

inline PartRead read_parts(const Wardrobe& list, NpcAppearance& out, bool compare, size_t expected = 0)
{
    PartRead result{0, UINT64_C(14695981039346656037), list.parts_header, true};
    if (!list.parts_header) return result;
    for (uint32_t i = 0; i < list.part_count; ++i) {
        NpcAppearanceItem item{};
        item.kind = NPC_APPEARANCE_PART;
        uintptr_t part{};
        if (!read(list.parts, i * sizeof(part), part) || !aligned(part, 4) ||
            !read(part, 0, item.item_id) || !item.item_id) {
            result.complete = false;
            result.proof = witness(result.proof, 0);
            continue;
        }
        result.proof = witness(result.proof, part);
        const size_t index = list.kits + result.count;
        if (compare) {
            if (result.count >= expected || !same_item(out.items[index], item))
                result.match = false;
        } else {
            out.items[index] = item;
        }
        ++result.count;
    }
    return result;
}

} // namespace vodka_npc_appearance

// Script callback only. Every game pointer is borrowed for this call, and no
// ECS pointer or item is made public until a second matching read succeeds.
inline NpcAppearanceStatus npc_get_appearance_items(const shvi_api* api, shvi_entity_ref ref,
                                                    uint64_t expected_model, NpcAppearance* out)
{
    using namespace vodka_npc_appearance;
    out->count = 0;
    out->parts_complete = false;
    if (!api || !SHVI_API_HAS(api, entity_ptr) || !api->entity_ptr || !api->game_build)
        return NPC_APPEARANCE_HOST_UNAVAILABLE;
    if (api->game_build() != TitleBuild) return NPC_APPEARANCE_WRONG_BUILD;
    if (!ref.lo || !expected_model) return NPC_APPEARANCE_TARGET_UNAVAILABLE;

    PedIdentity ped{};
    const auto object = reinterpret_cast<uintptr_t>(api->entity_ptr(&ref));
    if (!ped_identity(object, expected_model, ped)) return NPC_APPEARANCE_TARGET_UNAVAILABLE;
    const auto image = title_image(ped.vtable);
    if (!image) return NPC_APPEARANCE_TITLE_UNVERIFIED;

    Wardrobe list{};
    if (!find_owner(image, ped, list)) return NPC_APPEARANCE_OWNER_UNAVAILABLE;
    if (!list_headers(list)) return NPC_APPEARANCE_LAYOUT_INVALID;
    if (!list.kits) return NPC_APPEARANCE_NO_COMPONENTS;

    uint64_t first{}, second{};
    if (!read_kits(list, *out, false, first)) return NPC_APPEARANCE_LAYOUT_INVALID;
    const PartRead parts = read_parts(list, *out, false);
    PedIdentity check{};
    Wardrobe confirm{};
    const auto again = reinterpret_cast<uintptr_t>(api->entity_ptr(&ref));
    if (again != ped.object || !ped_identity(again, expected_model, check) ||
        check.ecs != ped.ecs || check.vtable != ped.vtable || check.archetype != ped.archetype ||
        !find_owner(image, check, confirm) || !list_headers(confirm) || !same_wardrobe(list, confirm) ||
        !read_kits(confirm, *out, true, second) || first != second)
        return NPC_APPEARANCE_TARGET_CHANGED;

    PartRead extra{};
    const bool check_parts = same_parts(list, confirm);
    if (check_parts) extra = read_parts(confirm, *out, true, parts.count);
    Wardrobe last{};
    PedIdentity final_ped{};
    if (reinterpret_cast<uintptr_t>(api->entity_ptr(&ref)) != ped.object ||
        !ped_identity(ped.object, expected_model, final_ped) || final_ped.ecs != ped.ecs ||
        final_ped.archetype != ped.archetype || final_ped.vtable != ped.vtable ||
        !find_owner(image, final_ped, last) || !list_headers(last) || !same_wardrobe(confirm, last))
        return NPC_APPEARANCE_TARGET_CHANGED;
    out->count = list.kits;
    if (check_parts && same_parts(confirm, last) && extra.match &&
        extra.count == parts.count && extra.proof == parts.proof && extra.complete == parts.complete) {
        out->count += parts.count;
        out->parts_complete = parts.complete;
    }
    return NPC_APPEARANCE_CAPTURED;
}

#endif
