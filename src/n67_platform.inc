/* LVGL v8, Xiaomi Smart Band 9 Pro 3.1.190. Ordinary files use the '/'
 * driver. S:/system/image/... members are slices of shared .res streams.
 * A mapped S: file must use POSIX callbacks for its entire lifetime, even
 * if a new theme is published between opening it and the last read. */
#include "canopus_services.h"

enum { N_OPEN, N_CLOSE, N_READ, N_WRITE, N_SEEK, N_TELL, N_METHODS };
typedef int (*n_close_fn)(void *, uintptr_t);
typedef int (*n_read_fn)(void *, uintptr_t, void *, uint32_t, uint32_t *);
typedef int (*n_seek_fn)(void *, uintptr_t, uint32_t, int);
typedef int (*n_tell_fn)(void *, uintptr_t, uint32_t *);
typedef uintptr_t (*n_open_fn)(void *, const char *, int);

struct n_driver {
    uint32_t header;
    uintptr_t ready;
    uintptr_t method[N_METHODS];
};
#ifndef RH_N67_PLATFORM_TEST
_Static_assert(sizeof(uintptr_t) == 4 && __builtin_offsetof(struct n_driver, method) == 8,
               "N67 requires the 32-bit LVGL v8 callback table");
#define N_POSIX ((volatile struct n_driver *)(uintptr_t)RH_FW_POSIX_DRIVER)
#define N_ARCHIVE ((volatile struct n_driver *)(uintptr_t)RH_N67_ARCHIVE_DRIVER)
#define N_VERSION ((const volatile char *)(uintptr_t)RH_N67_VERSION)
#define N_BUILD ((const volatile char *)(uintptr_t)RH_N67_BUILD)
static const uintptr_t native_posix[N_METHODS] = {
    RH_FW_POSIX_OPEN, 0x0c24b329u, 0x0c24b36du, 0x0c24b3bdu, 0x0c24b4a9u, 0x0c24b4f9u
};
static const uintptr_t native_archive[N_METHODS] = {
    0x0c36ac51u, 0x0c36668du, 0x0c3693f5u, 0x0c3688c9u, 0x0c36943du, 0x0c3688e5u
};
#else
extern struct n_driver test_posix, test_archive;
extern char test_version[], test_build[];
extern uintptr_t native_posix[N_METHODS], native_archive[N_METHODS];
#define N_POSIX (&test_posix)
#define N_ARCHIVE (&test_archive)
#define N_VERSION test_version
#define N_BUILD test_build
#endif

static struct rh_state *archive_state;
static int (*archive_map)(const char *, char *);
/* LVGL owns each returned handle until close. No allocator or firmware file
 * state is shared with the Supervisor. Exhaustion falls back to the original. */
struct n_file { uintptr_t fd; uint32_t size; };
static struct n_file files[16];
static int exact_string(const volatile char *ap, const char *expected) {
    do {
        if (*ap++ != *expected) return 0;
    } while (*expected++);
    return 1;
}
static struct n_file *owned(uintptr_t handle) {
    uintptr_t offset = handle - (uintptr_t)files;
    if (offset >= sizeof(files) || offset % sizeof(files[0])) return 0;
    return &files[offset / sizeof(files[0])];
}
/* Reject LVGL 9 headers, mismatched container types and impossible sizes
 * before exposing a replacement. No allocation or call back into lv_fs_open.
 * N67 uses a 32-bit colour buffer and a four-byte v8 image header. */
