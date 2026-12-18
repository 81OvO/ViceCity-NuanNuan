#pragma once

#include "protocol.hpp"

#include <optional>
#include <unordered_set>

namespace live {

inline bool validLayers(const Command& cmd) {
    if (!cmd.item || cmd.item > cmd.layers.size()) return false;
    for (size_t i = 0; i < cmd.layers.size(); ++i) {
        const auto& kit = cmd.layers[i];
        if (i >= cmd.item) {
            if (kit != Layer{}) return false;
            continue;
        }
        if (!kit.key || kit.key == UINT32_MAX || kit.model == UINT64_MAX ||
            !makeup::layer(kit.category)) return false;
        for (size_t j = 0; j < i; ++j)
            if (kit.key == cmd.layers[j].key || kit.category == cmd.layers[j].category) return false;
    }
    return true;
}

inline makeup::Kits capturedLook(const Command& cmd, const makeup::Kits& worn) {
    makeup::Kits desired;
    for (size_t i = 0; i < cmd.item; ++i)
        desired.push_back({cmd.layers[i].key, cmd.layers[i].category});
    if (cmd.operation == Op::Parts) {
        for (const auto& kit : worn)
            if (std::ranges::none_of(desired, [&](auto layer) { return layer.category == kit.category; }))
                desired.push_back(kit);
    }
    makeup::normalize(desired);
    return desired;
}

template<class Game, class Bridge, class Ped, class Snapshot>
class Worker {
    enum class Phase { Stream, Load, Confirm, Undo };
    struct Donor {
        uint64_t model;
        makeup::Request request;
        makeup::Kits kits{};
    };
    struct Attempt {
        Command command;
        Snapshot before;
        makeup::Kits desired, allowed;
        uint32_t collection{}, undoCollection{};
        uint64_t deadline{}, confirmedAt{};
        Phase phase{Phase::Load};
        bool gateEntered{}, applyAccepted{}, surplusRemoved{}, wrote{}, reachedLook{};
        makeup::Kits observedAdditions{};
        std::optional<Snapshot> divergent{};
        uint64_t divergentAt{}, nextRead{};
        unsigned stableReads{};
        makeup::Kits removing{};
        unsigned exactReads{};
    };

    Game& game_;
    Bridge& bridge_;
    Ped subject_{};
    uint64_t token_{};
    bool restoreGate_{}, lostRestore_{}, absent_{};
    std::optional<makeup::Kits> baseline_;
    makeup::Kits expected_;
    std::optional<Attempt> attempt_;
    std::unordered_set<uint64_t> used_;
    std::vector<Donor> donors_;

    using Outcome = std::optional<std::pair<Command, Result>>;

    // The source outfit is only a streaming reference. Never pass it to apply().
    // Keep one reference per model until its last visible or restorable kit has gone.
    void prune(const makeup::Kits& visible) {
        std::erase_if(donors_, [&](Donor& donor) {
            std::erase_if(donor.kits, [&](auto kit) {
                return !makeup::contains(visible, kit) && (!baseline_ || !makeup::contains(*baseline_, kit));
            });
            if (!donor.kits.empty()) return false;
            game_.releaseDonor(donor.request);
            return true;
        });
    }

    void discardRestore(bool external = false) {
        lostRestore_ = external;
        baseline_.reset();
        expected_.clear();
        restoreGate_ = false;
    }

    Outcome finish(Result result) {
        const auto response = std::pair{attempt_->command, result};
        game_.trace.restore = canRestore();
        game_.report(attempt_->command, result);
        game_.releaseCollection(attempt_->collection);
        game_.releaseCollection(attempt_->undoCollection);
        if (result == Result::Applied || result == Result::Already || result == Result::Restored)
            prune(attempt_->desired);
        else if (!attempt_->wrote || result == Result::RolledBack)
            prune(attempt_->before.cosmetics);
        // On an interrupted write observe the actual wardrobe before releasing its resources.
        attempt_.reset();
        return response;
    }

