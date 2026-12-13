#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "resource_hook_target.h"
#include "resource_hook_platform.h"
#include "resource_hook_background.h"

enum {
    /* Slot addresses come from the exact target header so one model serves
     * every o66 firmware. */
    HEADER_SLOT = RH_FW_HEADER_CACHE_SLOT, IMAGE_SLOT = RH_FW_IMAGE_CACHE_SLOT,
    HEADER = 0x20001000, IMAGE = 0x20001100,
    HEAD = 0x20001200, TAIL = 0x20001220,
    RB = 0x20001300, DATA = 0x20001400, PATH = 0x20001500,
    RAM = 0x20000000, FLASH = 0x0c0a0000
};
static uint8_t memory[0x2000], firmware[0x750000], driver[28];
static unsigned drops, change;
static uint32_t display_head;
static unsigned screen_reads;
enum { DISPLAY = RAM + 0x1800, SCREENS = RAM + 0x1c00 };
void rh_o66_test_discover(void);
static const struct rh_rule rules[] = {
    {"/resource/b.bin", RH_THEME_ROOT "test/b.bin"}
};

uint8_t rh_o66_read_byte(uintptr_t addr) {
    if (addr >= RH_FW_POSIX_DRIVER && addr - RH_FW_POSIX_DRIVER < sizeof(driver))
        return driver[addr - RH_FW_POSIX_DRIVER];
    if (addr >= FLASH && addr - FLASH < sizeof(firmware)) return firmware[addr - FLASH];
    assert(addr >= RAM && addr - RAM < sizeof(memory));
    return memory[addr - RAM];
}
static void put(uint32_t addr, uint32_t value) {
    assert(addr >= RAM && addr - RAM <= sizeof(memory) - 4u);
    for (unsigned i = 0; i < 4; i++) memory[addr - RAM + i] = (uint8_t)(value >> (8 * i));
}
uint32_t rh_o66_test_word(uintptr_t addr) {
    if (addr == RH_FW_DISPLAY_SLOT - 16u) return 784u;
    if (addr == RH_FW_DISPLAY_SLOT - 12u) return display_head;
    if (addr == SCREENS) screen_reads++;
    if (addr == HEADER_SLOT) return change == 2 && drops ? IMAGE : HEADER;
    if (addr == IMAGE_SLOT) return IMAGE;
    uint32_t v = 0;
    for (unsigned i = 0; i < 4; i++) v |= (uint32_t)rh_o66_read_byte(addr + i) << (8 * i);
    return v;
}
void rh_o66_test_drop(const char *path) {
    assert(strcmp(path, "/resource/b.bin") == 0);
    drops++;
    if (!change) {
        put(HEAD + 8, 0);
        put(HEADER + 52, HEAD);
    }
}

/* Model only the sequential reads of the v9 background BIN. */
static uint8_t bg_header[12] = {25, 18, 0, 0, 212, 0, 8, 2, 168, 1, 0, 0};
static unsigned bg_cursor, bg_length, bg_opens;
int rh_platform_open(const char *path, int mode) {
    assert(mode == RH_FILE_READ && !strcmp(path, RH_THEME_ROOT "test/bg.bin"));
    bg_cursor = 0;
    bg_opens++;
    return 1;
}
int rh_platform_read(int fd, void *buf, uint32_t n) {
    uint8_t *out = buf;
    assert(fd == 1 && bg_cursor <= bg_length);
    if (n > bg_length - bg_cursor) n = bg_length - bg_cursor;
    for (unsigned i = 0; i < n; i++, bg_cursor++)
        out[i] = bg_cursor < sizeof(bg_header) ? bg_header[bg_cursor] : 0;
    return (int)n;
}
void rh_platform_close(int fd) { assert(fd == 1); }
void *rh_platform_alloc(uint32_t n) { (void)n; return 0; }
void rh_platform_free(void *p) { (void)p; }
int rh_calendar_refresh(void) { return -1; }
const char *rh_calendar_context(const struct rh_calendar_config *cfg, unsigned i, unsigned j) {
    (void)cfg; (void)i; (void)j; return 0;
}
int rh_calendar_image_path(char *out, const char *name) { (void)out; (void)name; return -1; }

/* Use the literal pool loaded by the firmware's LVGL driver initializer.
 * A model populated from the target macros would hide a missing Thumb bit. */
static void check_driver(void) {
#if defined(RH_TARGET_1033) && RH_TARGET_1033
    const uint32_t pool = 0x0c2dd830u;
#else
    const uint32_t pool = 0x0c3250bcu;
#endif
    assert(rh_o66_test_word(pool) == (uintptr_t)rh_platform_driver());
    driver[0] = '/';
    memcpy(driver + 12, firmware + (pool - FLASH) + 16, 16);
    assert(rh_platform_driver_valid());
    assert((uintptr_t)rh_platform_slot() == RH_FW_POSIX_OPEN_SLOT);
    assert((uintptr_t)rh_platform_original() == rh_o66_test_word(RH_FW_POSIX_OPEN_SLOT));
    for (unsigned i = 16; i <= 24; i += 4) {
        driver[i] ^= 1;
        assert(!rh_platform_driver_valid());
        driver[i] ^= 1;
    }
}

