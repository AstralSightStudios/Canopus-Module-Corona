/* N67 LVGL 8. Use the launcher's own snapshot format and the device's MiSans
 * fonts. Only the current app-69 widget borrows our snapshot. The stock
 * calendar retains its own source and remains free to run event_new_day. */
#include "canopus_target_config.h"
#define N_CALL(address, type) ((type)(uintptr_t)(address))

static const uint32_t *published_calendar;
static uint32_t published_date;
int rh_n67_calendar_owned(void) { return published_calendar != 0; }

static int n67_date(struct rh_calendar_date *d) {
    uint32_t ts[3] = {0}, tm[12] = {0};
    if (N_CALL(CANOPUS_SUP_CLOCK_GETTIME, int (*)(int, void *))(0, ts) ||
        ts[2] >= 1000000000u ||
        !N_CALL(RH_N67_LOCALTIME, void *(*)(const void *, void *))(ts, tm) ||
        tm[3] > 31u || tm[4] > 11u || tm[5] > 8099u || tm[6] > 6u) return -1;
    d->year = (int32_t)tm[5] + 1900;
    d->month = (int32_t)tm[4] + 1;
    d->day = (int32_t)tm[3];
    d->weekday = tm[6] ? (int32_t)tm[6] - 1 : 6; /* Monday first in CRPack */
    d->locale = 0;
    return rh_calendar_date_valid(d) ? 0 : -1;
}

static int n67_ram(uintptr_t p) {
    /* A launcher record needs 32 bytes, a widget at least 40. */
    return !(p & 3u) && ((p >= 0x20000000u && p <= 0x201fffd8u) ||
                         (p >= 0x3c000000u && p <= 0x3dffffd8u));
}
static void *calendar_owner(void) {
    /* 24-byte launcher record followed by LVGL's prev and next links.
     * Re-read on every publication. No object pointer survives a UI tick. */
    const volatile uint32_t *list = (const volatile uint32_t *)(uintptr_t)FW_LAUNCHER_ITEM_LIST;
    if (list[0] != 24u) return 0;
    uintptr_t node = list[1], prev = 0;
    for (unsigned n = 0; node && n < 128u; ++n) {
        if (!n67_ram(node)) return 0;
        const volatile uint32_t *item = (const volatile uint32_t *)node;
        if (item[6] != prev) return 0;
        if ((item[0] & 0xffffu) == 69u) {
            uintptr_t widget = item[4];
            return !(item[5] & 1u) && n67_ram(widget) ? (void *)widget : 0;
        }
        prev = node;
        node = item[7];
    }
    return 0;
}
static const uint32_t *image_source(const void *image) {
    /* The source (file string or descriptor) follows the 36-byte v8 object. */
    return ((const uint32_t *const volatile *)image)[9];
}
static int bind_calendar(void *widget, const uint32_t *src) {
    N_CALL(FW_LV_IMAGE_SET_SRC, void (*)(void *, const void *))(widget, src);
    if (image_source(widget) != src) return -1;
    N_CALL(RH_N67_OBJ_INVALIDATE, void (*)(void *))(widget);
    return 0;
}
static void release_calendar(const uint32_t *src) {
    if (src && src != N_CALENDAR_SLOT)
        N_CALL(RH_N67_SNAPSHOT_FREE, void (*)(const void *))(src);
}