    Outcome preserved(Result result) {
        if (attempt_->gateEntered && !bridge_.leave(subject_)) {
            discardRestore();
            return finish(Result::Unconfirmed);
        }
        return finish(result);
    }

    Outcome observed(const Snapshot& current) {
        auto& a = *attempt_;
        if (!makeup::subset(current.cosmetics, a.allowed)) {
            game_.trace.detail("foreign-cosmetic");
            discardRestore(true);
            return finish(Result::External);
        }
        if (a.phase == Phase::Confirm) {
            if ((a.reachedLook && current.cosmetics != a.desired) ||
                !makeup::subset(a.observedAdditions, current.cosmetics)) {
                // A layer already visible from this request was subsequently removed by something else.
                game_.trace.detail("cosmetic-taken-over");
                discardRestore(true);
                return finish(Result::External);
            }
            a.reachedLook |= current.cosmetics == a.desired;
            a.observedAdditions = makeup::outside(current.cosmetics, a.before.cosmetics);
        }
        return {};
    }

    Outcome succeeded(bool wholeWardrobe = true) {
        auto& a = *attempt_;
        if (a.command.operation == Op::Restore) {
            if (restoreGate_ && !bridge_.leave(subject_)) {
                game_.trace.detail("runtime-leave-failed");
                discardRestore();
                return finish(Result::Unconfirmed);
            }
            discardRestore();
            return finish(wholeWardrobe ? Result::Restored : Result::Unconfirmed);
        }
        if (!baseline_) {
            if (a.before.cosmetics == a.desired && !a.gateEntered) return finish(Result::Already);
            baseline_ = a.before.cosmetics;
            restoreGate_ = a.gateEntered;
        }
        lostRestore_ = false;
        expected_ = a.desired;
        if (!wholeWardrobe) return finish(Result::Unconfirmed);
        return finish(a.before.cosmetics == a.desired ? Result::Already : Result::Applied);
    }

    // Reassembly may briefly expose an incomplete list even after the busy
    // flag clears. Never remove kits or apply the old outfit on a different
    // wardrobe. Only the exact stable requested makeup can keep a manual undo.
    Outcome settle(const Snapshot& checked, uint64_t now, Snapshot* confirmed) {
        auto& a = *attempt_;
        a.confirmedAt = 0;
        const bool exact = a.phase == Phase::Confirm && a.applyAccepted && a.wrote &&
                           checked.cosmetics == a.desired && a.desired != a.before.cosmetics &&
                           (a.command.operation == Op::Restore || bridge_.confirmed(subject_));
        if (!a.divergent || *a.divergent != checked) {
            a.divergent = checked;
            a.divergentAt = now;
            a.stableReads = 0;
        }
        ++a.stableReads;
        if (a.stableReads >= 3 && now - a.divergentAt >= 350 && exact) {
            game_.trace.detail("makeup-exact-other-changed");
            if (confirmed) *confirmed = checked;
            return succeeded(false);
        }
        if (now >= a.deadline) {
            game_.trace.detail("other-change-timeout");
            discardRestore(true);
            return finish(Result::Unconfirmed);
        }
        a.nextRead = std::min(now + 125, a.deadline);
        return {};
    }

