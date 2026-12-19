/* Exercise the production o66 observer, discovery and filter with native call
 * boundaries replaced. Handles stand in for 32-bit LVGL pointers on hosts. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "resource_hook_target.h"

static uintptr_t native(uint32_t address);
static void *pointer(uint32_t id);
#define O66_NATIVE(a) native(a)
#define O66_PTR(a) pointer(a)
#define rh_o66_guard() 1
#include "../src/platform.c"

enum { DISP = 0x20001000, SCREENS = 0x20002000, ROOT = 0x20003000,
       STYLES = 0x20004000, DATA = 0x20005000, FACE = ROOT + 4 * 64 };
static uint32_t objects[5][16], entries[4][2];
static uint16_t pixels[224 * 520];
static uint32_t desc[] = {25 | (18 << 8), 212 | (520 << 16), 448, sizeof(pixels), DATA};
static unsigned rendering, listeners, redraws, scans, allocated, freed, shots, held, released;
static unsigned fail_capture, fail_fence, change_face, engine = 1, selection = 1, clipped;
static unsigned face_slot = FACE, face_listeners, draws;
static int32_t layer[10] = { [8] = 211, [9] = 519 };
static uint16_t color = 0xf800;
static void (*observer)(void *);
static const struct rh_backgrounds all = { .launcher = RH_BG_BLUR, .control_center = RH_BG_BLUR,
    .notifications = RH_BG_BLUR, .widgets = RH_BG_BLUR };

static void *pointer(uint32_t id) {
    if (!id) return NULL;
    if (id == 1) return layer;
    if (id == 2) return surfaces[0].image;
    if (id == DATA) return pixels;
    if (id >= ROOT && id <= FACE) return objects[(id - ROOT) / 64];
    assert(id >= STYLES && id < STYLES + sizeof(entries));
    return entries[(id - STYLES) / 8];
}
uint32_t rh_o66_test_word(uintptr_t a) {
    if (a >= SCREENS && a < SCREENS + 20) return ROOT + (a - SCREENS) * 16;
    switch (a) {
    case RH_FW_DISPLAY_SLOT: case RH_FW_FR_DISPLAY_LIST + 4: return DISP;
    case RH_FW_FR_DISPLAY_LIST: ++scans; return 784;
    case DISP + 684: return SCREENS;
    case DISP + 712: return 5;
    case DISP + 728 + 4: return listeners;
    case RH_LB_MAIN_ROOT_SLOT: return ROOT;
    case RH_LB_CONTROL_PRESENTER_SLOT: return ROOT + 64;
    case RH_LB_MAIN_OWNER: return ROOT + 128;
    case RH_LB_WATCHFACE_ROOT: return face_slot;
    case RH_LB_WATCHFACE_CACHE: return engine;
    case RH_LB_MAIN_LIST: return selection;
    default: return 0;
    }
}
uint8_t rh_o66_read_byte(uintptr_t a) { assert(a == DISP + 58); return rendering ? 2 : 0; }
void rh_o66_test_drop(const char *p) { (void)p; abort(); }
void *rh_platform_alloc(uint32_t n) { assert(n == O66_BLUR_SCRATCH_BYTES); ++allocated; return malloc(n); }
void rh_platform_free(void *p) { ++freed; free(p); }
int rh_platform_open(const char *p, int m) { (void)p; (void)m; abort(); }
int rh_platform_read(int f, void *p, uint32_t n) { (void)f; (void)p; (void)n; abort(); }
void rh_platform_close(int f) { (void)f; abort(); }
int rh_calendar_refresh(void) { abort(); }
const char *rh_calendar_context(const struct rh_calendar_config *c, unsigned i, unsigned j) {
    (void)c; (void)i; (void)j; abort();
}

static void send_event(unsigned code) {
    uint32_t e[7] = {DISP, DISP, code};
    assert(observer); observer(e);
}
static void frame(void) { send_event(53); }
static void add_listener(uint32_t list, void (*cb)(void *), unsigned filter, void *user) {
    assert(list == DISP + 728 && filter == 0x8000 && !user && !listeners);
    ++listeners; observer = cb;
}
static void *active(void *d) { assert(!d); return objects[4]; }
static void invalidate(uint32_t d, const int32_t *area) {
    assert(!rendering && d == DISP && !area[0] && !area[1] && area[2] == 211 && area[3] == 519);
    ++redraws;
}
static void *add_event(void *p, void (*cb)(void *), unsigned code, void *data) {
    assert(p && cb && (code == 0 || code == 35));
    if (cb == face_event) { assert(!data && !face_listeners && code == 35); ++face_listeners; }
    else assert(data);
    return p;
}
static int remove_event(void *p, void (*cb)(void *)) {
    assert(p && cb);
    if (cb == face_event) { assert(face_listeners == 1); --face_listeners; }
    return 1;
}
static void draw_image(void *target, const void *image, const void *area) {
    assert(held && target == layer && area && ((const uint32_t *)image)[7] == (uint32_t)(uintptr_t)desc);
    ++draws;
}
static void draw_launcher(void) {
    uint32_t e[7] = {ROOT, ROOT, 23, 2, 1};
    event(e);
}
static void init_style(void *style) { assert(style); }
static void prop(void *style, unsigned key, uint32_t value) { (void)key; (void)value; assert(style); }
static void add_style(void *p, void *style, uint32_t selector) {
    uint32_t *obj = p, *entry = ptr(obj, 12);
    assert(!selector && !styles(p)); entry[0] = (uint32_t)(uintptr_t)style;
    obj[12] = 1u << 20;
}
static void remove_style(void *p, void *style, uint32_t a, uint32_t b) {
    assert(style && !a && !b && styles(p) == 1); ((uint32_t *)p)[12] = 0;
}
static int area_visible(void *p, int32_t *area) { assert(p && area[3] == 519); return !clipped; }
static void *capture(void *face, unsigned format) {
    assert(!held && face == objects[4] && !rendering && format == 18);
    ++shots;
    frame(); /* The native snapshot may dispatch nested events. */
    assert(rh_platform_backgrounds_commit(&all) == -2252);
    if (fail_capture) return NULL;
    if (change_face) ++selection;
    held = 1;
    for (unsigned i = 0; i < 224 * 520; ++i) pixels[i] = color;
    return desc;
}
static int fence(void) { return fail_fence; }
static void release(void *p) { assert(held && p == desc && !fail_fence); held = 0; ++released; }
static void submit(void *p, unsigned n) { assert(p && n && !fail_fence); }
static uintptr_t native(uint32_t address) {
    switch (address) {
    case RH_LB_DISPLAY_EVENT_ADD: return (uintptr_t)add_listener;
    case RH_CN_SCREEN_ACTIVE: return (uintptr_t)active;
    case RH_FW_INVALIDATE_AREA: return (uintptr_t)invalidate;
    case RH_LB_OBJECT_EVENT_ADD: return (uintptr_t)add_event;
    case RH_LB_OBJECT_EVENT_REMOVE: return (uintptr_t)remove_event;
    case RH_LB_STYLE_INIT: case RH_LB_STYLE_RESET: return (uintptr_t)init_style;
    case RH_LB_STYLE_SET_PROP: return (uintptr_t)prop;
    case RH_LB_OBJECT_ADD_STYLE: return (uintptr_t)add_style;
    case RH_LB_OBJECT_REMOVE_STYLE: return (uintptr_t)remove_style;
    case RH_LB_DRAW_IMAGE_INIT: return (uintptr_t)init_style;
    case RH_CN_DRAW_IMAGE: return (uintptr_t)draw_image;
    case RH_LB_VISIBLE_AREA: return (uintptr_t)area_visible;
    case RH_CN_SNAPSHOT: return (uintptr_t)capture;
    case RH_CN_GPU_FINISH: return (uintptr_t)fence;
    case RH_CN_SNAPSHOT_FREE: return (uintptr_t)release;
    case RH_CN_VG_CACHE_SUBMIT: return (uintptr_t)submit;
    default: abort();
    }
}

