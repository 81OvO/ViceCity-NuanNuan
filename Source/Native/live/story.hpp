// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>
#include <initializer_list>

namespace nn {
struct Entity { uint64_t lo, hi; };
// Only the current, non-recursive story callback has a live capability.
// call accepts the fixed read list and its exact argument widths only.
const uint64_t* call(uint64_t id, std::initializer_list<uint64_t> args = {});
uintptr_t entity(Entity ref);
bool localActor(Entity ref);
uintptr_t image();
bool valid();
void log(const char*);
const wchar_t* root();
// Only numeric progress survives a callback. Re-read the pool on every pass.
struct PedCursor { uint32_t next{}, occupied{}; bool limited{}; };
int peds(Entity* out, int capacity, PedCursor& cursor);
// False revokes the entire live session. Local file errors do not revoke it.
bool readerTick(uint64_t now);
void readerReset();
void makeupTick(uint64_t now);
void makeupReset();
}