    Outcome beginUndo(const Snapshot& current, uint64_t now) {
        auto& a = *attempt_;
        if (current == a.before) return preserved(a.wrote ? Result::RolledBack : Result::BridgeUnavailable);
        if (bridge_.now() >= a.command.expires) {
            game_.trace.detail("rollback-expired");
            discardRestore();
            return finish(Result::Unconfirmed);
        }
        if ((current.cosmetics.empty() && !a.surplusRemoved) ||
            (a.observedAdditions.empty() && !a.surplusRemoved)) {
            // Empty or old-only states can also be the result of a manual removal. Preserve them
            // unless this request explicitly removed the surplus or installed a layer we can still see.
            discardRestore(true);
            return finish(Result::Unconfirmed);
        }
        if (!a.undoCollection) {
            discardRestore();
            return finish(Result::Unconfirmed);
        }
        const auto request = game_.request(a.undoCollection);
        if (!game_.loaded(request) || bridge_.now() >= a.command.expires) {
            game_.trace.detail("undo-no-longer-loaded", a.undoCollection);
            discardRestore();
            return finish(Result::Unconfirmed);
        }
        // This compensates a confirmed still-current transaction. It is never a retry of the new look.
        game_.trace.stage("rollback", a.undoCollection);
        makeup::Dispatch dispatch{};
        const bool accepted = game_.apply(subject_, request, dispatch);
        if (dispatch != makeup::Dispatch::Completed) {
            game_.trace.detail(dispatch == makeup::Dispatch::Skipped ? "undo-not-submitted" : "undo-interrupted");
            discardRestore();
            return finish(Result::Unconfirmed);
        }
        game_.trace.detail(accepted ? "undo-accepted" : "undo-rejected");
        a.phase = Phase::Undo;
        a.removing.clear();
        a.surplusRemoved = false;
        a.confirmedAt = 0;
        a.deadline = now + 3000;
        return {};
    }

    bool verified(const Command& cmd) const {
        if (!cmd.captured()) return true;
        for (size_t i = 0; i < cmd.item; ++i) {
            const auto& layer = cmd.layers[i];
            const auto actual = game_.liveCategory(layer.key);
            if (actual != layer.category) {
                game_.trace.detail("layer-category", layer.key, actual, layer.category);
                return false;
            }
        }
        return true;
    }

    Outcome prepare(uint64_t now) {
        auto& a = *attempt_;
        a.phase = Phase::Load;
        a.deadline = std::min(a.command.expires, now + 6500);
        if (a.before.cosmetics != a.desired) {
            game_.trace.stage("prepare-target");
            a.collection = game_.collection(subject_, a.before, a.desired);
            if (!a.collection) return finish(Result::LoadFailed);
            game_.trace.stage("prepare-undo");
            a.undoCollection = game_.collection(subject_, a.before, a.before.cosmetics);
            if (!a.undoCollection) return finish(Result::LoadFailed);
        }
        game_.trace.stage("wait-target", a.collection);
        return {};
    }

    Outcome resolveLayers(uint64_t now) {
        auto& a = *attempt_;
        game_.trace.stage("npc-layers");
        // Validate every declared category before asking the game to stream any missing ones.
        std::array<bool, std::tuple_size_v<Layers>> missing{};
        for (size_t i = 0; i < a.command.item; ++i) {
            const auto& layer = a.command.layers[i];
            const auto actual = game_.liveCategory(layer.key);
            if (actual != layer.category && (actual || !layer.model)) {
                game_.trace.detail("layer-category", layer.key, actual, layer.category);
                return finish(Result::LayerUnavailable);
            }
            missing[i] = !actual;
        }
        for (size_t i = 0; i < a.command.item; ++i) {
            const auto& layer = a.command.layers[i];
            if (!missing[i]) continue;
            a.phase = Phase::Stream;
            game_.trace.detail("stream-donor", layer.key, 0, layer.category);
            if (std::ranges::find(donors_, layer.model, &Donor::model) == donors_.end()) {
                const auto request = game_.donor(layer.model);
                if (!request) return finish(Result::DonorUnavailable);
                donors_.push_back({layer.model, request});
            }
        }
        for (size_t i = 0; i < a.command.item; ++i) {
            const auto& layer = a.command.layers[i];
            auto it = std::ranges::find(donors_, layer.model, &Donor::model);
            if (it != donors_.end()) {
                makeup::Kit kit{layer.key, layer.category};
                if (!makeup::contains(it->kits, kit)) it->kits.push_back(kit);
            }
        }
        if (a.phase != Phase::Stream) return prepare(now);
        a.deadline = std::min(a.command.expires, now + 6500);
        return {};
    }

public:
    Worker(Game& game, Bridge& bridge) : game_(game), bridge_(bridge) {}

