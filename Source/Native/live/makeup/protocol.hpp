#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace live {

inline constexpr uint32_t Magic = 0x314D4C56u;
inline constexpr uint32_t Version = 2;
inline constexpr uint64_t MaxRequestLife = 20000;

enum class Op : uint32_t { Apply = 1, Restore = 2, Whole = 3, Parts = 4 };
enum class Result : int32_t {
    Applied, Restored, Already, NoRestore, NotReady, TargetChanged, Expired, Duplicate,
    Invalid, LoadFailed, External, RolledBack, Unconfirmed, BridgeUnavailable,
    LayerUnavailable, DonorUnavailable
};
enum class State : int32_t { Idle, Submitted, Accepted, Response, Canceled };
// Uses V2's previously reserved int32 at offset 44. Zero is also the legacy value.
enum class Reason : int32_t {
    Ready, NoPlayer, Object, NotLucia, Wearer, Switching, Fade, Loading, Index,
    NotPlaying, Paused, Dead, Wardrobe, SnapshotFailed, Runtime, Native, Unsupported, Busy,
    Camera
};

struct Layer {
    uint32_t key, category;
    uint64_t model;
    bool operator==(const Layer&) const = default;
};
using Layers = std::array<Layer, 6>;
static_assert(sizeof(Layer) == 16 && offsetof(Layer, model) == 8);

struct Command {
    Op operation;
    uint64_t nonce, session, target, expires;
    uint32_t item; // native catalogue id (Apply), zero (Restore), or layer count (Whole/Parts)
    Layers layers{};
    bool captured() const { return operation == Op::Whole || operation == Op::Parts; }
    bool operator==(const Command&) const = default;
};

struct Wire {
    uint32_t magic, version, pid;
    int32_t ready;
    uint64_t session, heartbeat, target;
    int32_t canRestore, reserved;
    int32_t state;
    uint32_t operation;
    uint64_t nonce, requestSession, requestTarget, expires;
    uint32_t item;
    int32_t result;
    uint64_t responseNonce, responseTarget, responseSession;
    uint32_t responseItem, responseOperation;
    Layers layers, responseLayers;
};
static_assert(sizeof(Wire) == 320 && offsetof(Wire, layers) == 128 && offsetof(Wire, responseLayers) == 224);
static_assert(offsetof(Wire, reserved) == 44 && offsetof(Wire, ready) == 12 && offsetof(Wire, session) == 16 &&
              offsetof(Wire, heartbeat) == 24 && offsetof(Wire, target) == 32 &&
              offsetof(Wire, canRestore) == 40 && offsetof(Wire, state) == 48 &&
              offsetof(Wire, operation) == 52 && offsetof(Wire, nonce) == 56 &&
              offsetof(Wire, requestSession) == 64 && offsetof(Wire, requestTarget) == 72 &&
              offsetof(Wire, expires) == 80 && offsetof(Wire, item) == 88 && offsetof(Wire, result) == 92 &&
              offsetof(Wire, responseNonce) == 96 && offsetof(Wire, responseTarget) == 104 &&
              offsetof(Wire, responseSession) == 112 && offsetof(Wire, responseItem) == 120 &&
              offsetof(Wire, responseOperation) == 124);

} // namespace live
