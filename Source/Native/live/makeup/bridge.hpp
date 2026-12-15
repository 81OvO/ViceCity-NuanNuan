// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "game.hpp"

// This symbol is linked into the host's one runtime. No exported plugin ABI.
extern "C" int NuanNuanNativeMakeupV1(unsigned command, uint32_t wearer);

namespace live {
class Bridge {
    static int gate(unsigned command, makeup::Ped ped) {
        if (!nn::valid() || (ped && !nn::localActor(ped.ref)) || (command && !makeup::foreground())) return 0;
        int value{};
        return makeup::guardedCall(value, NuanNuanNativeMakeupV1, command, ped.wearer) && nn::valid() ? value : 0;
    }
public:
    bool ready(makeup::Ped ped = {}) const { return gate(0, ped) == 1; }
    int enter(makeup::Ped ped) const { return gate(1, ped); }
    bool leave(makeup::Ped ped) const { return gate(2, ped) > 0; }
    bool confirmed(makeup::Ped ped) const { return gate(3, ped) == 1; }
    uint64_t now() const { return GetTickCount64(); }
    bool focused() const { return makeup::foreground(); }
};
} // namespace live