    bool busy() const { return attempt_.has_value(); }
    bool canRestore() const { return baseline_.has_value(); }
    uint64_t token() const { return token_; }

    Outcome observe(Ped player) {
        if (!player && subject_ && !absent_) {
            absent_ = true;
            ++token_;
            discardRestore();
            prune({});
            if (attempt_) return finish(Result::TargetChanged);
        }
        if (player) absent_ = false;
        if (player && player != subject_) {
            subject_ = player;
            ++token_;
            discardRestore();
            prune({});
            if (attempt_) return finish(Result::TargetChanged);
        }
        return {};
    }

    // Reuse the verified status sample. A pending transaction owns its own
    // readback and must retain every donor until it has reached a result.
    void observeWardrobe(const Snapshot& current) {
        if (attempt_ || (!baseline_ && donors_.empty())) return;
        if (baseline_ && current.cosmetics != expected_) discardRestore(true);
        prune(current.cosmetics);
    }

    Outcome start(const Command& command, Ped current, bool safe, uint64_t session, uint64_t now,
                  bool knownItem, bool bridgeReady, const Snapshot* queuedWardrobe = nullptr) {
        game_.trace = {now, "preflight"};
        const auto reject = [&](Result result) -> Outcome {
            game_.trace.restore = canRestore();
            game_.report(command, result);
            return std::pair{command, result};
        };
        if (!session || command.session != session || !command.nonce || !command.target ||
            command.expires <= now || command.expires - now > MaxRequestLife)
            return reject(Result::Expired);
        if (used_.contains(command.nonce)) return reject(Result::Duplicate);
        if (used_.size() >= 65536) return reject(Result::Invalid);
        used_.insert(command.nonce);
        if (command.target != token_) return reject(Result::TargetChanged);
        if (!bridgeReady) return reject(Result::BridgeUnavailable);
        if (!safe || !current || current != subject_) return reject(Result::NotReady);
        if ((!command.captured() && command.layers != Layers{}) ||
            (command.operation == Op::Apply && !knownItem) ||
            (command.operation == Op::Restore && command.item != 0) ||
            (command.captured() && !validLayers(command)) ||
            (!command.captured() && command.operation != Op::Apply && command.operation != Op::Restore))
            return reject(Result::Invalid);
        if (command.operation == Op::Restore && !baseline_)
            return reject(lostRestore_ ? Result::External : Result::NoRestore);

        Snapshot before;
        if (!game_.snapshot(subject_, before)) return reject(Result::NotReady);
        if (queuedWardrobe && !(before == *queuedWardrobe)) {
            if (before.cosmetics != queuedWardrobe->cosmetics) discardRestore(true);
            return reject(Result::External);
        }
        if (baseline_ && before.cosmetics != expected_) {
            discardRestore(true);
            prune(before.cosmetics);
            return reject(Result::External);
        }

        prune(before.cosmetics);
        game_.trace.stage("candidate");
        auto desired = command.operation == Op::Restore ? *baseline_ :
                       command.captured() ? capturedLook(command, before.cosmetics) : game_.candidate(command.item);
        if (desired.size() > 32) game_.trace.detail("too-many-layers", command.item, desired.size(), 32);
        if ((command.operation != Op::Restore && desired.empty()) || desired.size() > 32)
            return reject(Result::LoadFailed);
        auto allowed = before.cosmetics;
        allowed.insert(allowed.end(), desired.begin(), desired.end());
        makeup::normalize(allowed);
        attempt_ = Attempt{command, std::move(before), std::move(desired), std::move(allowed)};
        return command.captured() ? resolveLayers(now) : prepare(now);
    }

