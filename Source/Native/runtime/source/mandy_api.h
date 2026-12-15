/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <windows.h>
#include <stdint.h>

#ifdef MANDY_RUNTIME_BUILD
#define MANDY_API __declspec(dllexport)
#else
#define MANDY_API __declspec(dllimport)
#endif

enum MandyStatus { MandyFailed = -1, MandyWaiting, MandyReady };
enum MandyCommand { MandyNoCommand, MandyMenu, MandyRestore };

#ifdef __cplusplus
extern "C" {
#endif
MANDY_API int MandyStartV1(void *image, DWORD timestamp);
MANDY_API void MandyInputV1(uint32_t navigation, enum MandyCommand command);
#ifdef __cplusplus
}
#endif