int rh_n67_check_image(int handle, const char *key, uint32_t *length) {
    const uintptr_t fd = (uintptr_t)handle;
    void *driver = (void *)N_POSIX;
    n_seek_fn seek = (n_seek_fn)native_posix[N_SEEK];
    uint32_t h[3] = {0}, got = 0, n = 0;
    while (key[n]) n++;
    int rle = n >= 4u && key[n-3u] == 'r';
    uint32_t need = rle ? 12u : 4u;
    if (((n_read_fn)native_posix[N_READ])(driver, fd, h, need, &got) || got != need ||
        seek(driver, fd, 0, 2) || ((n_tell_fn)native_posix[N_TELL])(driver, fd, length) ||
        seek(driver, fd, 0, 0)) goto invalid;
    uint32_t w = (h[0] >> 10) & 2047u, height = h[0] >> 21, bytes;
    if (!w || !height) goto invalid;
    if (exact_string(key, RH_N67_CALENDAR_PATH) && (w != 96u || height != 96u)) goto invalid;
    switch (h[0] & 1023u) {
        case 5: bytes = w * height * 4u; break;                /* BGRA */
        case 9: bytes = 64u + (w + 1u) / 2u * height; break; /* indexed 4 */
        case 10: bytes = 1024u + w * height; break;           /* indexed 8 */
        case 14: bytes = w * height; break;                   /* alpha 8 */
        default: goto invalid;
    }
    if (!rle && *length == 4u + bytes) return 1;
    if (rle && h[1] == 0x5aa521e0u && h[2] == ((bytes << 4) | 1u) &&
        *length >= 12u + 2u * ((bytes + 126u) / 127u) && *length <= 12u + 2u * bytes)
        return 1;
invalid:
    (void)((n_close_fn)native_posix[N_CLOSE])(driver, fd);
    return 0;
}
static uintptr_t archive_open(void *driver, const char *member, int mode) {
    char mapped[RH_PATH];
    if (driver == (void *)N_ARCHIVE && mode == 2 && member && member[0] == '/' &&
        archive_map(member, mapped) == 1) {
        /* The '/' callback adds the leading slash and returns fd + 1. */
        int fd = ((rh_open_fn)native_posix[N_OPEN])((void *)N_POSIX, mapped + 1, mode);
        uint32_t size;
        if (fd > 0 && rh_n67_check_image(fd, member, &size)) {
            uint32_t irq = rh_platform_lock();
            for (unsigned i = 0; i < sizeof(files)/sizeof(files[0]); ++i) {
                if (files[i].fd) continue;
                files[i].size = size;
                files[i].fd = (uintptr_t)fd;
                if (archive_state->redirected != UINT32_MAX) archive_state->redirected++;
                rh_platform_unlock(irq);
                return (uintptr_t)&files[i];
            }
            rh_platform_unlock(irq);
            (void)((n_close_fn)native_posix[N_CLOSE])((void *)N_POSIX, (uintptr_t)fd);
        }
        if (archive_state->fallback != UINT32_MAX) archive_state->fallback++;
    }
    return ((n_open_fn)native_archive[N_OPEN])(driver, member, mode);
}
static int archive_close(void *driver, uintptr_t handle) {
    struct n_file *file = owned(handle);
    if (!file) return ((n_close_fn)native_archive[N_CLOSE])(driver, handle);
    uint32_t irq = rh_platform_lock();
    uintptr_t fd = file->fd;
    file->fd = 0;
    rh_platform_unlock(irq);
    return fd ? ((n_close_fn)native_posix[N_CLOSE])((void *)N_POSIX, fd) : 11;
}
static int archive_read(void *driver, uintptr_t handle, void *out, uint32_t len, uint32_t *got) {
    struct n_file *file = owned(handle);
    if (!file) return ((n_read_fn)native_archive[N_READ])(driver, handle, out, len, got);
    if (!file->fd || !got) return 11;
    /* S: publishes the count only on an exact read. */
    uint32_t count = 0;
    int rc = ((n_read_fn)native_posix[N_READ])((void *)N_POSIX, file->fd, out, len, &count);
    if (rc || count != len) return 12;
    *got = count;
    return 0;
}
static int archive_seek(void *driver, uintptr_t handle, uint32_t offset, int origin) {
    struct n_file *file = owned(handle);
    if (!file) return ((n_seek_fn)native_archive[N_SEEK])(driver, handle, offset, origin);
    return file->fd ? ((n_seek_fn)native_posix[N_SEEK])((void *)N_POSIX, file->fd, offset, origin) : 11;
}
static int archive_tell(void *driver, uintptr_t handle, uint32_t *position) {
    struct n_file *file = owned(handle);
    if (!file) return ((n_tell_fn)native_archive[N_TELL])(driver, handle, position);
    /* S: returns the indexed member size, even immediately after open. */
    if (!file->fd || !position) return 11;
    *position = file->size;
    return 0;
}