static int calendar_label(void *image, const struct rh_calendar_config *c,
                          const struct rh_calendar_date *date, unsigned id) {
    /* Sizes are validated before exchange, so each slot is created once,
     * like the SDK's v8 Manager font roles. No font files in the CRPack. */
    static void *fonts[2];
    const struct rh_calendar_item *item = &c->items[id];
    const char *text;
    char decimal[3];
    if (rh_calendar_item_context(c, date, id, &text)) return -1;
    if (!text && id == 1) {
        rh_calendar_decimal(decimal, (unsigned)date->day);
        text = decimal;
    }
    if (!text || !*text) return -1;
    void *font = fonts[id-1u];
    if (!font) {
        font = N_CALL(FW_LVX_FONT_CREATE, void *(*)(const char *, int16_t, int16_t))(
            id == 1 ? "MiSans-Medium" : "MiSans-Demibold", (int16_t)item->size, 0);
        if (!font || (uintptr_t)font == RH_N67_FALLBACK_FONT) return -1;
        fonts[id-1u] = font;
    }
    typedef void (*set_font_fn)(void *, void *, uint32_t);
    N_CALL(FW_LV_OBJECT_SET_TEXT_FONT, set_font_fn)(image, font, 0);
    void *label = N_CALL(FW_LV_LABEL_CREATE, void *(*)(void *))(image);
    if (!label) return -1;
    N_CALL(FW_LV_OBJECT_SET_TEXT_FONT, set_font_fn)(label, font, 0);
    N_CALL(FW_LV_LABEL_SET_TEXT, void (*)(void *, const char *))(label, text);
    N_CALL(RH_N67_TEXT_COLOR, void (*)(void *, uint32_t, uint32_t))(
        label, 0xff000000u | item->color, 0);
    N_CALL(RH_N67_TEXT_ALIGN, void (*)(void *, uint32_t, uint32_t))(label, 2, 0);
    N_CALL(RH_N67_OBJ_ALIGN, void (*)(void *, uint32_t, int32_t, int32_t))(
        label, item->align, item->x, item->y);
    return 0;
}
static const uint32_t *compose_calendar(const struct rh_calendar_config *c,
                                        const struct rh_calendar_date *date) {
    typedef void (*size_fn)(void *, int32_t, int32_t);
    const uint32_t *snapshot = 0;
    void *root = N_CALL(FW_LV_OBJECT_CREATE, void *(*)(void *))(0);
    if (!root) return 0;
    N_CALL(FW_LV_OBJECT_SET_SIZE, size_fn)(root, 200, 200);
    void *image = N_CALL(FW_LV_IMAGE_CREATE, void *(*)(void *))(root);
    if (image) {
        N_CALL(FW_LV_IMAGE_SET_SRC, void (*)(void *, const void *))(
            image, "S:" RH_N67_CALENDAR_PATH);
        N_CALL(FW_LV_OBJECT_SET_SIZE, size_fn)(image, 96, 96);
        if (image_source(image) && !calendar_label(image, c, date, 2) &&
            !calendar_label(image, c, date, 1))
            snapshot = N_CALL(RH_N67_SNAPSHOT_TAKE, const uint32_t *(*)(void *, unsigned))(image, 5);
    }
    N_CALL(RH_N67_OBJ_DELETE, void (*)(void *))(root);
    return snapshot;
}

int rh_n67_render_calendar(const struct rh_calendar_config *c, unsigned force) {
    char mapped[RH_PATH];
    if (force) published_date = 0;
    if (!N_CALENDAR_MATCHES() || !rh_platform_driver_valid()) return -2154;
    if (!c || !archive_map || archive_map(RH_N67_CALENDAR_PATH, mapped) != 1) {
        if (force) {
            if (!rh_n67_cache_ready()) return -2154;
            int rc = stock_calendar_refresh();
            if (rc) return rc;
        }
        if (published_calendar) {
            void *widget = calendar_owner();
            if (!widget) return 0; /* Defer release until detachment is known. */
            if (image_source(widget) == published_calendar &&
                (!calendar_valid(N_CALENDAR_SLOT) || bind_calendar(widget, N_CALENDAR_SLOT))) return -2156;
            release_calendar(published_calendar);
            published_calendar = 0;
        }
        return 0;
    }
    void *widget = calendar_owner();
    if (!widget || !N_CALENDAR_SLOT) return 0;
    const uint32_t *source = image_source(widget);
    if (source != N_CALENDAR_SLOT && (!published_calendar || source != published_calendar)) return 0;
    if (!calendar_valid(N_CALENDAR_SLOT)) return -2154;
    struct rh_calendar_date date;
    if (n67_date(&date)) return -2155;
    uint32_t stamp = ((unsigned)date.year * 100u + (unsigned)date.month) * 100u + (unsigned)date.day;
    if (stamp == published_date && published_calendar) {
        if (source == published_calendar) return 0;
        return bind_calendar(widget, published_calendar) ? -2156 : 0;
    }
    if (!rh_n67_cache_ready()) return -2154;
    const uint32_t *next = compose_calendar(c, &date);
    if (!calendar_valid(next)) { release_calendar(next); return -2156; }
    /* Snapshotting may dispatch callbacks. Never touch an obsolete widget
     * or replace an unrelated source if the launcher changed in the meantime. */
    if (calendar_owner() != widget || image_source(widget) != source) {
        release_calendar(next);
        return 0;
    }
    if (bind_calendar(widget, next)) { release_calendar(next); return -2156; }
    const uint32_t *old = published_calendar;
    published_calendar = next;
    published_date = stamp;
    release_calendar(old);
    return 0;
}
#undef N_CALL
