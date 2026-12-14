#undef NDEBUG
#include <cassert>
#include <cstdio>

#include "VodkaMakeupGuard.cpp"

namespace {

uint32_t forwarded{};
uint32_t lastCharacter{};
uint32_t lastLevel{};
int online{};

void record(uint32_t character, uint32_t level) {
    ++forwarded;
    lastCharacter = character;
    lastLevel = level;
}

int isOnline() { return online; }

void executablePage(void* memory) {
    DWORD previous{};
    assert(VirtualProtect(memory, 1, PAGE_EXECUTE_READ, &previous));
}

uintptr_t makeImage() {
    const auto base = reinterpret_cast<uintptr_t>(VirtualAlloc(nullptr, guard::TitleSize, MEM_RESERVE, PAGE_READWRITE));
    assert(base && VirtualAlloc(reinterpret_cast<void*>(base), 4096, MEM_COMMIT, PAGE_READWRITE));
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = sizeof *dos;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.TimeDateStamp = guard::TitleBuild;
    nt->FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
    nt->OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    nt->OptionalHeader.SizeOfImage = guard::TitleSize;
    for (const auto& check : guard::Sites) {
        auto* location = reinterpret_cast<void*>(base + check.offset);
        assert(VirtualAlloc(location, check.length, MEM_COMMIT, PAGE_READWRITE));
        std::memcpy(location, check.bytes, check.length);
    }
    auto* originalBody = reinterpret_cast<uint8_t*>(base + guard::Degrade);
    // Both paths exit the verified prologue into a test callback and epilogue.
    uint8_t stub[] = {0x48,0xB8,0,0,0,0,0,0,0,0,0xFF,0xD0,0x48,0x83,0xC4,0x40,0x5B,0x5F,0x5E,0x41,0x5E,0x41,0x5F,0xC3};
    const auto callback = reinterpret_cast<uintptr_t>(&record);
    std::memcpy(stub + 2, &callback, sizeof callback);
    std::memcpy(originalBody + 0x13, stub, sizeof stub);
    std::memcpy(originalBody + 0x113, stub, sizeof stub);
    for (const auto& check : guard::Sites) executablePage(reinterpret_cast<void*>(base + check.offset));
    assert(FlushInstructionCache(GetCurrentProcess(), nullptr, 0));
    return base;
}

void testProtocol() {
    static_assert(offsetof(guard::State, control) == 20 && offsetof(guard::State, blocked) == 24);
    assert(guard::eligible(1, 1, guard::Lucia, 1));
    assert(!guard::eligible(1, 1, guard::Lucia, 0));
    assert(!guard::eligible(1, 1, guard::Lucia, 0xFFFFFFFF));
    assert(!guard::eligible(1, 1, 0x072B3FF4u, 2));
}

shvi_script_fn callback{};
void* token{};
int unregisters{};
void unregisterModule(void*) { ++unregisters; }
void testHook() {
    const auto image = makeImage();
    assert(guard::titleHeader(image) && guard::matchesSites(image) && guard::titleImage() == image);
    auto* changed = reinterpret_cast<uint8_t*>(image + guard::Sites[1].offset);
    DWORD previous{};
    assert(VirtualProtect(changed, 1, PAGE_EXECUTE_READWRITE, &previous));
    *changed ^= 1;
    assert(!guard::matchesSites(image) && !guard::titleImage());
    *changed ^= 1;
    executablePage(changed);

    shvi_api fake{};
    fake.size = sizeof fake;
    fake.abi_major = SHVI_ABI_MAJOR;
    fake.game_build = []() { return guard::TitleBuild; };
    fake.is_blocked = isOnline;
    fake.log = [](const char*) {};
    fake.module_unregister = unregisterModule;
    fake.script_register = [](void*, shvi_script_fn fn, void* arg) { callback = fn; token = arg; return 0; };
    assert(shvi_plugin_load(&fake) == SHVI_OK);
    const auto first = token;
    shvi_plugin_unload();
    callback(first);
    assert(!status && !hookEnabled);
    assert(shvi_plugin_load(&fake) == SHVI_OK);
    callback(first);
    assert(!status && !hookEnabled);
    callback(token);
    assert(hookEnabled && !guard::matchesSites(image));
    assert(status && guard::read(status->control) == 7);
    wchar_t name[96]{};
    FILETIME created{};
    assert(channelName(name, created));
    HANDLE external = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, name);
    assert(external);
    auto* client = static_cast<guard::State*>(MapViewOfFile(external, FILE_MAP_ALL_ACCESS, 0, 0, 64));
    assert(client && guard::read(client->createdHi) == created.dwHighDateTime && guard::read(client->createdLo) == created.dwLowDateTime);
    assert(guard::read(client->pid) == GetCurrentProcessId() && guard::read(client->version) == 2);

    auto* callerCode = static_cast<uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    assert(callerCode);
    const uint8_t caller[] = {0x48,0x83,0xEC,0x28,0x48,0xB8,0,0,0,0,0,0,0,0,0xFF,0xD0,0x48,0x83,0xC4,0x28,0xC3};
    const auto target = image + guard::Degrade;
    std::memcpy(callerCode, caller, sizeof caller);
    std::memcpy(callerCode + 6, &target, sizeof target);
    executablePage(callerCode);
    assert(FlushInstructionCache(GetCurrentProcess(), callerCode, sizeof caller));
    nativeReturnAddress = reinterpret_cast<uintptr_t>(callerCode + 16);
    const auto native = reinterpret_cast<DegradeFn>(callerCode);

    native(guard::Lucia, 2);
    assert(guard::read(client->blocked) == 1 && !forwarded);
    native(guard::Lucia, 0);
    assert(forwarded == 1 && lastLevel == 0);
    native(0x072B3FF4u, 2);
    assert(forwarded == 2 && lastCharacter == 0x072B3FF4u);
    reinterpret_cast<DegradeFn>(target)(guard::Lucia, 3);
    assert(forwarded == 3 && lastLevel == 3);
    assert(InterlockedCompareExchange(&client->control, 6, 7) == 7);
    native(guard::Lucia, 4);
    assert(forwarded == 4 && lastLevel == 4 && guard::read(client->blocked) == 1);
    assert(InterlockedCompareExchange(&client->control, 7, 6) == 6);
    native(guard::Lucia, 4);
    assert(forwarded == 4 && guard::read(client->blocked) == 2);
    online = 1;
    native(guard::Lucia, 5);
    assert(forwarded == 5 && lastLevel == 5 && guard::read(client->control) == 4);
    online = 0;
    shvi_plugin_unload();
    assert(!hookEnabled && !status && !section && guard::matchesSites(image));
    native(guard::Lucia, 6);
    assert(forwarded == 6 && lastLevel == 6);
    assert(shvi_plugin_load(&fake) == SHVI_OK);
    callback(token);
    assert(guard::read(client->control) == 11 && !guard::read(client->blocked));
    assert(InterlockedCompareExchange(&client->control, 6, 7) == 11);
    shvi_plugin_unload();
    assert(!hookEnabled && guard::matchesSites(image) && unregisters == 3);
    assert(guard::read(client->control) == 8);
    UnmapViewOfFile(client);
    CloseHandle(external);
    assert(VirtualFree(callerCode, 0, MEM_RELEASE));
    // The real title image and this fixture stay valid through process exit.
}

} // namespace

int main() {
    testProtocol();
    testHook();
    std::puts("Guard fixtures passed: title fingerprints, real detour and pass-through, Lucia and caller scope, online latch, zero waits, V2 direct toggle/count, unload and stale generation isolation.");
}