/* S: rejects writes natively. Publish open last and remove it first. */
static const unsigned methods[] = {N_CLOSE, N_READ, N_SEEK, N_TELL, N_OPEN};
static const uintptr_t redirects[N_METHODS] = {
    (uintptr_t)archive_open, (uintptr_t)archive_close, (uintptr_t)archive_read,
    0, (uintptr_t)archive_seek, (uintptr_t)archive_tell
};
static int32_t ids[N_METHODS];
static unsigned installed;

/* 3.1.190 LVGL 8 stores file keys in the decoded-image LRU, including the
 * S: drive. Only the serialized UI owner reads this list. The firmware owns
 * all links, decoder descriptors, file names and pixel buffers. */
enum { N_CACHE_BODY = 44, N_CACHE_LIMIT = 128, N_SRC_FILE = 1 };
struct n_cache_entry {
    uintptr_t decoder;
    const char *src;
    uint32_t params[2];
    uint8_t src_type, rest[27];
    const struct n_cache_entry *prev, *next;
};
struct n_cache_list {
    uint32_t size;
    const struct n_cache_entry *head, *tail;
    uint16_t count, capacity;
};
#ifndef RH_N67_PLATFORM_TEST
_Static_assert(__builtin_offsetof(struct n_cache_entry, src) == 4 &&
               __builtin_offsetof(struct n_cache_entry, src_type) == 16 &&
               __builtin_offsetof(struct n_cache_entry, prev) == N_CACHE_BODY &&
               __builtin_offsetof(struct n_cache_entry, next) == N_CACHE_BODY + 4 &&
               __builtin_offsetof(struct n_cache_list, count) == 12, "N67 image LRU ABI");
#define N_CACHE ((const volatile struct n_cache_list *)(uintptr_t)RH_N67_CACHE_LRU)
#define N_CACHE_API ((const volatile uintptr_t *)(uintptr_t)RH_N67_CACHE_API)
#define N_INVALIDATE ((void (*)(const char *))(uintptr_t)RH_N67_CACHE_INVALIDATE)
#else
extern struct n_cache_list test_cache;
extern uintptr_t test_cache_api[3];
extern void test_invalidate(const char *);
#define N_CACHE (&test_cache)
#define N_CACHE_API test_cache_api
#define N_INVALIDATE test_invalidate
#endif

int rh_n67_cache_ready(void) {
    if (N_CACHE_API[0] != RH_N67_CACHE_OPEN || N_CACHE_API[1] != RH_N67_CACHE_RESIZE ||
        N_CACHE_API[2] != RH_N67_CACHE_INVALIDATE || N_CACHE->size != N_CACHE_BODY ||
        !N_CACHE->capacity || N_CACHE->capacity > N_CACHE_LIMIT ||
        N_CACHE->count > N_CACHE->capacity) return 0;
    const struct n_cache_entry *prev = 0;
    unsigned left = N_CACHE->count;
    for (const struct n_cache_entry *p = N_CACHE->head; p; p = p->next) {
        if (!left || (uintptr_t)p % sizeof(uintptr_t) || p->prev != prev) return 0;
        prev = p;
        left--;
    }
    return !left && prev == N_CACHE->tail;
}

/* Resolve the actual cached spelling against both snapshots. This also covers
 * directory mappings and exact @system exceptions without expanding a pack.
 * A successful resolver guarantees the absolute path fits in RH_PATH. */