static void check_display_list(void) {
    /* Model the live display list relative to the default display slot.
     * In 3.1.33 the former 3.1.28 head slot holds a Thumb function pointer. */
    display_head = DISPLAY;
    put(DISPLAY + 684, SCREENS);
    put(DISPLAY + 712, 1);
    rh_o66_test_discover();
    assert(screen_reads == 1);
    put(DISPLAY + 784, DISPLAY);
    rh_o66_test_discover();
    put(DISPLAY + 784, 0);
    put(DISPLAY + 684, 0xe62c6981u);
    rh_o66_test_discover();
    display_head = 0x0c2665f1u;
    rh_o66_test_discover();
    display_head = 0x0c2665f0u;
    rh_o66_test_discover();
    assert(screen_reads == 1);
}

static void setup(void) {
    memset(memory, 0, sizeof(memory));
    put(HEADER, RH_FW_HEADER_CACHE_CLASS);
    put(IMAGE, RH_FW_IMAGE_CACHE_CLASS);
    put(HEADER + 4, 24); put(HEADER + 44, 4);
    put(IMAGE + 4, 24); put(IMAGE + 44, 4);
    put(HEADER + 48, HEAD); put(HEADER + 52, TAIL);
    put(HEAD, RB); put(HEAD + 8, TAIL);
    put(TAIL, RB + 32); put(TAIL + 4, HEAD);
    put(RB + 16, DATA); put(RB + 48, DATA + 48);
    put(DATA, PATH); put(DATA + 4, 1);
    put(DATA + 48, PATH + 32); put(DATA + 52, 1);
    strcpy((char *)memory + PATH - RAM, "/resource/a.bin");
    strcpy((char *)memory + PATH - RAM + 32, "/resource/b.bin");
    drops = 0;
}
int main(int argc, char **argv) {
    assert(argc == 2);
    FILE *file = fopen(argv[1], "rb");
    assert(file);
    /* The AP image length differs per exact firmware; read what is there. */
    size_t length = fread(firmware, 1, sizeof(firmware), file);
    assert(length > 0x700000u && length <= sizeof(firmware));
    (void)length;
    assert(fclose(file) == 0);
    struct rh_mapping_view view = rh_rules_view(rules, 1);
    assert(rh_o66_guard());
    check_driver();
    check_display_list();
    setup();
    /* Any single byte of a guarded entry must break the identity check. */
    const uint32_t guarded = RH_CN_INVALIDATE_BUF & ~1u;
    firmware[guarded - FLASH] ^= 1;
    assert(!rh_o66_guard());
    assert(rh_platform_retire_mapped_images(&view) == -1 && drops == 0);
    firmware[guarded - FLASH] ^= 1;
    assert(rh_platform_retire_mapped_images(&view) == 0 && drops == 1);
    assert(rh_o66_test_word(HEADER + 48) == HEAD);
    assert(rh_platform_retire_mapped_images(&view) == 0 && drops == 1);
    setup();
    change = 1;
    assert(rh_platform_retire_mapped_images(&view) == -1 && drops == 1);
    setup();
    change = 2;
    assert(rh_platform_retire_mapped_images(&view) == -1 && drops == 1);
    setup();
    put(TAIL + 4, 0);
    assert(rh_platform_retire_mapped_images(&view) == -1 && drops == 0);
    const struct rh_backgrounds bg = {
        .launcher = RH_THEME_ROOT "test/bg.bin", .notifications = RH_BG_BLUR,
    };
    bg_length = sizeof(bg_header) + 424u * 520u;
    assert(!rh_platform_backgrounds_stage(&bg) && bg_opens == 1);
    const struct rh_backgrounds widgets = {.widgets = RH_THEME_ROOT "test/bg.bin"};
    assert(!rh_platform_backgrounds_stage(&widgets) && bg_opens == 2);
    bg_length--;
    assert(rh_platform_backgrounds_stage(&widgets) == -2221);
    assert(rh_platform_backgrounds_stage(&bg) == -2221);
    bg_length += 2;
    assert(rh_platform_backgrounds_stage(&bg) == -2221);
    bg_length--;
    bg_header[8] |= 1u;
    assert(rh_platform_backgrounds_stage(&bg) == -2221);
    bg_header[8] &= (uint8_t)~1u; bg_header[4] = 211;
    assert(rh_platform_backgrounds_stage(&bg) == -2221);
    puts("o66 exact fingerprint and per-file cache retirement: PASS");
    return 0;
}
