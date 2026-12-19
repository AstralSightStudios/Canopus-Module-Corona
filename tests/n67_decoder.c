/* File-backed decoder for the ARM harness only. Both the header read and
 * the full image read go through the 3.1.190 LVGL filesystem. Replace only
 * the final GPU surface with a token for the captured encoded bytes. */
#include <stdint.h>

struct driver {
    uint32_t header, ready, open;
    int (*close)(void *, uintptr_t);
    int (*read)(void *, uintptr_t, void *, uint32_t, uint32_t *);
    uint32_t write, seek;
    int (*tell)(void *, uintptr_t, uint32_t *);
};
struct file {
    uintptr_t handle;
    struct driver *driver;
    uint32_t reserved[6];
};
typedef int (*lv_open_fn)(struct file *, const char *, int);
uint8_t fixture_encoded[16384];
uint32_t fixture_length, fixture_surface;

static int read_image(const char *src, void *out, uint32_t length) {
    struct file f;
    uint32_t n = 0;
    if (((lv_open_fn)0x0c2598adu)(&f, src, 2)) return 0;
    struct driver *d = f.driver;
    int ok = length || !d->tell(d, f.handle, &length);
    if (!length || length > sizeof(fixture_encoded)) ok = 0;
    if (ok) ok = !d->read(d, f.handle, out, length, &n) && n == length;
    if (d->close(d, f.handle)) ok = 0;
    return ok ? (int)n : 0;
}

int fixture_decoder_info(void *decoder, const char *src, void *header) {
    (void)decoder;
    return read_image(src, header, 4) == 4;
}
int fixture_decoder_open(void *decoder, uintptr_t *descriptor) {
    (void)decoder;
    fixture_length = read_image((const char *)descriptor[1], fixture_encoded, 0);
    if (!fixture_length) return 0;
    descriptor[6] = ++fixture_surface;
    return 1;
}

/* The stock calendar generator supplies the file key and its labels. Model
 * the GPU surface by looking up that key with the real AP cache dispatcher.
 * A new snapshot can reference a file entry produced on an earlier date. */
typedef uintptr_t *(*cache_open_fn)(const void *, uint32_t, int32_t);
const char *fixture_calendar_src;
unsigned fixture_calendar_token, fixture_calendar_count, fixture_calendar_fail;
/* Stock and theme snapshots can coexist. Give each test render its own
 * descriptor to expose stale pointers, accidental reuse and double releases. */
static uint32_t snapshots[128][3];
void *fixture_snapshot(void *image, unsigned format) {
    (void)image;
    if (format != 5 || !fixture_calendar_src || fixture_calendar_fail) return 0;
    cache_open_fn open = *(cache_open_fn const *)0x200bf37cu;
    uintptr_t *entry = open(fixture_calendar_src, 0, 0);
    if (!entry) return 0;
    fixture_calendar_token = entry[6];
    if (fixture_calendar_count >= 128u) return 0;
    uint32_t *snapshot = snapshots[fixture_calendar_count++];
    snapshot[0] = 5u | (96u << 10) | (96u << 21);
    snapshot[1] = 0x90c0u;
    snapshot[2] = (uintptr_t)fixture_encoded;
    return snapshot;
}
