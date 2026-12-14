/* Title layout used by the compiled Mandy payload. ABI and input reference:
 * ABI order and input signature: https://github.com/viper-community/viper/tree/e05638128b3624caecafd74a8b3d2145ba6bb59a/crates/viper-layout/src
 * GPL-3.0-or-later. */
#pragma once

#define GAME_INPUT_RVA 0x01bae8b0u
#define GAME_DATA_RVA 0x067e2000u
#define GAME_DATA_SPAN 0x043ec398u
/* FNV-1a of the title's x64 function table (begin/end/unwind RVAs, independent of load address). */
#define GAME_FUNCTION_LAYOUT UINT64_C(0xebf26f40207b1bb3)
#define LINK_IMPORT_COUNT 23

static const uint8_t game_input_signature[] = {
    0x56, 0x57, 0x53, 0x48, 0x83, 0xec, 0x30, 0x8b, 0x35, 0x93, 0x56, 0xe0,
    0x08, 0xb1, 0x01, 0x83, 0xce, 0x08, 0xe8, 0x49, 0xea, 0x40, 0x03,
};

/* First the link ABI slots in order, then the named helper slots in the payload. */
static const struct {
    uint32_t slot;
    const char *name;
} game_imports[] = {
    {0x067948f0u, "malloc"},
    {0x067948e8u, "free"},
    {0x067948f8u, "realloc"},
    {0x06794548u, "abort"},
    {0x06794358u, "memcpy"},
    {0x06794360u, "memmove"},
    {0x06794368u, "memset"},
    {0x06794350u, "memcmp"},
    {0x067942e8u, "__CxxFrameHandler3"},
    {0x067934a0u, "CreateThread"},
    {0x067934b8u, "GetCurrentThreadId"},
    {0x06793b98u, "Sleep"},
    {0x06793aa8u, "AcquireSRWLockExclusive"},
    {0x06793b00u, "ReleaseSRWLockExclusive"},
    {0x06793550u, "QueryPerformanceCounter"},
    {0x06793558u, "QueryPerformanceFrequency"},
    {0x06793be8u, "OutputDebugStringA"},
    {0x06793900u, "CreateFileW"},
    {0x06793970u, "ReadFile"},
    {0x067939a0u, "WriteFile"},
    {0x06793930u, "FlushFileBuffers"},
    {0x067939e0u, "CloseHandle"},
    {0x06793518u, "GetModuleFileNameW"},
    {0x06793950u, "GetFileAttributesW"},
    {0x067938f8u, "CreateDirectoryW"},
    {0x06793908u, "DeleteFileW"},
    {0x06793d88u, "MoveFileExW"},
    {0x06793920u, "FindFirstFileW"},
    {0x06793928u, "FindNextFileW"},
    {0x06793918u, "FindClose"},
    {0x06793a68u, "VirtualAlloc"},
    {0x06793a78u, "VirtualQueryEx"},
    {0x067934a8u, "GetCurrentProcess"},
};
