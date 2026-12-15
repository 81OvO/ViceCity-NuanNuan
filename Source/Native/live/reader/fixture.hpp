#pragma once
namespace wardrobe_fixture {
using namespace nuannuan_npc_appearance;
constexpr nn::Entity Ref{0x1234u, 0x9876u};
constexpr uint64_t Model = 0x95460BFDB3907738ULL;
constexpr uint32_t Head = 0xCC0BA891, Hair = 0x999E33C4, FaceCategory = 0x378AD10C, HairCategory = 0x864B03AE;
constexpr uint32_t Variant = 0xE1A0B7CD, Pack = 0xAB010208, LoosePart = 0x6970846A;
constexpr uint32_t Ecs = PedDomain | 1 | 0x00800000;
constexpr uint32_t ColumnCount = 77;
constexpr size_t Rdata = 0x05F41000;
constexpr uint16_t DenseSlot = 1;
constexpr size_t Stride = 0x400;

template <class T> void put(uint8_t* base, size_t offset, const T& value)
{
    std::memcpy(base + offset, &value, sizeof(value));
}

struct Fixture {
    uint8_t* image;
    alignas(16) uint8_t game_ped[0xA0]{}, model[0x1D0]{}, owners[Stride * 2]{};
    alignas(16) uint8_t block[9 * 0x28]{}, def[9][0x80]{}, kits[9][0x40]{};
    uint32_t loose_hash = LoosePart;
    uintptr_t loose[2]{};
    Span spans[ColumnCount]{};
    uint16_t indices[ColumnCount * 2]{};
    uint8_t* owner = owners + Stride * DenseSlot;

    Fixture() : image(static_cast<uint8_t*>(VirtualAlloc(nullptr, TitleImageSize, MEM_RESERVE, PAGE_NOACCESS)))
    {
        assert(image != nullptr);
        assert(VirtualAlloc(image, 0x1000, MEM_COMMIT, PAGE_READWRITE) != nullptr);
        assert(VirtualAlloc(image + Rdata, 0x1000, MEM_COMMIT, PAGE_READWRITE) != nullptr);
        assert(VirtualAlloc(image + (PedColumns & ~size_t(0xFFF)), 0x1000, MEM_COMMIT, PAGE_READWRITE) != nullptr);

        IMAGE_DOS_HEADER dos{};
        dos.e_magic = IMAGE_DOS_SIGNATURE;
        dos.e_lfanew = 0x80;
        put(image, 0, dos);
        IMAGE_NT_HEADERS64 pe{};
        pe.Signature = IMAGE_NT_SIGNATURE;
        pe.FileHeader.Machine = IMAGE_FILE_MACHINE_AMD64;
        pe.FileHeader.TimeDateStamp = TitleBuild;
        pe.FileHeader.NumberOfSections = 2;
        pe.FileHeader.SizeOfOptionalHeader = sizeof(pe.OptionalHeader);
        pe.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
        pe.OptionalHeader.SizeOfImage = TitleImageSize;
        put(image, dos.e_lfanew, pe);
        IMAGE_SECTION_HEADER sections[2]{};
        sections[0].VirtualAddress = Rdata;
        sections[0].Misc.VirtualSize = 0x008A0C0C;
        sections[0].Characteristics = IMAGE_SCN_MEM_READ;
        sections[1].VirtualAddress = 0x067E2000;
        sections[1].Misc.VirtualSize = 0x043EC398;
        sections[1].Characteristics = IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE;
        put(image, dos.e_lfanew + sizeof(pe), sections);
        DWORD previous{};
        assert(VirtualProtect(image + Rdata, 0x1000, PAGE_READONLY, &previous));

        put(image, PedColumns, ColumnCount);
        put(image, PedIndexTable, reinterpret_cast<uintptr_t>(indices));
        put(image, PedSpans, reinterpret_cast<uintptr_t>(spans));
        spans[WardrobeSlot] = {reinterpret_cast<uintptr_t>(owners), Stride};
        indices[ColumnCount + WardrobeSlot] = DenseSlot;
        put(game_ped, 0, reinterpret_cast<uintptr_t>(image + Rdata + 0x40));
        put(game_ped, 0x20, reinterpret_cast<uintptr_t>(model));
        put(game_ped, 0x30, uint8_t{3});
        put(game_ped, 0x9C, Ecs);
        put(model, 0x60, Model);
        put(owner, 8, reinterpret_cast<uintptr_t>(game_ped) | 3u);
        put(owner, KitCount, uint32_t{2});
        put(owner, KitBlocks, reinterpret_cast<uintptr_t>(block));
        put(owner, PartCount, uint32_t{1});
        put(owner, PartArray, reinterpret_cast<uintptr_t>(loose));
        loose[0] = reinterpret_cast<uintptr_t>(&loose_hash);

        kit(0, Head, FaceCategory, Variant, Variant);
        kit(1, Hair, HairCategory, Variant, uint32_t{0x44E21C90});
        raw(0x10, Pack);
    }

    ~Fixture() { VirtualFree(image, 0, MEM_RELEASE); }

    void kit(size_t i, uint32_t id, uint32_t category, uint32_t variant, uint32_t mirrored)
    {
        assert(i < 9);
        if (i % 3 == 0) put(owner, KitBlocks + i / 3 * sizeof(uintptr_t), reinterpret_cast<uintptr_t>(block + i * 0x28));
        put(block, i * 0x28, reinterpret_cast<uintptr_t>(def[i]));
        put(block, i * 0x28 + 8, reinterpret_cast<uintptr_t>(kits[i]));
        put(def[i], 0x50, id);
        put(def[i], 0x54, category);
        put(def[i], 0x3C, variant);
        put(kits[i], 0, id);
        put(kits[i], 8, mirrored);
    }

    void raw(size_t offset, uint32_t pack)
    {
        put(kits[0], offset, Head);
        put(kits[0], offset + 4, pack);
        put(kits[0], offset + 8, uint32_t{0xFF0F0411});
    }
};

}
