#pragma once

#include "protocol.hpp"
#include <optional>
#include <utility>

namespace live {

class GameClock {
    uint32_t last_{};
    bool tracking_{};
public:
    void reset() { tracking_ = false; }
    // The title's timer is a signed int pushed into a 64-bit slot. Use only its
    // low 32 bits, allowing wrap but never treating a reset as elapsed time.
    bool advancing(uint32_t tick, bool foreground) {
        const uint32_t elapsed = tick - last_;
        const bool active = foreground && tracking_ && elapsed && elapsed < 0x80000000u;
        tracking_ = foreground;
        last_ = tick;
        return active;
    }
};

template<class Snapshot>
class Eligibility {
    std::optional<Snapshot> wardrobe_;
    uint64_t target_{}, sampled_{};

public:
    void clear() {
        wardrobe_.reset();
        target_ = sampled_ = 0;
    }

    const Snapshot* offered(uint64_t token) const {
        return token && target_ == token && wardrobe_ ? &*wardrobe_ : nullptr;
    }

    const Snapshot* previous(uint64_t token, uint64_t now) const {
        return now - sampled_ <= 15000 ? offered(token) : nullptr;
    }

    bool wait(const Command& cmd, uint64_t token, uint64_t session, uint64_t now, Reason reason,
              std::optional<uint64_t> acceptedAt = {}) const {
        return reason == Reason::Paused && cmd.nonce && cmd.session == session && cmd.target == token &&
               cmd.expires > now && cmd.expires - now <= MaxRequestLife && previous(token, acceptedAt.value_or(now));
    }

    void record(uint64_t token, uint64_t now, Snapshot wardrobe) {
        wardrobe_ = std::move(wardrobe);
        target_ = token;
        sampled_ = now;
    }

    // Called only for an actual preparation event. A connected workbench can
    // obtain a queue-only sample on focus loss. This never authorizes a write.
    // Outside preparation, paused revalidation must match the exact old look.
    template<class Game, class Ped>
    Reason refresh(Game& game, Ped who, uint64_t token, uint64_t now, Reason reason, bool prepare) {
        if (!who || !token || (reason != Reason::Ready && reason != Reason::Paused)) {
            clear();
            return reason;
        }
        if (target_ != token) clear();
        if (!prepare && reason == Reason::Paused && !wardrobe_) return reason;
        Snapshot latest;
        Reason failure = Reason::SnapshotFailed;
        if (!game.snapshot(who, latest, &failure)) {
            clear();
            return failure;
        }
        if (!prepare && reason == Reason::Paused && latest != *wardrobe_) {
            clear();
            return Reason::Wardrobe;
        }
        record(token, now, std::move(latest));
        return reason;
    }
};

} // namespace live
