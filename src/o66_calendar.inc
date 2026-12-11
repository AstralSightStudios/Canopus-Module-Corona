/* O66NFC 3.1.28: independent v9 calendar render tree and native BIN banks. */
#define N(a,t) ((t)(uintptr_t)(a))
static uint32_t word(uintptr_t p) { return *(const volatile uint32_t *)p; }
static void zero(void *p,unsigned n) { uint8_t *b=p;while(n--) *b++=0; }
int rh_calendar_native_date(struct rh_calendar_date *out) {
    uint32_t ts[3], tm[12];
    char localized[16];
    struct rh_calendar_date d;
    unsigned i;
    if (!out || !rh_o66_guard()) return -1;
    zero(ts, sizeof(ts)); zero(tm, sizeof(tm)); zero(localized, sizeof(localized));
    if (N(0x0c0ea201u, int (*)(int, void *))(0, ts) ||
        ts[2] >= 1000000000u || !N(0x0c11cff1u, void *(*)(const void *, void *))(ts, tm) ||
        tm[5] > 8099u || tm[6] > 6u) return -1;
    d.year = (int32_t)tm[5] + 1900; d.month = (int32_t)tm[4] + 1;
    d.day = (int32_t)tm[3]; d.weekday = tm[6] ? (int32_t)tm[6] - 1 : 6;
    if (!rh_calendar_date_valid(&d)) return -1;
    N(0x0c2b4b21u, void (*)(int, char *))((int)tm[6], localized);
    d.locale = 2166136261u;
    for (i = 0; i < sizeof(localized) && localized[i]; i++)
        d.locale = (d.locale ^ (uint8_t)localized[i]) * 16777619u;
    *out = d; return 0;
}
/* Keep sources, wrappers and tree alive across an unsuccessful GPU fence.
 * A single bounded quarantine is retried before any new generation. */