static int cache_key(const struct n_cache_entry *entry, const struct rh_mapping_view *old,
                     const struct rh_mapping_view *current, char key[RH_PATH+2]) {
    if (entry->src_type != N_SRC_FILE || !entry->src) return 0;
    const char *src = entry->src, *path = src;
    if (src[0] == 'S' && src[1] == ':') path += 2;
    if (*path != '/' || !((old && old->count && rh_resolve_view(old, path, key) == 1) ||
                          (current->count && rh_resolve_view(current, path, key) == 1))) return 0;
    do { *key++ = *src; } while (*src++);
    return 1;
}

int rh_n67_retire_images(const struct rh_mapping_view *old,
                         const struct rh_mapping_view *current) {
    char key[RH_PATH+2];
    int dropped = 0;
    unsigned checked = 0;
    for (;;) {
        if (!rh_n67_cache_ready()) return -1;
        const struct n_cache_entry *p = N_CACHE->head;
        /* Native unlink preserves relative order. The prefix rejected by
         * both maps cannot contain this key. Skip it by count only so that
         * unrelated files are resolved just once, even with a full LRU. */
        for (unsigned i = 0; i < checked; i++) p = p->next;
        while (p && !cache_key(p, old, current, key)) {
            checked++;
            p = p->next;
        }
        if (!p) return dropped;
        /* invalidate(src) can free all equal keys in one call. Pass our copy,
         * never NULL, and start again without retaining any node or src. */
        unsigned before = N_CACHE->count;
        N_INVALIDATE(key);
        if (N_CACHE->count >= before || N_CACHE->count < checked) return -1;
        dropped = 1;
    }
}

void *rh_platform_driver(void) { return (void *)N_POSIX; }
rh_open_fn *rh_platform_slot(void) { return (rh_open_fn *)&N_POSIX->method[N_OPEN]; }
rh_open_fn rh_platform_original(void) { return (rh_open_fn)native_posix[N_OPEN]; }
int rh_platform_driver_valid(void) {
    /* module.c verifies '/' open separately, including our own reactivation. */
    if (!exact_string(N_VERSION, "3.1.190") || !exact_string(N_BUILD, RH_N67_BUILD_ID) ||
        N_POSIX->header != 0x1000002fu || N_POSIX->ready ||
        N_ARCHIVE->header != 'S' || N_ARCHIVE->ready) return 0;
    for (unsigned i = 0; i < N_METHODS; ++i) {
        if (i != N_OPEN && N_POSIX->method[i] != native_posix[i]) return 0;
        if (N_ARCHIVE->method[i] != (installed && redirects[i] ? redirects[i] : native_archive[i]))
            return 0;
    }
    return 1;
}
void rh_n67_remove_archive(const struct canopus_context_v1 *ctx) {
    while (installed) {
        unsigned i = methods[--installed];
        (void)ctx->hook->uninstall(ctx, ids[i]);
    }
    archive_map = 0;
    archive_state = 0;
}
int rh_n67_install_archive(const struct canopus_context_v1 *ctx, struct rh_state *state,
                           int (*resolve)(const char *, char *)) {
    if (installed) {
        if (archive_state != state || archive_map != resolve) return -1;
        for (unsigned j = 0; j < installed; ++j)
            if (!ctx->hook->is_hooked(ctx, (uintptr_t)&N_ARCHIVE->method[methods[j]])) return -1;
        return 0;
    }
    archive_state = state;
    archive_map = resolve;
    for (unsigned j = 0; j < sizeof(methods)/sizeof(methods[0]); ++j) {
        unsigned i = methods[j];
        uintptr_t previous = 0;
        ids[i] = ctx->hook->install(ctx, (uintptr_t)&N_ARCHIVE->method[i], redirects[i],
                                    &previous, CANOPUS_HOOK_POINTER);
        if (ids[i] >= 0) installed++;
        if (ids[i] < 0 || previous != native_archive[i]) {
            rh_n67_remove_archive(ctx);
            return -1;
        }
    }
    return 0;
}

