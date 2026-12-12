/* Exact o66 3.1.28 resource ABI and entry receipts.
 * Source: Magic's same-AP adapter, AGPL-3.0; see targets/xiaomi-band-10-3.1.28/README.md. */
#ifndef RESOURCE_HOOK_O66_H
#define RESOURCE_HOOK_O66_H
#include <stdint.h>

#define RH_O66_SCREEN_ACTIVE RH_CN_SCREEN_ACTIVE
#define RH_O66_INVALIDATE RH_FW_INVALIDATE_AREA
#define RH_O66_GPU_FINISH RH_CN_GPU_FINISH

int rh_o66_calendar_restore(void);
void rh_o66_background_screen(int);
#if defined(RH_O66_PLATFORM_TEST)
uint8_t rh_o66_read_byte(uintptr_t);
#else
static inline uint8_t rh_o66_read_byte(uintptr_t addr) {
    return *(const volatile uint8_t *)addr;
}
#endif
/* The identity guard re-reads a fixed set of entry words and the firmware
 * version string. Every o66 firmware supplies its own table, so a mismatched
 * image cannot reach native cache or calendar state. */
static inline int rh_o66_guard(void) {
    static const uint8_t version[8] = RH_O66_VERSION_BYTES;
    static const uint32_t checks[][3] = RH_O66_GUARD_WORDS;
    for (unsigned i = 0; i < sizeof(version); i++)
        if (rh_o66_read_byte(RH_O66_VERSION_ADDRESS + i) != version[i]) return 0;
    for (unsigned i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        for (unsigned j = 0; j < 8; j++)
            if (rh_o66_read_byte(checks[i][0] + j) !=
                (uint8_t)(checks[i][1 + j / 4] >> (8 * (j % 4))))
                return 0;
    }
    return 1;
}
#endif