static void position(unsigned i, int x, int y) {
    int32_t *a = (int32_t *)objects[i] + 7;
    a[0] = x; a[1] = y; a[2] = x + 211; a[3] = y + 519;
}
static void check_pixels(unsigned w, uint32_t expected) {
    static uint16_t plane[256 * 564], work[O66_BLUR_SCRATCH_BYTES / 2];
    unsigned h = w + 308;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < 256 * h; ++i) plane[i] = (uint16_t)(i * 317u + (i >> 3) * w);
    o66_blur_rgb565_update(plane, 256, w, h, work);
    for (unsigned i = 0; i < 256 * h; ++i) hash = (hash ^ plane[i]) * 16777619u;
    assert(hash == expected); /* Original filter, including untouched row padding. */
}
int main(void) {
    check_pixels(212, 0x4ada5d55u);
    check_pixels(256, 0x8f831fb5u);
    for (unsigned i = 0; i < 4; ++i) {
        objects[i][3] = STYLES + i * 8;
        position(i, 212, 0);
    }
    objects[3][0] = WIDGET_PAGE_CLASS;
    position(4, 0, 0);
    rh_o66_background_screen(1);
    assert(!rh_platform_backgrounds_commit(&all) && listeners == 1 && redraws == 1);
    for (int i = 0; i < 60; ++i) { frame(); rh_platform_backgrounds_poll(); }
    assert(shots == 0 && scans <= 13 && !allocated);
    rendering = 1;
    assert(rh_platform_request_full_redraw() < 0 && redraws == 1);
    rendering = 0;
    /* Continuous screen-on, four directions, bounce and content scrolling. */
    for (unsigned i = 0; i < 4; ++i) {
        int x = i < 2 ? 0 : i == 2 ? 212 : -212;
        int y = i >= 2 ? 0 : i == 0 ? 520 : -520;
        position(i, x / 2, y / 2);
        position(4, -x / 2, -y / 2);
        frame(); assert(valid && shots == i + 1 && pixels[0] == 0x9800);
        position(i, 0, 0);
        for (int n = 0; n < 40; ++n) frame();
        position(i, x / 3, y / 3); frame(); position(i, 0, 0); frame();
        position(i, x, y); position(4, 0, 0); frame();
        assert(!valid && !pending && shots == i + 1);
    }
    color = 0x001f; ++selection; ++engine;
    frame(); rh_platform_backgrounds_poll(); assert(!valid && shots == 4);
    position(0, 0, 0); clipped = 1; frame(); assert(!valid && shots == 4);
    clipped = 0; frame(); assert(valid && shots == 5 && pixels[0] == 19);
    draw_launcher(); assert(draws == 1);
    ++engine; frame(); assert(!valid && shots == 5);
    draw_launcher(); assert(draws == 1);
    position(0, 212, 0); frame();
    /* Recycled identity must not suppress a fresh image. */
    color = 0xf800; position(0, 0, 0); frame();
    assert(valid && shots == 6 && pixels[0] == 0x9800 && allocated == 1);
    position(0, 212, 0); frame(); rh_platform_backgrounds_poll();
    assert(!held && released == shots);
    position(1, 0, 0); fail_capture = 1;
    for (int i = 0; i < 10; ++i) { frame(); frame(); rh_platform_backgrounds_poll(); }
    assert(shots == 9 && !valid); fail_capture = 0;
    position(1, 212, 0); frame();
    change_face = 1; position(1, 0, 0); frame();
    assert(shots == 10 && !valid); change_face = 0;
    rh_platform_backgrounds_poll(); frame(); assert(shots == 11 && valid);
    position(1, 212, 0); frame(); rh_platform_backgrounds_poll();
    fail_fence = 1; position(2, 0, 0); frame();
    assert(held && !valid && shots == 12);
    rh_platform_backgrounds_poll(); frame(); assert(held && shots == 12);
    assert(!rh_platform_backgrounds_commit(&(struct rh_backgrounds){0}));
    assert(held && allocated == freed); fail_fence = 0;
    rh_platform_backgrounds_poll(); assert(!held && !valid);
    assert(!rh_platform_backgrounds_commit(&all) && listeners == 1);
    rh_o66_background_screen(0); frame(); assert(shots == 12);
    rh_o66_background_screen(1); rh_platform_backgrounds_poll(); frame();
    assert(valid && shots == 13);
    position(2, 212, 0); frame(); rh_platform_backgrounds_poll();
    for (int i = 0; i < 128; ++i) {
        face_slot = 0; rh_platform_backgrounds_poll(); assert(!face_listeners);
        position(0, 0, 0); frame(); assert(!valid && !held);
        face_slot = FACE; rh_platform_backgrounds_poll(); frame();
        assert(valid && held && face_listeners == 1 && listeners == 1);
        draw_launcher(); position(0, 212, 0); frame(); rh_platform_backgrounds_poll();
        assert(!held && !valid && !pending);
    }
    assert(draws == 129 && shots == 141 && allocated == 2);
    send_event(35); assert(!valid && !display);
    assert(!rh_platform_backgrounds_commit(&(struct rh_backgrounds){0}));
    assert(!held && !face_listeners && allocated == freed && released == shots - 3);
    puts("o66 page entry, face change, redraw ABI, pixel parity and GPU retirement: PASS");
}