int rh_platform_calendar_affected(const struct rh_mapping_view *before,
                                  const struct rh_mapping_view *after) {
    char path[RH_PATH];
    return (before && rh_resolve_view(before, RH_N67_CALENDAR_PATH, path) == 1) ||
           (after && rh_resolve_view(after, RH_N67_CALENDAR_PATH, path) == 1);
}

/* N67 keeps a generated RAM icon for app 69. The stock new-day handler uses
 * this same no-argument routine to read the local date, compose the S: image
 * and localized labels, replace its snapshot and invalidate its own widget.
 * Run only on the UI owner after file cache retirement. Only firmware writes
 * this slot and releases its stock snapshots, even with a theme selected. */
#ifndef RH_N67_PLATFORM_TEST
#define N_CALENDAR_SLOT (*(const uint32_t *const volatile *)(uintptr_t)RH_N67_CALENDAR_SLOT)
#define N_CALENDAR_UPDATE ((void (*)(void))(uintptr_t)RH_N67_CALENDAR_UPDATE)
#define N_CALENDAR_MATCHES() \
    (*(const volatile uint32_t *)(uintptr_t)(RH_N67_CALENDAR_UPDATE - 1u) == 0x47f0e92du && \
     *(const volatile uint32_t *)(uintptr_t)0x0c2a45f4u == RH_N67_CALENDAR_SLOT)
#else
extern const uint32_t *test_calendar_slot;
extern int test_calendar_signature;
extern void test_calendar_update(void);
#define N_CALENDAR_SLOT test_calendar_slot
#define N_CALENDAR_UPDATE test_calendar_update
#define N_CALENDAR_MATCHES() test_calendar_signature
#endif
static int calendar_valid(const uint32_t *descriptor) {
    /* LVGL v8 true-colour alpha, 96x96, with the native surface header.
     * A descriptor pointer is valid only until update_icon runs. */
    if (!descriptor || (uintptr_t)descriptor % sizeof(uint32_t)) return 0;
    uint32_t h = descriptor[0];
    return (h & 1023u) == 5u && ((h >> 10) & 2047u) == 96u && (h >> 21) == 96u &&
           descriptor[1] >= 96u * 96u * 4u && descriptor[2] != 0;
}
static int stock_calendar_refresh(void) {
    static unsigned failed_generation;
    /* The first launcher initialization will use the already published map. */
    const uint32_t *descriptor = N_CALENDAR_SLOT;
    if (!descriptor && !failed_generation) return 0;
    if (descriptor && !calendar_valid(descriptor)) return -2154;
    N_CALENDAR_UPDATE();
    descriptor = N_CALENDAR_SLOT;
    failed_generation = !descriptor;
    return descriptor && calendar_valid(descriptor) ? 0 : -2156;
}
#ifndef RH_N67_PLATFORM_TEST
#include "n67_calendar.inc"
#else
int rh_n67_calendar_owned(void) { return 0; }
int rh_n67_render_calendar(const struct rh_calendar_config *c, unsigned force) {
    if (!N_CALENDAR_MATCHES() || !rh_platform_driver_valid() || !rh_n67_cache_ready()) return -2154;
    if (c) return -2157; /* The native text path is tested by the ARM runner. */
    return force ? stock_calendar_refresh() : 0;
}
#endif
int rh_platform_refresh_calendar(void) { return rh_calendar_refresh(); }
int rh_platform_backgrounds_stage(const struct rh_backgrounds *bg) {
    if (!bg || bg->launcher[0] || bg->control_center[0] || bg->notifications[0] ||
        bg->widgets[0]) return -2142;
    return 0;
}
int rh_platform_backgrounds_commit(const struct rh_backgrounds *bg) {
    return rh_platform_backgrounds_stage(bg);
}
void rh_platform_backgrounds_poll(void) {}
