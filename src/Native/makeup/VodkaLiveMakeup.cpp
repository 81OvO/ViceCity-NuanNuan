#include "game.hpp"
#include "bridge.hpp"
#include "channel.hpp"
#include "catalog_ids.hpp"
#include "worker.hpp"
#include "eligibility.hpp"

namespace {

using namespace makeup;
using namespace live;

class Plugin {
    enum Native { Player, Index, Playing, Timer, Switch, Fade, Loading, Dead, NativeCount };
    uint64_t natives_[NativeCount]{};
    Game game_;
    Bridge bridge_;
    Channel channel_;
    Worker<Game, Bridge, Ped, Snapshot> worker_{game_, bridge_};
    bool bound_{};
    uint64_t nextLog_{}, lastTick_{};
    std::optional<Reason> logged_;
    GameClock clock_;
    Eligibility<Snapshot> eligibility_;
    std::optional<Command> pending_;
    uint64_t acceptedAt_{}, prepareAt_{};
    bool connected_{}, focused_{}, coordinated_{};
    Reason idleReason_{Reason::Runtime};
    unsigned failures_{};

    // LiveMakeupConnection already owns this mutex for exactly the lifetime
    // of its mapped V2 connection. Never wait on it or keep it alive ourselves.
    static bool clientConnected() {
        wchar_t name[64]{};
        std::swprintf(name, std::size(name), L"Local\\VodkaLiveMakeupV2Writer_%lu",
                      static_cast<unsigned long>(GetCurrentProcessId()));
        const auto handle = OpenMutexW(SYNCHRONIZE, FALSE, name);
        if (!handle) return false;
        CloseHandle(handle);
        return true;
    }

    const uint64_t* call(Native native, std::initializer_list<uint64_t> args = {}) const {
        return api->is_blocked() ? nullptr : invoke(*api, natives_[native], args);
    }

    Reason require(Native native, bool value, Reason failure, std::initializer_list<uint64_t> args = {}) const {
        const auto* result = call(native, args);
        if (!result) return Reason::Native;
        return ((result[0] & 0xFF) != 0) == value ? Reason::Ready : failure;
    }

    Ped player(Reason& reason) const {
        const auto* result = call(Player);
        if (!result) { reason = Reason::Native; return {}; }
        const shvi_entity_ref ref{result[0], result[1]};
        if (!ref.lo) { reason = Reason::NoPlayer; return {}; }
        return Game::lucia(ref, reinterpret_cast<uintptr_t>(api->entity_ptr(&ref)), reason);
    }

    static bool foreground() {
        const auto window = GetForegroundWindow();
        DWORD pid{};
        return window && !IsIconic(window) && GetWindowThreadProcessId(window, &pid) &&
               pid == GetCurrentProcessId();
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
        const auto* timer = call(Timer);
        if (!timer) return Reason::Native;
        const bool focused = foreground();
        if (!focused) lastTick_ = 0;
        if (!clock_.advancing(static_cast<uint32_t>(timer[0]), focused)) return Reason::Paused;
        // The title can activate a scene director when it loses focus. Never
        // write during that transition. A submitted request may wait it out,
        // but only with its original identity, wardrobe and deadline intact.
        reason = game_.sceneCheck();
        if (reason == Reason::Camera && (pending_ || (lastTick_ && now - lastTick_ < 300)))
            return Reason::Paused;
        if (reason != Reason::Ready) return reason;
        lastTick_ = now;
        return Reason::Ready;
    }

    bool bind() {
        struct NativeInfo { const char* name; uint64_t id; };
        constexpr NativeInfo all[] = {
            {"PLAYER_PED_ID", 0x6471F11FF69D8A77ull},
            {"GET_PLAYER_INDEX", 0x26A8372BB81C7A4Full},
            {"IS_PLAYER_PLAYING", 0x93551A734004CA67ull},
            {"GET_GAME_TIMER", 0x582C0998B0981713ull},
            {"IS_PLAYER_SWITCH_IN_PROGRESS", 0xAD6886E212DF34E0ull},
            {"IS_SCREEN_FADED_IN", 0x0430B50DC8065BD9ull},
            {"GET_IS_LOADING_SCREEN_ACTIVE", 0x6F9A64F38E2B40A7ull},
            {"IS_ENTITY_DEAD", 0x18AFB44582A4E077ull},
        };
        static_assert(std::size(all) == NativeCount);
        for (size_t i = 0; i < std::size(all); ++i) {
            natives_[i] = bindNative(*api, all[i].name, all[i].id);
            if (!natives_[i]) {
                api->log(all[i].name);
                return false;
            }
        }
        return game_.bind(*api);
    }

