// SPDX-License-Identifier: GPL-3.0-only
#include "session.hpp"

namespace {
makeup::Game game;
live::Bridge bridge;
live::MakeupSession<makeup::Game, live::Bridge> session{game, bridge};
}

namespace nn {
void makeupTick(uint64_t now) { session.tick(now); }
void makeupReset() { session.reset(); }
} // namespace nn
