/* SPDX-License-Identifier: GPL-3.0-or-later
 * Exercise the runtime control channel only. No title, hooks or live session. */
#include "runtime.c"

static void unused_handler(uint32_t who, uint32_t level) { (void)who; (void)level; }
int main(void) {
    native_degrade = unused_handler;
    guard_set_available(true);
    if (!guard_channel) return 2;
    printf("%lu %llu\n", GetCurrentProcessId(),
        ((unsigned long long)(uint32_t)guard_channel->created_hi << 32) | (uint32_t)guard_channel->created_lo);
    fflush(stdout);
    int op;
    while ((op = getchar()) != EOF && op != 'q') {
        switch (op) {
        case 'p': guard_set_available(false); break;
        case 'r': guard_set_available(true); break;
        case 'c': InterlockedIncrement(&guard_channel->blocked); break;
        case '?': break;
        default: continue;
        }
        printf("%u\n", (unsigned)(guard_channel->control & GuardFlags));
        fflush(stdout);
    }
    UnmapViewOfFile(guard_channel);
    return 0;
}
