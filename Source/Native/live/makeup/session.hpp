// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "game.hpp"
#include "bridge.hpp"
#include "channel.hpp"
#include "worker.hpp"
#include "eligibility.hpp"

namespace live {
using makeup::Ped;
using makeup::Snapshot;

template<class Game, class BridgeType>
class MakeupSession {
    enum Native { Player, Index, Playing, Timer, Switch, Fade, Loading, Dead, NativeCount };
    static constexpr uint64_t ids_[NativeCount] = {
        0x6471F11FF69D8A77ull, 0x26A8372BB81C7A4Full, 0x93551A734004CA67ull,
        0x582C0998B0981713ull, 0xAD6886E212DF34E0ull, 0x0430B50DC8065BD9ull,
        0x6F9A64F38E2B40A7ull, 0x18AFB44582A4E077ull
    };
    Game& game_;
    BridgeType& bridge_;
    Channel channel_;
    Worker<Game, BridgeType, Ped, Snapshot> worker_{game_, bridge_};
    bool bound_{};
    uint64_t next_{}, nextLog_{}, lastTick_{};
    std::optional<Reason> logged_;
    GameClock clock_;
    Eligibility<Snapshot> eligibility_;
    std::optional<Command> pending_;
    uint64_t acceptedAt_{}, prepareAt_{};
    bool connected_{}, focused_{}, coordinated_{};
    Reason idleReason_{Reason::Runtime};
    unsigned failures_{};

    const uint64_t* call(Native native, std::initializer_list<uint64_t> args = {}) const {
        return nn::call(ids_[native], args);
    }

    Reason require(Native native, bool value, Reason failure, std::initializer_list<uint64_t> args = {}) const {
        const auto* result = call(native, args);
        if (!result) return Reason::Native;
        return ((result[0] & 0xFF) != 0) == value ? Reason::Ready : failure;
    }

    Ped player(Reason& reason) const {
        const auto* result = call(Player);
        if (!result) { reason = Reason::Native; return {}; }
        const nn::Entity ref{result[0], result[1]};
        if (!ref.lo) { reason = Reason::NoPlayer; return {}; }
        if (!nn::localActor(ref)) { reason = Reason::Object; return {}; }
        return makeup::Game::lucia(ref, nn::entity(ref), reason);
    }

    Reason check(Ped who, uint64_t now) {
        if (!game_.healthy()) return Reason::Native;
        auto reason = require(Switch, false, Reason::Switching);
        if (reason != Reason::Ready) return reason;
        reason = require(Fade, true, Reason::Fade);
        if (reason != Reason::Ready) return reason;
        reason = require(Loading, false, Reason::Loading);
        if (reason != Reason::Ready) return reason;
        const auto* index = call(Index);
        if (!index) return Reason::Native;
        const auto playerIndex = static_cast<uint32_t>(index[0]);
        // This build's local player index is always zero. The unnamed handle
        // lookup 0xBF3072E0CFFAE89E rejects zero, so is not a player control test.
        if (playerIndex != 0) return Reason::Index;
        reason = require(Playing, true, Reason::NotPlaying, {playerIndex});
        if (reason != Reason::Ready) return reason;
        reason = require(Dead, false, Reason::Dead, {who.ref.lo, who.ref.hi});
        if (reason != Reason::Ready) return reason;
        // Only focus loss or a stopped game clock can wait. A story camera,
        // including one observed for a single background frame, revokes the offer.
        reason = game_.sceneCheck();
        if (reason != Reason::Ready) return reason;
        const auto* timer = call(Timer);
        if (!timer) return Reason::Native;
        const bool focused = bridge_.focused();
        if (!focused) lastTick_ = 0;
        if (!clock_.advancing(static_cast<uint32_t>(timer[0]), focused)) return Reason::Paused;
        lastTick_ = now;
        return Reason::Ready;
    }

    void publish(Reason reason, bool coordinated, uint64_t now) {
        int32_t ready = 1;
        if (!bound_ || !game_.healthy()) ready = -1;
        else if (!coordinated) ready = 0;
        if (ready < 0) reason = Reason::Unsupported;
        else if (!ready) reason = Reason::Runtime;
        const auto token = worker_.token();
        const auto target = (reason == Reason::Ready || reason == Reason::Paused) &&
                            eligibility_.previous(token, now) ? token : 0;
        channel_.status(ready, target, target && worker_.canRestore(), now, reason);
        if (reason != Reason::Busy && logged_ != reason && now >= nextLog_) {
            constexpr const char* names[]{
                "ready", "no player", "player object", "not Lucia", "wearer", "switch", "fade",
                "loading", "player index", "not playing", "background or paused", "dead",
                "wardrobe not ready", "wardrobe read", "runtime not ready", "native unavailable",
                "unsupported", "busy", "story camera"
            };
            char note[128]{};
            std::snprintf(note, sizeof note, "NuanNuanLiveMakeup: status=%d (%s), target=%s",
                          static_cast<int>(reason), names[static_cast<int>(reason)], target ? "yes" : "no");
            nn::log(note);
            logged_ = reason;
            nextLog_ = now + 2000;
        }
    }

    // With no client the script only checks IPC and keeps its heartbeat alive.
    // Prepare once when a connection appears or the player leaves the game.
    // Never scan the wardrobe periodically during foreground gameplay.
    bool idle(uint64_t now, bool client) {
        if (!client) {
            if (connected_) {
                eligibility_.clear();
                clock_.reset();
                lastTick_ = 0;
                connected_ = false;
            }
            channel_.status(0, 0, false, now, Reason::Runtime);
            return true;
        }
        const bool active = bridge_.focused();
        const bool prepare = !connected_ || active != focused_;
        if (prepare) {
            clock_.reset();
            lastTick_ = failures_ = 0;
        }
        connected_ = true;
        focused_ = active;
        if (prepare || ((!active || idleReason_ == Reason::Paused ||
                         !eligibility_.offered(worker_.token())) && now >= prepareAt_)) return false;
        const auto token = worker_.token();
        // Preserve the workbench's last receipt during long play sessions.
        // An old offer is queue-only and needs a new, identical sample.
        if (active && eligibility_.offered(token) && !eligibility_.previous(token, now))
            channel_.status(1, token, worker_.canRestore(), now, Reason::Paused);
        else publish(idleReason_, coordinated_, now);
        return true;
    }

