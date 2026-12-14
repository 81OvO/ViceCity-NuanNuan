#pragma once

#include "game.hpp"

#include <bcrypt.h>
#include <string_view>

namespace live {

class Bridge {
    using Gate = int (*)(unsigned, uint32_t);
    HMODULE module_{};
    Gate gate_{};
    bool checked_{}, known038_{};

    static bool isKnown038(HMODULE module) {
        constexpr std::array<std::string_view, 6> releases{
            "839A7BB4CCC32EE5A1611F2E8A7692C33062EA90B692D031B99B8959487C78F1", // NPC-000038
            "4CC795098C3EB4388A39690C0E12E07CBC1E994E0CE482E5692D7EE24AA6A1DA", // AdjustableSkin
            "DD65869EBA0703A681A99C96BA780BF182E535CF959DF2332C9E3E23A4BA9F0C", // NativeSkin
            "F290DA99880C40852212C30B6B5861EBD6DAA8BC898A321C1986D03A92A908B9", // PricillaTone
            "A0D502D5BA5E231BBEED43C846E4ECF5C59B82640C7526F65A2453884811FEC5", // MandyTone
            "D3C11A99381A97EEC8BAB9D5FC17EAF5E5B552E12DA74BC248E838B9A696B364", // Palette
        };
        std::vector<wchar_t> path(32768);
        const auto length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (!length || length == path.size()) return false;
        const HANDLE file = CreateFileW(path.data(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                                        OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{};
        bool match = false;
        if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= 4 * 1024 * 1024) {
            std::vector<UCHAR> bytes(static_cast<size_t>(size.QuadPart));
            DWORD read{};
            std::array<UCHAR, 32> actual{};
            if (ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr) && read == bytes.size() &&
                BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, bytes.data(), read,
                           actual.data(), static_cast<ULONG>(actual.size())) >= 0) {
                constexpr char Hex[] = "0123456789ABCDEF";
                std::array<char, 64> digest{};
                for (size_t i = 0; i < actual.size(); ++i) {
                    digest[i * 2] = Hex[actual[i] >> 4];
                    digest[i * 2 + 1] = Hex[actual[i] & 15];
                }
                match = std::ranges::find(releases, std::string_view(digest.data(), digest.size())) != releases.end();
            }
        }
        CloseHandle(file);
        return match;
    }

    int call(unsigned command, makeup::Ped ped) const {
        if (!gate_) return supported() ? (command == 1 || command == 2 ? 2 : 1) : 0;
        int value{};
        return makeup::guardedCall(value, gate_, command, ped.wearer) ? value : 0;
    }

public:
    void poll() {
        const auto loaded = GetModuleHandleW(L"MandyLarpRuntime.dll");
        if (checked_ && module_ == loaded) return;
        checked_ = true;
        module_ = loaded;
        const auto exportAddress = loaded ? GetProcAddress(loaded, "VodkaNativeMakeupV1") : nullptr;
        gate_ = reinterpret_cast<Gate>(reinterpret_cast<uintptr_t>(exportAddress));
        // These exact standalone 038 releases have no donor makeup slots. Their wardrobe remains native.
        known038_ = loaded && !gate_ && isKnown038(loaded);
    }
    bool initialized() const { return module_ != nullptr; }
    bool supported() const { return gate_ || known038_; }
    bool ready(makeup::Ped ped = {}) const { return call(0, ped) == 1; }
    int enter(makeup::Ped ped) const { return call(1, ped); }
    bool leave(makeup::Ped ped) const { return call(2, ped) > 0; }
    bool confirmed(makeup::Ped ped) const { return call(3, ped) == 1; }
    uint64_t now() const { return GetTickCount64(); }
};

} // namespace live