    void publish(Reason reason, bool coordinated, uint64_t now) {
        int32_t ready = 1;
        if (!bound_ || !game_.healthy()) ready = -1;
        else if (!bridge_.initialized()) ready = 0;
        else if (!bridge_.supported()) ready = -2;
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
            std::snprintf(note, sizeof note, "VodkaLiveMakeup: status=%d (%s), target=%s",
                          static_cast<int>(reason), names[static_cast<int>(reason)], target ? "yes" : "no");
            api->log(note);
            logged_ = reason;
            nextLog_ = now + 2000;
        }
    }

    // With no client the script only checks IPC and keeps its heartbeat alive.
    // Prepare once when a connection appears or the player leaves the game.
    // Never scan the wardrobe periodically during foreground gameplay.
    bool idle(uint64_t now) {
        if (!clientConnected()) {
            if (connected_) {
                eligibility_.clear();
                clock_.reset();
                lastTick_ = 0;
                connected_ = false;
            }
            channel_.status(0, 0, false, now, Reason::Runtime);
            return true;
        }
        const bool active = foreground();
        const bool prepare = !connected_ || (!active && focused_);
        if (!connected_ || active != focused_) {
            clock_.reset();
            lastTick_ = failures_ = 0;
        }
        connected_ = true;
        focused_ = active;
        if (prepare || (!active && now >= prepareAt_)) return false;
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
            std::ranges::binary_search(CatalogIds, command.item), bridgeReady,
            previous);
        pending_.reset();
        return result;
    }

public:
    const shvi_api* api{};

    void run() {
        if (!channel_.open()) {
            api->log("VodkaLiveMakeup: could not create the workbench channel.");
            return;
        }
        // The mapped title and native table are populated by the host after registration.
        api->script_wait(250);
        if (!api->is_blocked()) bound_ = bind();
        if (!bound_ && !api->is_blocked()) {
            api->script_wait(1000);
            if (!api->is_blocked()) bound_ = bind();
        }
        if (bound_) api->log("VodkaLiveMakeup: story-mode wardrobe channel ready.");
        else api->log("VodkaLiveMakeup: unsupported title image or wardrobe interface.");

        while (!api->is_blocked()) {
            const auto now = bridge_.now();
            if (pending_ && now < pending_->expires && !foreground()) {
                clock_.reset();
                lastTick_ = 0;
                channel_.status(1, 0, false, now, Reason::Busy);
                api->script_wait(200);
                continue;
            }
            if (!worker_.busy() && !pending_) {
                pending_ = channel_.take();
                if (!pending_) {
                    if (idle(now)) {
                        api->script_wait(connected_ ? 200 : 500);
                        continue;
                    }
                } else {
                    acceptedAt_ = now;
                    // Time elapsed during idle is not evidence of a running
                    // game. Require two live timer samples before a write.
                    clock_.reset();
                    lastTick_ = 0;
                }
            }
            bridge_.poll();
            auto reason = Reason::Unsupported;
            const auto who = bound_ ? player(reason) : Ped{};
            if (who) reason = check(who, now);
            const bool coordinated = bound_ && bridge_.ready();
            const bool bridgeReady = coordinated && who && bridge_.ready(who);
            if (who && !bridgeReady) reason = Reason::Runtime;
            if (reason != Reason::Ready && reason != Reason::Paused) {
                if (reason != Reason::Camera) clock_.reset();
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
                focused_ = foreground();
                const auto token = worker_.token();
                if (!confirmed.clothing.empty())
                    eligibility_.record(token, now, std::move(confirmed));
                else
                    reason = eligibility_.refresh(game_, who, token, now, reason, true);
                if (const auto* current = eligibility_.previous(token, now)) {
                    worker_.observeWardrobe(*current);
                    prepareAt_ = now + 14000;
                    failures_ = 0;
                } else {
                    prepareAt_ = now + (1000u << std::min(failures_, 2u));
                    if (failures_ < 2) ++failures_;
                }
                idleReason_ = reason;
                coordinated_ = coordinated;
            }
            publish(reason, coordinated, now);
            if (response) channel_.answer(response->first, response->second);
            api->script_wait(worker_.busy() ? 0 : pending_ && foreground() ? 100 : 200);
        }
        if (auto response = worker_.stop()) channel_.answer(response->first, response->second);
        if (pending_) channel_.answer(*pending_, Result::NotReady);
        close();
    }

    void close() { channel_.close(); }
};

Plugin plugin;
void run(void*) { plugin.run(); }

} // namespace

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* api) {
    if (!api || api->abi_major != SHVI_ABI_MAJOR || !SHVI_API_HAS(api, native_exists)) return SHVI_E_ABI_MISMATCH;
    if (!api->log || !api->game_build || !api->is_blocked || !api->script_register || !api->script_wait ||
        !api->native_init || !api->native_push64 || !api->native_call || !api->native_exists || !api->entity_ptr ||
        api->game_build() != makeup::Build)
        return SHVI_E_UNSUPPORTED;
    plugin.api = api;
    return api->script_register(SHVI_THIS_MODULE, run, nullptr);
}

extern "C" SHVI_PLUGIN_EXPORT void shvi_plugin_unload() { plugin.close(); }