static struct {
    void *root, *snapshot, *fonts[3];
    char paths[3][RH_PATH];
    unsigned busy;
} owned;
static void cleanup(void) {
    unsigned i;
    if (owned.root) N(0x0c2bdc49u, void (*)(void *))(owned.root);
    if (owned.snapshot) N(0x0c46bde5u, void (*)(void *))(owned.snapshot);
    for (i = 0; i < 3; i++) {
        if (owned.fonts[i]) N(0x0c351659u, void (*)(void *))(owned.fonts[i]);
        owned.fonts[i] = 0;
    }
    owned.root = owned.snapshot = 0;
}
static int item(void *image, const struct rh_calendar_config *c,
                const struct rh_calendar_date *d, unsigned i) {
    const struct rh_calendar_item *p = &c->items[i];
    const char *context;
    void *obj, *font;
    char text[16];
    uint32_t color;
    if (rh_calendar_item_context(c, d, i, &context)) return -1;
    if (p->type == RH_CALENDAR_NONE) return 0;
    if (p->type == RH_CALENDAR_IMAGE) {
        uint32_t info[3] = {0};
        if (!context || rh_calendar_image_path(owned.paths[i], context) ||
            N(0x0c2c38a1u, int (*)(const void *, void *))(owned.paths[i], info) != 1 ||
            !(info[1]&65535u) || !(info[1]>>16)) return -1;
        obj = N(0x0c22d4f5u, void *(*)(void *))(image);
        if (!obj) return -1;
        N(0x0c34ce11u, void (*)(void *, const void *))(obj, owned.paths[i]);
        if (!word((uintptr_t)obj + 52u)) return -1;
    } else {
        obj = N(0x0c347b8du, void *(*)(void *))(image);
        if (!obj) return -1;
        zero(text, sizeof(text));
        if (!context) {
            if (i == 2) N(0x0c2b4b21u, void (*)(int, char *))((d->weekday + 1) % 7, text);
            else rh_calendar_decimal(text, i == 0 ? (unsigned)d->month : (unsigned)d->day);
            context = text;
        }
        N(0x0c34db6du, void (*)(void *, const char *))(obj, context);
        color = p->color_native ? (i == 2 ? 0x3482ffu : 0u) : p->color;
        N(0x0c2bce2fu, void (*)(void *, uint32_t, uint32_t))(obj, color, 0);
        N(0x0c2bce91u, void (*)(void *, int, uint32_t))(obj, 2, 0);
        font = N(0x0c384e6du, void *(*)(uintptr_t))(i == 1 ? 0x200a2c34u : 0x200a25f0u);
        if (!font) return -1;
        if (p->size) {
            uintptr_t record = word((uintptr_t)font + 36u);
            if (!record || !word(record + 4u)) return -1;
            font = N(0x0c355d69u, void *(*)(const char *, int, int))(
                (const char *)(uintptr_t)word(record + 4u), (int)p->size, 0);
            if (!font || (uintptr_t)font == 0x2c69ea20u) return -1;
            owned.fonts[i] = font;
        }
        N(0x0c2bce65u, void (*)(void *, const void *, uint32_t))(obj, font, 0);
    }
    N(0x0c2bcb6du, void (*)(void *, unsigned, int, int))(obj, p->align, p->x, p->y);
    return 0;
}
int rh_calendar_native_render(const struct rh_calendar_config *c,
                              const struct rh_calendar_date *d, const char *output) {
    void *image;
    unsigned i;
    int rc = -1;
    uint32_t header;
    if (!c || !rh_calendar_date_valid(d) || !rh_calendar_bounded(output, RH_PATH) ||
        output[0] != '/' || owned.busy || !rh_o66_guard()) return -1;
    owned.busy = 1;
    if (N(0x0c55ad25u, int (*)(void))()) goto done;
    cleanup();
    owned.root = N(0x0c22d6abu, void *(*)(void *))(0);
    if (!owned.root) goto release;
    N(0x0c2bcc23u, void (*)(void *, int, int))(owned.root, 112, 112);
    N(0x0c2bccddu, void (*)(void *, unsigned, unsigned))(owned.root, 0, 0);
    image = N(0x0c22d4f5u, void *(*)(void *))(owned.root);
    if (!image) goto release;
    N(0x0c34ce11u, void (*)(void *, const void *))(image, RH_CALENDAR_BACKGROUND);
    if (!word((uintptr_t)image + 52u)) goto release;
    N(0x0c2bcc23u, void (*)(void *, int, int))(image, 112, 112);
    N(0x0c2bccddu, void (*)(void *, unsigned, unsigned))(image, 0, 0);
    N(0x0c233b29u, void (*)(void *))(image);
    for (i = 0; i < 3; i++) if (item(image, c, d, i)) goto release;
    /* Custom icons keep alpha. The system calendar uses RGB565. */
    owned.snapshot = N(0x0c46bd6du, void *(*)(void *, int))(image, 16);
    if (N(0x0c55ad25u, int (*)(void))()) goto done;
    if (!owned.snapshot) goto release;
    header = word((uintptr_t)owned.snapshot);
    if ((header&65535u)!=(25u|(16u<<8)) ||
        word((uintptr_t)owned.snapshot+4)!=(112u|(112u<<16)) ||
        !word((uintptr_t)owned.snapshot+12) || !word((uintptr_t)owned.snapshot+16)) goto release;
    rc = N(0x0c3825fdu, int (*)(const void *, const char *))(owned.snapshot, output);
release:
    cleanup();
done:
    owned.busy = 0; return rc;
}
/* Rebuild the launcher calendar from the firmware's own stock generator after
 * the mappings have reverted. The themed base layer (and its alpha) must never
 * survive a disabled pack: the generator samples launcher_icon.bin through the
 * current mappings, so it writes a complete stock RGB565 icon. */
int rh_o66_calendar_restore(void) {
    uint8_t header[12];
    int fd, n;
    if (owned.busy || !rh_o66_guard()) return -1;
    if (N(0x0c55ad25u, int (*)(void))()) return -1;
    cleanup();
    N(0x0c29d11du, void (*)(void))();
    if (N(0x0c55ad25u, int (*)(void))()) return -1;
    fd = rh_platform_open(RH_CALENDAR_OUTPUT_PATH, RH_FILE_READ);
    if (fd < 0) return -1;
    unsigned used = 0;
    while (used < sizeof(header)) {
        n = rh_platform_read(fd, header + used, sizeof(header) - used);
        if (n <= 0 || (unsigned)n > sizeof(header) - used) break;
        used += (unsigned)n;
    }
    rh_platform_close(fd);
    if (used != sizeof(header)) return -1;
    /* v9 header12: magic 25, colour format 18 (RGB565), flags, 112x112. */
    if (header[0] != 25u || header[1] != 18u ||
        (uint32_t)(header[4] | ((uint32_t)header[5] << 8)) != 112u ||
        (uint32_t)(header[6] | ((uint32_t)header[7] << 8)) != 112u) return -1;
    return 0;
}