    Outcome advance(Ped current, bool safe, bool bridgeReady, uint64_t now, Snapshot* confirmed = nullptr,
                    Reason reason = Reason::Ready) {
        if (!attempt_) return {};
        auto& a = *attempt_;
        if (current && current != subject_) return finish(Result::TargetChanged);
        if (!safe || !current || !bridgeReady) {
            game_.trace.detail(!bridgeReady ? "runtime-lost" : !current ? "target-lost" : "unsafe",
                               0, static_cast<uint32_t>(reason));
            if (a.phase == Phase::Load || a.phase == Phase::Stream)
                return finish(bridgeReady ? Result::NotReady : Result::BridgeUnavailable);
            if (!a.wrote && !a.gateEntered) return finish(Result::BridgeUnavailable);
            // A pause, camera fade, or lost player control hands control back to the game.
            // Do not resume any pending mutation after that intervention.
            discardRestore();
            return finish(Result::Unconfirmed);
        }
        if (a.phase == Phase::Stream) {
            if (now >= a.command.expires) return finish(Result::Expired);
            if (now >= a.deadline) return finish(Result::DonorUnavailable);
            for (const auto& donor : donors_)
                if (!game_.loaded(donor.request)) return {};
            if (!verified(a.command)) return finish(Result::LayerUnavailable);
            Snapshot checked;
            if (!game_.snapshot(subject_, checked)) return finish(Result::NotReady);
            if (checked != a.before) {
                if (checked.cosmetics != a.before.cosmetics) discardRestore(true);
                return finish(Result::External);
            }
            return prepare(now);
        }
        if (a.phase == Phase::Load) {
            if (now >= a.command.expires) return finish(Result::Expired);
            if (now >= a.deadline) return finish(Result::LoadFailed);
            const auto request = a.collection ? game_.request(a.collection) : decltype(game_.request(0)){};
            if (a.collection) {
                if (!game_.loaded(request)) {
                    game_.trace.stage("wait-target", a.collection);
                    game_.trace.detail(request ? "stream-pending" : "no-request");
                    return {};
                }
                const auto undo = game_.request(a.undoCollection);
                if (!game_.loaded(undo)) {
                    game_.trace.stage("wait-undo", a.undoCollection);
                    game_.trace.detail(undo ? "stream-pending" : "no-request");
                    return {};
                }
            }
            game_.trace.stage("recheck", a.collection);
            if (!verified(a.command)) return finish(Result::LayerUnavailable);
            Snapshot checked;
            if (!game_.snapshot(subject_, checked)) return finish(Result::NotReady);
            if (!(checked == a.before)) {
                if (checked.cosmetics != a.before.cosmetics) discardRestore(true);
                return finish(Result::External);
            }
            if (bridge_.now() >= a.command.expires) return finish(Result::Expired);
            if (a.command.operation != Op::Restore) {
                const int gate = bridge_.enter(subject_);
                if (!gate) return finish(Result::BridgeUnavailable);
                a.gateEntered = gate == 1;
            }
            if (bridge_.now() >= a.command.expires) return preserved(Result::Expired);
            a.phase = Phase::Confirm;
            a.deadline = now + 3500;
            makeup::Dispatch dispatch{};
            a.applyAccepted = !a.collection || game_.apply(subject_, request, dispatch);
            a.wrote = dispatch != makeup::Dispatch::Skipped;
            if (dispatch == makeup::Dispatch::Interrupted) {
                game_.trace.detail("apply-interrupted");
                discardRestore();
                return finish(Result::Unconfirmed);
            }
            if (a.collection && !a.wrote) {
                game_.trace.detail("apply-not-submitted");
                return preserved(Result::NotReady);
            }
            game_.trace.stage("confirm", a.collection);
            game_.trace.detail(!a.wrote ? "unchanged" : a.applyAccepted ? "apply-accepted" : "apply-rejected");
            // Read back on later frames after the wearer assembly has completed.
            return {};
        }

        if (now < a.nextRead) return {};
        a.nextRead = 0;
        Snapshot checked;
        Reason failure = Reason::Wardrobe;
        if (!game_.snapshot(subject_, checked, &failure)) {
            ++game_.trace.unavailable;
            a.exactReads = 0;
            a.divergent.reset();
            a.confirmedAt = 0;
            if (now < a.deadline) {
                a.nextRead = std::min(now + 100, a.deadline);
                return {};
            }
            game_.trace.detail("readback-timeout", 0, static_cast<uint32_t>(failure));
            discardRestore();
            return finish(Result::Unconfirmed);
        }
        const bool undo = a.phase == Phase::Undo;
        const auto& desired = undo ? a.before.cosmetics : a.desired;
        const bool changed = !checked.sameNonMakeup(a.before);
        game_.trace.sample(a.before, checked, desired, changed);
        if (auto takeover = observed(checked)) return takeover;
        if (!a.removing.empty()) {
            const auto extras = makeup::outside(checked.cosmetics, desired);
            if (!makeup::subset(desired, checked.cosmetics) ||
                (extras != a.removing && (extras.size() + 1 != a.removing.size() ||
                 !std::equal(extras.begin(), extras.end(), a.removing.begin() + 1)))) {
                game_.trace.detail("surplus-taken-over");
                discardRestore(true);
                return finish(Result::External);
            }
            if (extras != a.removing) a.removing.clear();
        }
        if (changed) {
            a.exactReads = 0;
            return settle(checked, now, confirmed);
        }
        a.divergent.reset();
        // A handler's false return alone cannot prove a delayed change belongs
        // to us. Never compensate an exact match on that evidence. Keep manual
        // undo only after uninterrupted wardrobe and display confirmation.
        if (!undo && !a.applyAccepted && checked.cosmetics == desired) {
            if (now >= a.deadline || bridge_.now() >= a.command.expires) {
                game_.trace.detail("rejected-exact-timeout");
                discardRestore();
                return finish(Result::Unconfirmed);
            }
            if (a.observedAdditions.empty() || !bridge_.confirmed(subject_)) {
                a.exactReads = 0;
                return {};
            }
            if (!a.exactReads++) a.confirmedAt = now;
            if (a.exactReads < 3 || now - a.confirmedAt < 350) return {};
            game_.trace.detail("rejected-exact-readback");
            if (confirmed) *confirmed = checked;
            return succeeded(false);
        }
        if ((undo || a.applyAccepted) && makeup::subset(desired, checked.cosmetics)) {
            if (checked.cosmetics == desired) {
                if (undo || bridge_.confirmed(subject_)) {
                    if (!a.confirmedAt) a.confirmedAt = now;
                    if (now - a.confirmedAt >= 150) {
                        if (confirmed) *confirmed = checked;
                        game_.trace.detail(undo ? "rollback-confirmed" : "confirmed");
                        return undo ? preserved(Result::RolledBack) : succeeded();
                    }
                } else a.confirmedAt = 0;
            } else {
                a.confirmedAt = 0;
                // Removing even one layer can start a new assembly. Await
                // its exact effect on a fresh callback before touching another.
                if (a.removing.empty() && now < a.deadline && bridge_.now() < a.command.expires) {
                    a.removing = makeup::outside(checked.cosmetics, desired);
                    if (!game_.remove(subject_, a.removing.front())) {
                        game_.trace.detail("surplus-not-confirmed");
                        discardRestore();
                        return finish(Result::Unconfirmed);
                    }
                    a.surplusRemoved = true;
                }
            }
        } else a.confirmedAt = 0;
        if (now < a.deadline) return {};
        if (!undo) return beginUndo(checked, now);
        discardRestore();
        return finish(Result::Unconfirmed);
    }

    Outcome stop(bool canRelease) {
        // Handles belong to their story generation. After revocation there
        // must be no engine calls, even for cleanup in a later generation.
        discardRestore();
        subject_ = {};
        ++token_;
        absent_ = false;
        used_.clear();
        if (canRelease) prune({});
        else donors_.clear();
        if (!attempt_) return {};
        const auto result = attempt_->wrote ? Result::Unconfirmed : Result::NotReady;
        if (canRelease) return finish(result);
        const auto command = attempt_->command;
        attempt_.reset();
        return std::pair{command, result};
    }
};

} // namespace live
