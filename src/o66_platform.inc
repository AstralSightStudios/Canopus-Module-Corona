/* Exact 3.1.28 resource boundaries, adapted from Magic under AGPL-3.0. */
#include "resource_hook_internal.h"

#define O66_FS_DRIVER RH_FW_POSIX_DRIVER
#define O66_POSIX_OPEN RH_FW_POSIX_OPEN
#define O66_IMAGE_CACHE RH_FW_IMAGE_CACHE_SLOT
#define O66_HEADER_CACHE RH_FW_HEADER_CACHE_SLOT

#if defined(RH_O66_PLATFORM_TEST)
uint32_t rh_o66_test_word(uintptr_t);
void rh_o66_test_drop(const char *);
#define word rh_o66_test_word
#else
static uint32_t word(uintptr_t p) { return *(const volatile uint32_t *)p; }
#endif
static int ram(uint32_t p, uint32_t n) {
    return (p >= 0x20000000u && p < 0x20160000u && n <= 0x20160000u - p) ||
           (p >= 0x3c000000u && p < 0x3d000000u && n <= 0x3d000000u - p);
}

void *rh_platform_driver(void) { return (void *)(uintptr_t)O66_FS_DRIVER; }
rh_open_fn *rh_platform_slot(void) { return (rh_open_fn *)(uintptr_t)(O66_FS_DRIVER + 12u); }
rh_open_fn rh_platform_original(void) { return (rh_open_fn)(uintptr_t)O66_POSIX_OPEN; }
int rh_platform_driver_valid(void) {
    return rh_o66_guard() && rh_o66_read_byte(O66_FS_DRIVER) == '/' &&
           word(O66_FS_DRIVER + 4u) == 0 && word(O66_FS_DRIVER + 8u) == 0 &&
           word(O66_FS_DRIVER + 16u) == RH_FW_POSIX_OPEN_B &&
           word(O66_FS_DRIVER + 20u) == RH_FW_POSIX_OPEN_C &&
           word(O66_FS_DRIVER + 24u) == RH_FW_POSIX_OPEN_D;
}

static int cache_chain(uint32_t cache, uint32_t klass, unsigned key) {
    uint32_t node, prev = 0, count = 0;
    if (!ram(cache, 60u) || (cache & 3u) || word(cache) != klass ||
        word(cache + 4u) != 24u || word(cache + 44u) != 4u) return 0;
    for (node = word(cache + 48u); node; node = word(node + 8u)) {
        uint32_t rb, data;
        if (++count > 4096u || (node & 3u) || !ram(node, 12u) || word(node + 4u) != prev)
            return 0;
        rb = word(node);
        if ((rb & 3u) || !ram(rb, 20u)) return 0;
        data = word(rb + 16u);
        if ((data & 3u) || !ram(data, 40u)) return 0;
        if (rh_o66_read_byte(data + key + 4u) == 1u) {
            uint32_t p = word(data + key);
            unsigned i;
            for (i = 0; i < RH_PATH; ++i) {
                uint32_t at = p + i;
                if (!ram(at, 1) && !(at >= RH_FLASH_XIP_START && at < RH_FLASH_XIP_END) &&
                    !(at >= RH_FLASH_CACHED_START && at < RH_FLASH_CACHED_END)) return 0;
                if (!rh_o66_read_byte(at)) break;
            }
            if (i == RH_PATH) return 0;
        }
        prev = node;
    }
    return word(cache + 52u) == prev;
}

static int caches_ready(void) {
    return cache_chain(word(O66_IMAGE_CACHE), RH_FW_IMAGE_CACHE_CLASS, 4u) &&
           cache_chain(word(O66_HEADER_CACHE), RH_FW_HEADER_CACHE_CLASS, 0u);
}
static void drop_path(const char *path) {
#if defined(RH_O66_PLATFORM_TEST)
    rh_o66_test_drop(path);
#else
    ((void (*)(const char *))(uintptr_t)RH_CN_INVALIDATE_BUF)(path);
#endif
}
static int retire_cache(uint32_t slot, unsigned key, const struct rh_mapping_view *view) {
    char path[RH_PATH], mapped[RH_PATH];
    uint32_t cache = word(slot);
    unsigned dropped = 0;
    for (uint32_t node = word(cache + 48u); node;) {
        uint32_t data = word(word(node) + 16u);
        if (rh_o66_read_byte(data + key + 4u) != 1u) {
            node = word(node + 8u);
            continue;
        }
        uint32_t source = word(data + key);
        for (unsigned i = 0; i < RH_PATH; ++i)
            if (!(path[i] = (char)rh_o66_read_byte(source + i))) break;
        if (rh_resolve_view(view, path, mapped) != 1) {
            node = word(node + 8u);
            continue;
        }
        drop_path(path);
        /* Firmware may detach both caches and free the source. No borrowed
         * node/source survives the call, and an ineffective drop is bounded. */
        if (++dropped > 4096u || word(slot) != cache || !caches_ready()) return -1;
        for (uint32_t p = word(cache + 48u); p; p = word(p + 8u))
            if (p == node) return -1;
        node = word(cache + 48u);
    }
    return 0;
}
int rh_platform_retire_mapped_images(const struct rh_mapping_view *view) {
    if (rh_validate_view(view)) return -1;
    if (!view->count) return 1;
    if (!rh_o66_guard() || !caches_ready()) return -1;
    if (retire_cache(O66_HEADER_CACHE, 0u, view)) return -1;
    return retire_cache(O66_IMAGE_CACHE, 4u, view);
}
int rh_platform_retire_images(const struct rh_state *state) {
    if (!state) return -1;
    struct rh_mapping_view view = rh_rules_view(state->rules, state->count);
    return rh_platform_retire_mapped_images(&view);
}

