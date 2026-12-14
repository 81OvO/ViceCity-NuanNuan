#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace makeup {

constexpr uint32_t Blush = 0x83973CBA;
constexpr uint32_t EyeShadow = 0x8CBFFD53;
constexpr uint32_t Lipstick = 0x9F7CE58F;
constexpr uint32_t EyeLiner = 0x424F80A0;
constexpr uint32_t MakeupBrows = 0x0242A48F;
constexpr uint32_t MakeupLashes = 0x637BC818;

inline bool layer(uint32_t value) {
    return value == Blush || value == EyeShadow || value == Lipstick || value == EyeLiner ||
           value == MakeupBrows || value == MakeupLashes;
}

struct Kit {
    uint32_t key{};
    uint32_t category{};
    bool operator==(const Kit&) const = default;
};
using Kits = std::vector<Kit>;

inline void normalize(Kits& kits) {
    std::sort(kits.begin(), kits.end(), [](Kit a, Kit b) { return a.key < b.key; });
    kits.erase(std::unique(kits.begin(), kits.end()), kits.end());
}

inline bool contains(const Kits& kits, const Kit& kit) {
    return std::find(kits.begin(), kits.end(), kit) != kits.end();
}

inline Kits outside(const Kits& from, const Kits& keep) {
    Kits difference;
    for (const auto& kit : from)
        if (!contains(keep, kit)) difference.push_back(kit);
    return difference;
}

inline bool subset(const Kits& from, const Kits& keep) {
    return std::all_of(from.begin(), from.end(), [&](const Kit& kit) { return contains(keep, kit); });
}

} // namespace makeup
