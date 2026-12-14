#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <limits>

namespace guard {

inline constexpr uint32_t TitleBuild = 1794606036u;
inline constexpr uint32_t TitleSize = 184995840u;
inline constexpr uintptr_t Degrade = 0x027C8C00u;
inline constexpr uintptr_t NativeReturn = 0x03E9299Bu;
inline constexpr uint32_t Lucia = 0xD058819Fu;
inline constexpr uint32_t ChannelMagic = 0x32474D56u;
inline constexpr uint32_t Enabled = 1, Ready = 2, Flags = 3;

static_assert(sizeof(LONG) == sizeof(uint32_t));

struct State {
    volatile LONG magic, version, pid, createdLo, createdHi, control, blocked;
    volatile LONG reserved[9];
};
static_assert(sizeof(State) == 64);

inline uint32_t read(volatile LONG& slot) {
    return static_cast<uint32_t>(InterlockedCompareExchange(&slot, 0, 0));
}

inline void write(volatile LONG& slot, uint32_t value) {
    InterlockedExchange(&slot, static_cast<LONG>(value));
}

inline bool eligible(uintptr_t caller, uintptr_t nativeReturn, uint32_t character, uint32_t level) {
    return nativeReturn && caller == nativeReturn && character == Lucia && level > 0 &&
        level <= static_cast<uint32_t>(std::numeric_limits<int32_t>::max());
}

struct Site { uintptr_t offset; const uint8_t* bytes; size_t length; };

template<size_t N> constexpr Site site(uintptr_t offset, const uint8_t (&bytes)[N]) { return {offset, bytes, N}; }

inline constexpr uint8_t HandlerEntry[] = {0x56,0x57,0x48,0x83,0xEC,0x28,0x83,0x79,0x10,0x00,0x48,0x89,0xCE,0x78,0x2A};
inline constexpr uint8_t HandlerCall[] = {0x48,0x8B,0x06,0x8B,0x08,0x8B,0x50,0x08,0xE8,0xB5,0x23,0x00,0x00};
inline constexpr uint8_t HandlerHash[] = {0x48,0x8B,0x06,0x48,0xB9,0x37,0xB3,0xE1,0xFF,0xEC,0xAE,0x1E,0xB2,0x48,0x89,0x08,0xEB,0xC4};
inline constexpr uint8_t Thunk[] = {0xE9,0xAB,0x3E,0x93,0xFE};
inline constexpr uint8_t DegradeEntry[] = {0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x40,0x85,0xC9,0x0F,0x84,0x00,0x01};
inline constexpr uint8_t DegradeCheck[] = {0xE8,0xD1,0xFD,0xFF,0xFF,0x84,0xC0,0x74,0x50,0x8B,0x4C,0x24,0x2C,0xE8,0xD4};
inline constexpr uint8_t DegradeUpdate[] = {
    0xE8,0x61,0xFE,0xFF,0xFF,0x41,0x8B,0x1E,0x85,0xDB,0x74,0x2D,0x8B,0x44,0x24,0x28,
    0x48,0x8D,0x4C,0x24,0x38,0x89,0xFA,0x89,0x01,0x89,0x59,0x04,0xE8,0x75,0xEC,0xFA,
    0xFF,0x89,0xF1,0x41,0x89,0x5F,0x34,0xE8,0x5A,0xA2,0xFF,0xFF,0x89,0xC0,
};
inline constexpr auto Sites = std::array{
    site(0x03E92970u, HandlerEntry), site(0x03E9298Eu, HandlerCall), site(0x03E929A9u, HandlerHash),
    site(0x03E94D50u, Thunk), site(Degrade, DegradeEntry),
    site(0x027C8CBAu, DegradeCheck), site(0x027C8CDAu, DegradeUpdate),
};

inline bool copyBytes(uintptr_t address, void* output, size_t bytes) {
    SIZE_T got{};
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), output, bytes, &got) && got == bytes;
}

inline bool executable(uintptr_t base, uintptr_t address, size_t length) {
    MEMORY_BASIC_INFORMATION page{};
    if (!VirtualQuery(reinterpret_cast<const void*>(address), &page, sizeof page) || page.State != MEM_COMMIT ||
        reinterpret_cast<uintptr_t>(page.AllocationBase) != base || page.Protect & PAGE_GUARD) return false;
    const auto protect = page.Protect & 0xFF;
    const auto at = address - reinterpret_cast<uintptr_t>(page.BaseAddress);
    return at < page.RegionSize && length <= page.RegionSize - at && (protect == PAGE_EXECUTE ||
        protect == PAGE_EXECUTE_READ || protect == PAGE_EXECUTE_READWRITE || protect == PAGE_EXECUTE_WRITECOPY);
}

inline bool titleHeader(uintptr_t base) {
    IMAGE_DOS_HEADER dos{};
    IMAGE_NT_HEADERS64 nt{};
    return copyBytes(base, &dos, sizeof dos) && dos.e_magic == IMAGE_DOS_SIGNATURE &&
        dos.e_lfanew >= static_cast<LONG>(sizeof dos) && dos.e_lfanew <= 4096 - static_cast<LONG>(sizeof nt) &&
        copyBytes(base + dos.e_lfanew, &nt, sizeof nt) && nt.Signature == IMAGE_NT_SIGNATURE &&
        nt.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 && nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
        nt.FileHeader.TimeDateStamp == TitleBuild && nt.OptionalHeader.SizeOfImage == TitleSize;
}

inline bool matchesSites(uintptr_t base) {
    for (const auto& check : Sites) {
        uint8_t fetched[64]{};
        const auto address = base + check.offset;
        if (check.length > sizeof fetched || !executable(base, address, check.length) ||
            !copyBytes(address, fetched, check.length) || std::memcmp(fetched, check.bytes, check.length)) return false;
    }
    return true;
}

inline uintptr_t titleImage() {
    uintptr_t found{};
    for (uintptr_t address = 0x10000;;) {
        MEMORY_BASIC_INFORMATION page{};
        if (!VirtualQuery(reinterpret_cast<const void*>(address), &page, sizeof page)) break;
        const auto base = reinterpret_cast<uintptr_t>(page.BaseAddress);
        if (page.State == MEM_COMMIT && page.BaseAddress == page.AllocationBase && titleHeader(base)) {
            if (found) return 0;
            found = base;
        }
        const auto next = base + page.RegionSize;
        if (next <= address) break;
        address = next;
    }
    return found && matchesSites(found) ? found : 0;
}

} // namespace guard
