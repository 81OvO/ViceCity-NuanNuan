#include "npc_appearance_repair.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>

#include "fixture.hpp"
namespace {
using namespace nuannuan_npc_appearance;

using namespace wardrobe_fixture;
enum Change { Stable, ChangeEcs, DropTarget, ChangePart, ChangeKit };
Fixture* fixture;
unsigned times;
Change change;
bool permitted = true;
uintptr_t expectedImage{};

}

bool nn::valid() { return permitted; }
uintptr_t nn::image() { return expectedImage; }
uintptr_t nn::entity(nn::Entity ref)
{
    assert(ref.lo == Ref.lo && ref.hi == Ref.hi);
    ++times;
    if (times == 2) {
        if (change == ChangeEcs) put(fixture->game_ped, 0x9C, uint32_t{Ecs ^ 0x00400000});
        if (change == ChangePart) fixture->loose_hash = 0x48616277;
        if (change == ChangeKit) put(fixture->def[0], 0x3C, uint32_t{0x55773311});
    }
    return times == 3 && change == DropTarget ? 0 : reinterpret_cast<uintptr_t>(fixture->game_ped);
}

int main()
{
    Fixture test;
    expectedImage = reinterpret_cast<uintptr_t>(test.image);
    fixture = &test;
    NpcAppearance appearance{};
    const auto sample = [&](Change step = Stable, uint64_t model_key = Model) {
        times = 0;
        change = step;
        return npc_get_appearance_items(Ref, model_key, &appearance);
    };

    assert(sample() == NPC_APPEARANCE_CAPTURED && times == 3);
    assert(appearance.count == 3 && appearance.parts_complete);
    const auto& head = appearance.items[0];
    assert(head.kind == NPC_APPEARANCE_KIT && head.kit == Head && head.item_id == Head && head.category == FaceCategory);
    assert(head.state_known && head.state == Variant && head.key_known && head.pack == Pack);
    assert(head.raw_key[8] == 0x11 && head.raw_key[11] == 0xFF);
    const auto& hair = appearance.items[1];
    assert(hair.kit == Hair && hair.category == HairCategory && !hair.state_known && !hair.key_known);
    assert(appearance.items[2].kind == NPC_APPEARANCE_PART && appearance.items[2].item_id == LoosePart);
    assert(!appearance.items[2].kit && !appearance.items[2].state_known);

    put(test.owner, PartCount, uint32_t{2});
    assert(sample() == NPC_APPEARANCE_CAPTURED && appearance.count == 3 && !appearance.parts_complete);
    test.loose[1] = 0x10002; // Invalid and misaligned pointer; the head and valid loose part survive.
    assert(sample() == NPC_APPEARANCE_CAPTURED && appearance.count == 3 && !appearance.parts_complete);
    put(test.owner, PartCount, uint32_t{MaxParts + 1});
    assert(sample() == NPC_APPEARANCE_CAPTURED && appearance.count == 2 && !appearance.parts_complete);
    put(test.owner, PartCount, uint32_t{1});
    assert(sample(ChangePart) == NPC_APPEARANCE_CAPTURED && appearance.count == 2 && !appearance.parts_complete);
    test.loose_hash = LoosePart;
    assert(sample() == NPC_APPEARANCE_CAPTURED && appearance.count == 3 && appearance.parts_complete);

    test.raw(0x20, uint32_t{Pack ^ 1});
    assert(sample() == NPC_APPEARANCE_CAPTURED && !appearance.items[0].key_known && appearance.items[0].state == Variant);
    put(test.kits[0], 0x20, uint32_t{0});
    assert(sample(ChangeKit) == NPC_APPEARANCE_TARGET_CHANGED && !appearance.count);
    put(test.def[0], 0x3C, Variant);
    assert(sample(ChangeEcs) == NPC_APPEARANCE_TARGET_CHANGED && !appearance.count);
    put(test.game_ped, 0x9C, Ecs);
    assert(sample(DropTarget) == NPC_APPEARANCE_TARGET_CHANGED && !appearance.count);
    assert(sample(Stable, uint32_t(Model)) == NPC_APPEARANCE_TARGET_UNAVAILABLE && !appearance.count);
    put(test.owner, 8, uintptr_t{0x10101010});
    assert(sample() == NPC_APPEARANCE_OWNER_UNAVAILABLE && !appearance.count);
    put(test.owner, 8, reinterpret_cast<uintptr_t>(test.game_ped) | 1u);
    put(test.owner, WardrobeBusy, uint8_t{1});
    assert(sample() == NPC_APPEARANCE_OWNER_UNAVAILABLE && !appearance.count);
    put(test.owner, WardrobeBusy, uint8_t{0});
    put(test.owner, KitCount, uint32_t{0});
    assert(sample() == NPC_APPEARANCE_NO_COMPONENTS && !appearance.count);
    put(test.owner, KitCount, uint32_t{MaxKits + 1});
    assert(sample() == NPC_APPEARANCE_LAYOUT_INVALID && !appearance.count);
    put(test.owner, KitCount, uint32_t{2});
    put(test.owner, KitBlocks, uintptr_t{0x1234});
    assert(sample() == NPC_APPEARANCE_LAYOUT_INVALID && !appearance.count);
    put(test.owner, KitBlocks, reinterpret_cast<uintptr_t>(test.block));
    ++expectedImage;
    assert(sample() == NPC_APPEARANCE_TITLE_UNVERIFIED && !appearance.count);
    --expectedImage;
    put(test.image, 0x80 + offsetof(IMAGE_NT_HEADERS64, FileHeader) + offsetof(IMAGE_FILE_HEADER, TimeDateStamp),
        uint32_t{123});
    assert(sample() == NPC_APPEARANCE_TITLE_UNVERIFIED && !appearance.count);
    permitted = false;
    assert(sample() == NPC_APPEARANCE_HOST_UNAVAILABLE && times == 0);
    std::puts("Synthetic appearance passed: owner, busy, image, model, ECS, kit, part and identity checks.");
}