    auto dispatch(Ped who, Reason reason, bool bridgeReady, uint64_t now) {
        using Outcome = std::optional<std::pair<Command, Result>>;
        if (!pending_) return Outcome{};
        const auto& command = *pending_;
        const auto session = channel_.session();
        // A foreground offer may be old when the script stops on Alt+Tab.
        // Before accepting, only an identical fresh sample can extend it.
        if (acceptedAt_ == now && bridgeReady && reason == Reason::Paused &&
            command.target == worker_.token() && eligibility_.offered(command.target) &&
            !eligibility_.previous(command.target, now))
            eligibility_.refresh(game_, who, command.target, now, reason, false);
        // Pin the offer at acceptance, never renew it while the request waits.
        if (bridgeReady && eligibility_.wait(command, worker_.token(), session, now, reason, acceptedAt_))
            return Outcome{};
        const auto* previous = eligibility_.previous(command.target, acceptedAt_);
        const auto result = worker_.start(command, who, reason == Reason::Ready && previous, session, now,
            std::ranges::binary_search(makeup::NativeLooks, command.item, {}, &makeup::CatalogLook::item), bridgeReady,
            previous);
        pending_.reset();
        return result;
    }

public:
    MakeupSession(Game& game, BridgeType& bridge) : game_(game), bridge_(bridge) {}

    void reset() {
        if (!channel_.session()) return;
        if (auto response = worker_.stop(false)) channel_.answer(response->first, response->second);
        if (pending_) channel_.answer(*pending_, Result::NotReady);
        pending_.reset();
        channel_.suspend();
        eligibility_.clear();
        clock_.reset();
        game_.reset();
        lastTick_ = next_ = prepareAt_ = 0;
        connected_ = focused_ = coordinated_ = bound_ = false;
        failures_ = 0;
        idleReason_ = Reason::Runtime;
    }

    // One step per eligible story callback. Never wait or pump a worker thread.
    void tick(uint64_t now) {
        if (!nn::valid()) { reset(); return; }
        if (!channel_.session()) {
            if (now < next_) return;
            if (!channel_.open()) {
                next_ = now + 1000;
                nn::log("NuanNuanLiveMakeup: workbench channel unavailable.");
                return;
            }
            bound_ = game_.bind();
            if (!bound_) nn::log("NuanNuanLiveMakeup: unsupported title or wardrobe interface.");
        }
        if (!worker_.busy() && !pending_) {
            // Throttle idle sampling only. Even a newly submitted request
            // must see the first eligible callback after publication.
            pending_ = channel_.take();
            if (!pending_ && now < next_) return;
            if (pending_) {
                acceptedAt_ = now;
                // Idle frames are not evidence that game time is advancing.
                clock_.reset();
                lastTick_ = 0;
            }
        }
        const bool client = channel_.client(worker_.busy() || pending_);
        if (!worker_.busy() && !pending_ && idle(now, client)) {
            next_ = now + (connected_ ? 200 : 500);
            return;
        }

        auto reason = Reason::Unsupported;
        const auto who = bound_ ? player(reason) : Ped{};
        if (who) reason = check(who, now);
        if (!nn::valid()) { reset(); return; }
        const bool coordinated = client && bound_ && bridge_.ready();
        const bool bridgeReady = coordinated && who && bridge_.ready(who);
        if (who && !bridgeReady) reason = Reason::Runtime;
        if (reason != Reason::Ready && reason != Reason::Paused) {
            clock_.reset();
            lastTick_ = 0;
            eligibility_.clear();
        }
        const bool safeState = reason == Reason::Ready;
        auto response = worker_.observe(who);
        // Two callbacks may occur during one title tick. Never mutate on a
        // duplicate tick, but allow a short interval for the next frame.
        const bool sameFrame = reason == Reason::Paused && lastTick_ && now - lastTick_ < 200;
        Snapshot confirmed;
        if (!response && !sameFrame && worker_.busy())
            response = worker_.advance(who, safeState, bridgeReady, now, &confirmed, reason);
        if (!response && !worker_.busy()) response = dispatch(who, reason, bridgeReady, now);
        if (worker_.busy() || pending_) reason = Reason::Busy;
        else {
            focused_ = bridge_.focused();
            const auto token = worker_.token();
            if (!confirmed.clothing.empty())
                eligibility_.record(token, now, std::move(confirmed));
            else
                reason = eligibility_.refresh(game_, who, token, now, reason, true);
            if (const auto* current = eligibility_.previous(token, now)) {
                worker_.observeWardrobe(*current);
                prepareAt_ = now + (focused_ && reason == Reason::Paused ? 500 : 14000);
                failures_ = 0;
            } else {
                prepareAt_ = now + (1000u << std::min(failures_, 2u));
                if (failures_ < 2) ++failures_;
            }
            idleReason_ = reason;
            coordinated_ = coordinated;
        }
        if (!nn::valid()) {
            if (response) channel_.answer(response->first, Result::Unconfirmed);
            reset();
            return;
        }
        publish(reason, coordinated, now);
        if (response) channel_.answer(response->first, response->second);
        next_ = now + 200;
    }
};
} // namespace live
