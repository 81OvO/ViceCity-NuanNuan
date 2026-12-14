#pragma once
#include "npc_appearance_repair.h"
#include <algorithm>
#include <array>

namespace makeup {
using namespace vodka_npc_appearance;
constexpr std::array<uint32_t, 6> categories{
    0x83973CBA, 0x8CBFFD53, 0x9F7CE58F, 0x424F80A0, 0x0242A48F, 0x637BC818
};
constexpr uint32_t defaultState = 0x44E21C90;
struct Layers {
    std::array<uint32_t, categories.size()> kit{};
    bool ambiguous{}, rejected{};
    bool operator==(const Layers&) const = default;
};

// Only read the category for unrelated kits. Do not query outfit, render
// parts, piece keys, face or any non-cosmetic item ID.
inline bool scan(const Wardrobe& list, Layers& out, uint64_t& proof) {
    proof = UINT64_C(14695981039346656037);
    for (uint32_t i = 0; i < list.kits; ++i) {
        uintptr_t block{}, definition{}, record{};
        const size_t slot = (i % 3) * 0x28u;
        uint32_t category{};
        if (!read(list.owner, KitBlocks + (i / 3) * sizeof(block), block) || !aligned(block) ||
            !read(block, slot, definition) || !aligned(definition) || !read(definition, 0x54, category))
            return false;
        proof = witness(witness(witness(proof, block), definition), category);
        const auto position = std::find(categories.begin(), categories.end(), category);
        if (position == categories.end()) continue;
        uint32_t item{}, kit{}, state{}, mirrored{};
        if (!read(block, slot + sizeof(definition), record) || !aligned(record, 4) ||
            !read(definition, 0x50, item) || !read(definition, 0x3C, state) ||
            !read(record, 0, kit) || !read(record, 8, mirrored) || !kit || kit == UINT32_MAX ||
            item != kit || state != defaultState || mirrored != state) {
            out.rejected = true;
            continue;
        }
        proof = witness(witness(proof, record), kit);
        auto& previous = out.kit[position - categories.begin()];
        if (previous && previous != kit) out.ambiguous = true;
        previous = kit;
    }
    return true;
}

inline NpcAppearanceStatus snapshot(const shvi_api* host, shvi_entity_ref ref,
                                    uint64_t model, Layers& verified) {
    verified = {};
    if (!host || !SHVI_API_HAS(host, entity_ptr) || !host->entity_ptr || !host->game_build)
        return NPC_APPEARANCE_HOST_UNAVAILABLE;
    if (host->game_build() != TitleBuild) return NPC_APPEARANCE_WRONG_BUILD;
    if (!ref.lo || !model) return NPC_APPEARANCE_TARGET_UNAVAILABLE;
    PedIdentity ped{};
    const auto object = reinterpret_cast<uintptr_t>(host->entity_ptr(&ref));
    if (!ped_identity(object, model, ped)) return NPC_APPEARANCE_TARGET_UNAVAILABLE;
    const auto image = title_image(ped.vtable);
    if (!image) return NPC_APPEARANCE_TITLE_UNVERIFIED;
    Wardrobe list{};
    if (!find_owner(image, ped, list)) return NPC_APPEARANCE_OWNER_UNAVAILABLE;
    if (!read(list.owner, KitCount, list.kits) || list.kits > MaxKits) return NPC_APPEARANCE_LAYOUT_INVALID;
    if (!list.kits) return NPC_APPEARANCE_NO_COMPONENTS;
    const auto stillPresent = [&]() {
        PedIdentity check{};
        Wardrobe current{};
        return reinterpret_cast<uintptr_t>(host->entity_ptr(&ref)) == object &&
            ped_identity(object, model, check) && ped.ecs == check.ecs &&
            ped.vtable == check.vtable && ped.archetype == check.archetype &&
            find_owner(image, check, current) && read(current.owner, KitCount, current.kits) &&
            same_wardrobe(list, current);
    };
    Layers first{}, second{};
    uint64_t a{}, b{};
    if (!scan(list, first, a)) return NPC_APPEARANCE_LAYOUT_INVALID;
    if (!stillPresent() || !scan(list, second, b) || a != b || first != second || !stillPresent())
        return NPC_APPEARANCE_TARGET_CHANGED;
    verified = first;
    return NPC_APPEARANCE_CAPTURED;
}
} // namespace makeup