#ifndef O66_NATIVE
#define O66_NATIVE(a) (a)
#endif
#define N(a,t) ((t)(uintptr_t)O66_NATIVE(a))

static uint32_t o66_display(void) {
    uint32_t d = word(RH_FW_DISPLAY_SLOT);
    return !(d & 3u) && ram(d, RH_FW_DISPLAY_NODE_SIZE) ? d : 0;
}
static int o66_rendering(uint32_t d) {
    return (rh_o66_read_byte(d + 58u) & 2u) != 0;
}
int rh_platform_redraw_ready(void) {
    return rh_platform_driver_valid() && o66_display() &&
           N(RH_O66_SCREEN_ACTIVE, void *(*)(void *))(0) != 0;
}
int rh_platform_request_full_redraw(void) {
    const int32_t area[4] = {0, 0, 211, 519};
    if (!rh_o66_guard()) return -1;
    uint32_t d = o66_display();
    if (!d || o66_rendering(d) || !N(RH_O66_SCREEN_ACTIVE, void *(*)(void *))(0)) return -1;
    /* Both o66 builds bind _lv_inv_area(display, area). */
    N(RH_FW_INVALIDATE_AREA, void (*)(uint32_t, const int32_t *))(d, area);
    return 0;
}
int rh_platform_refresh_mapped_images(const struct rh_mapping_view *previous,
                                      const struct rh_mapping_view *current) {
    /* Exact o66 reload retires native file decoders; the following stage
     * invalidates the active screen. Existing geometry is intentionally kept. */
    return rh_validate_view(current) || (previous && rh_validate_view(previous)) ? -1 : 0;
}
int rh_platform_refresh_images(const struct rh_state *state) {
    if (!state) return -1;
    struct rh_mapping_view view = rh_rules_view(state->rules, state->count);
    return rh_platform_refresh_mapped_images(0, &view);
}

int rh_platform_calendar_affected(const struct rh_mapping_view *previous,
                                  const struct rh_mapping_view *current) {
    char path[RH_PATH];
    return rh_resolve_view(current, RH_CALENDAR_BACKGROUND, path) == 1 ||
           (previous && rh_resolve_view(previous, RH_CALENDAR_BACKGROUND, path) == 1);
}
int rh_platform_refresh_calendar(void) { return rh_calendar_refresh(); }
int rh_platform_calendar_retire(const struct rh_calendar_config *config) {
    char path[RH_PATH];
    if (!rh_o66_guard() || ((int (*)(void))(uintptr_t)RH_O66_GPU_FINISH)() ||
        !caches_ready()) return -1;
    drop_path(RH_CALENDAR_OUTPUT);
    drop_path(RH_CALENDAR_BACKGROUND);
    drop_path(RH_CALENDAR_BANK0);
    drop_path(RH_CALENDAR_BANK1);
    if (config) for (unsigned i = 0; i < 3; ++i) {
        if (config->items[i].type != RH_CALENDAR_IMAGE) continue;
        for (unsigned j = 0; j < config->items[i].count; ++j) {
            if (rh_calendar_image_path(path, rh_calendar_context(config, i, j))) return -1;
            drop_path(path);
        }
    }
    return 0;
}
void rh_platform_calendar_publish(void) {
    if (!rh_o66_guard()) return;
    ((void (*)(void))(uintptr_t)RH_FW_CALENDAR_PUBLISH)();
    (void)rh_platform_request_full_redraw();
}

#include "o66_backgrounds.inc"
