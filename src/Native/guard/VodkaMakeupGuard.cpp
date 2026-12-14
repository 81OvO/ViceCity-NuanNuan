#include "guard.hpp"

#include <MinHook.h>
#include <shvi/shvi.h>

#include <cwchar>

namespace {

using DegradeFn = void (*)(uint32_t, uint32_t);
const shvi_api* api{};
SRWLOCK lifecycle = SRWLOCK_INIT;
SRWLOCK channel = SRWLOCK_INIT;
uintptr_t registration{};
uintptr_t nativeReturnAddress{};
DegradeFn original{};
LPVOID installedTarget{};
bool hookEnabled{};
uint8_t installedJump[5]{};
guard::State* status{};
HANDLE section{};

__attribute__((noinline)) void intercepted(uint32_t character, uint32_t level) {
    const auto caller = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
    bool skip = false;
    // Drain readers before unmapping or releasing the host API. Forward
    // outside the lock to avoid holding it across game calls or re-entry.
    AcquireSRWLockShared(&channel);
    if (status && guard::eligible(caller, nativeReturnAddress, character, level)) {
        if (api->is_blocked()) {
            InterlockedAnd(&status->control, ~static_cast<LONG>(guard::Flags));
        } else if ((guard::read(status->control) & guard::Flags) == guard::Flags) {
            InterlockedIncrement(&status->blocked);
            skip = true;
        }
    }
    ReleaseSRWLockShared(&channel);
    if (!skip) original(character, level);
}

bool install(uintptr_t image) {
    const auto target = reinterpret_cast<LPVOID>(image + guard::Degrade);
    if (!guard::matchesSites(image) || (installedTarget && installedTarget != target)) return false;

    // A detour can be executing while the host calls unload. Pin its code and
    // leave the inactive trampoline valid until process exit for those callers.
    HMODULE pinned{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&intercepted), &pinned)) return false;
    if (!installedTarget) {
        const auto initialized = MH_Initialize();
        if (initialized != MH_OK && initialized != MH_ERROR_ALREADY_INITIALIZED) return false;
        LPVOID trampoline{};
        if (MH_CreateHook(target, reinterpret_cast<LPVOID>(&intercepted), &trampoline) != MH_OK) return false;
        original = reinterpret_cast<DegradeFn>(trampoline);
        installedTarget = target;
    }
    if (!guard::matchesSites(image) || MH_EnableHook(target) != MH_OK) return false;
    hookEnabled = true;
    if (!guard::copyBytes(image + guard::Degrade, installedJump, sizeof installedJump) || installedJump[0] != 0xE9) {
        if (MH_DisableHook(target) == MH_OK) hookEnabled = false;
        return false;
    }
    nativeReturnAddress = image + guard::NativeReturn;
    return true;
}

bool channelName(wchar_t (&name)[96], FILETIME& created) {
    FILETIME exited{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return false;
    const int n = swprintf(name, std::size(name), L"Local\\VodkaMakeupGuardV2_%lu_%08lX%08lX",
        GetCurrentProcessId(), created.dwHighDateTime, created.dwLowDateTime);
    return n > 0 && static_cast<size_t>(n) < std::size(name);
}

bool openStatus() {
    FILETIME created{};
    wchar_t name[96]{};
    if (!channelName(name, created)) return false;
    section = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(guard::State), name);
    if (!section) return false;
    const bool existed = GetLastError() == ERROR_ALREADY_EXISTS;
    auto* mapped = static_cast<guard::State*>(MapViewOfFile(section, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(guard::State)));
    if (!mapped) return false;
    const uint32_t pid = GetCurrentProcessId();
    const uint32_t previous = guard::read(mapped->control);
    // A client may retain a view across plugin reload. Its old CAS must not
    // change the new session, even across a concurrent unload and reload.
    if (existed && (guard::read(mapped->magic) != guard::ChannelMagic || guard::read(mapped->version) != 2 ||
            guard::read(mapped->pid) != pid || guard::read(mapped->createdLo) != created.dwLowDateTime ||
            guard::read(mapped->createdHi) != created.dwHighDateTime || (previous & guard::Flags) ||
            !previous || previous + 4u == 0)) {
        UnmapViewOfFile(mapped);
        return false;
    }
    if (!existed) {
        guard::write(mapped->magic, guard::ChannelMagic);
        guard::write(mapped->version, 2);
        guard::write(mapped->pid, pid);
        guard::write(mapped->createdLo, created.dwLowDateTime);
        guard::write(mapped->createdHi, created.dwHighDateTime);
    }
    guard::write(mapped->blocked, 0);
    AcquireSRWLockExclusive(&channel);
    status = mapped;
    guard::write(mapped->control, (previous + 4) | guard::Flags);
    ReleaseSRWLockExclusive(&channel);
    return true;
}

void stop() {
    AcquireSRWLockExclusive(&channel);
    if (status) {
        InterlockedAnd(&status->control, ~static_cast<LONG>(guard::Flags));
        UnmapViewOfFile(status);
        status = nullptr;
    }
    ReleaseSRWLockExclusive(&channel);
    if (section) {
        CloseHandle(section);
        section = nullptr;
    }
    if (hookEnabled) {
        uint8_t current[sizeof installedJump]{};
        if (guard::copyBytes(reinterpret_cast<uintptr_t>(installedTarget), current, sizeof current) &&
            !std::memcmp(current, installedJump, sizeof current) && MH_DisableHook(installedTarget) == MH_OK)
            hookEnabled = false;
    }
}

void run(void* token) {
    AcquireSRWLockExclusive(&lifecycle);
    if (api && reinterpret_cast<uintptr_t>(token) == registration && !status) {
        const auto image = api->is_blocked() ? 0 : guard::titleImage();
        if (!image || !install(image) || api->is_blocked() || !openStatus()) {
            stop();
            api->log("VodkaMakeupGuard: verified degradation handler or control channel unavailable.");
        } else {
            api->log("VodkaMakeupGuard: native Lucia makeup degradation guard enabled (V2, direct).");
        }
    }
    ReleaseSRWLockExclusive(&lifecycle);
    // Returning marks this SHVI fiber Done. The hook remains until unload.
}

} // namespace

extern "C" SHVI_PLUGIN_EXPORT int shvi_plugin_load(const shvi_api* host) {
    if (!host || host->abi_major != SHVI_ABI_MAJOR || !SHVI_API_HAS(host, module_unregister)) return SHVI_E_ABI_MISMATCH;
    if (!host->log || !host->game_build || !host->is_blocked || !host->script_register ||
        host->game_build() != guard::TitleBuild) return SHVI_E_UNSUPPORTED;
    AcquireSRWLockExclusive(&lifecycle);
    if (api) {
        ReleaseSRWLockExclusive(&lifecycle);
        return SHVI_E_UNSUPPORTED;
    }
    api = host;
    const auto token = reinterpret_cast<void*>(++registration);
    ReleaseSRWLockExclusive(&lifecycle);
    const int rc = host->script_register(SHVI_THIS_MODULE, run, token);
    if (rc != SHVI_OK) {
        AcquireSRWLockExclusive(&lifecycle);
        if (api == host && registration == reinterpret_cast<uintptr_t>(token)) api = nullptr;
        ReleaseSRWLockExclusive(&lifecycle);
    }
    return rc;
}

extern "C" SHVI_PLUGIN_EXPORT void shvi_plugin_unload() {
    AcquireSRWLockExclusive(&lifecycle);
    if (api && api->module_unregister) api->module_unregister(SHVI_THIS_MODULE);
    stop();
    api = nullptr;
    ReleaseSRWLockExclusive(&lifecycle);
}
