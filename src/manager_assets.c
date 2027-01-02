#include "manager_assets.h"
#include "canopus_services.h"

#include <stdint.h>

struct asset_record {
    const char *name;
    uint32_t size;
};
#if defined(RH_TARGET_N67) && RH_TARGET_N67
/* Only the launcher icon is needed on the semantic LVGL v8 UI. */
#define ASSET_FIRST RH_MANAGER_ASSET_LOGO
#include "generated/manager_assets_v8.inc"
#else
#define ASSET_FIRST RH_MANAGER_ASSET_STATUS_RUNNING
#ifdef RH_P65_COMPACT
#include "manager_assets_compact.inc"
#else
#include "generated/manager_assets.inc"
#endif
#endif
#define ASSET_COUNT (sizeof(asset_records) / sizeof(asset_records[0]))

#if defined(RH_TARGET_P65) && RH_TARGET_P65
static const struct asset_record rw6_logo = {"logo-rw6.bin", 12u + 117u * 117u * 4u};
static int use_rw6_logo;
#endif
static const struct asset_record *asset_for(unsigned id) {
#if defined(RH_TARGET_P65) && RH_TARGET_P65
    if (use_rw6_logo && id == RH_MANAGER_ASSET_LOGO - ASSET_FIRST) return &rw6_logo;
#endif
    return &asset_records[id];
}
static const struct canopus_context_v1 *asset_context;
static char asset_root[CANOPUS_FS_PATH_MAX];
static char asset_cache_dir[CANOPUS_FS_PATH_MAX];
static char asset_cache_tmp[CANOPUS_FS_PATH_MAX];
static char asset_source_paths[ASSET_COUNT][CANOPUS_FS_PATH_MAX];
static char asset_cache_paths[ASSET_COUNT][CANOPUS_FS_PATH_MAX];
static const char *asset_resolved_paths[ASSET_COUNT];
static uint32_t verified_assets;
static uint32_t synced_assets;
static uint8_t asset_copy_buf[2][512];

static uint32_t text_length(const char *text, uint32_t capacity) {
    uint32_t length = 0;
    while (length < capacity && text[length]) length++;
    return length;
}

static int text_equal(const char *a, const char *b) {
    uint32_t i = 0;
    while (a[i] && a[i] == b[i]) i++;
    return a[i] == b[i];
}

static int join_path(char *out, const char *directory, const char *name) {
    uint32_t i, root = text_length(directory, CANOPUS_FS_PATH_MAX);
    uint32_t length = text_length(name, CANOPUS_FS_PATH_MAX);
    if (root + length + 2u > CANOPUS_FS_PATH_MAX)
        return CANOPUS_SVC_ERR_ARGUMENT;
    for (i = 0; i < root; i++) out[i] = directory[i];
    out[root++] = '/';
    for (i = 0; i < length; i++) out[root + i] = name[i];
    out[root + length] = 0;
    return 0;
}

static int ensure_dir(const struct canopus_context_v1 *ctx, const char *path) {
    struct canopus_fs_stat st;
    int rc = ctx->fs->stat(ctx, path, &st);
    if (rc == 0) return st.is_dir ? 0 : CANOPUS_SVC_ERR_NOTDIR;
    if (rc != CANOPUS_SVC_ERR_NOTFOUND) return rc;
    rc = ctx->fs->mkdir(ctx, path);
    if (rc == 0) return 0;
    if (rc != CANOPUS_SVC_ERR_EXIST) return rc;
    rc = ctx->fs->stat(ctx, path, &st);
    if (rc < 0) return rc;
    return st.is_dir ? 0 : CANOPUS_SVC_ERR_NOTDIR;
}

static int read_exact(const struct canopus_context_v1 *ctx, int fd,
                      uint8_t *buf, uint32_t want) {
    uint32_t done = 0;
    while (done < want) {
        int32_t got = ctx->fs->read(ctx, fd, buf + done, want - done);
        if (got < 0) return got;
        if (got == 0 || (uint32_t)got > want - done) return CANOPUS_SVC_ERR_IO;
        done += (uint32_t)got;
    }
    return 0;
}

static int files_equal(const struct canopus_context_v1 *ctx, const char *a,
                       const char *b, uint32_t size) {
    int fa, fb, rc = 0, same = 1;
    uint32_t left = size;
    fa = ctx->fs->open(ctx, a, CANOPUS_FS_READ);
    if (fa < 0) return fa;
    fb = ctx->fs->open(ctx, b, CANOPUS_FS_READ);
    if (fb < 0) {
        (void)ctx->fs->close(ctx, fa);
        return fb;
    }
    while (left > 0u) {
        uint32_t chunk = left < sizeof(asset_copy_buf[0]) ? left : (uint32_t)sizeof(asset_copy_buf[0]);
        uint32_t i;
        rc = read_exact(ctx, fa, asset_copy_buf[0], chunk);
        if (rc < 0) break;
        rc = read_exact(ctx, fb, asset_copy_buf[1], chunk);
        if (rc < 0) break;
        for (i = 0; i < chunk; i++) {
            if (asset_copy_buf[0][i] != asset_copy_buf[1][i]) {
                same = 0;
                break;
            }
        }
        if (!same) break;
        left -= chunk;
    }
    (void)ctx->fs->close(ctx, fb);
    (void)ctx->fs->close(ctx, fa);
    return rc < 0 ? rc : same;
}

static int copy_asset(const struct canopus_context_v1 *ctx, const char *src,
                      const char *dst, uint32_t size) {
    int use_tmp = ctx->fs->rename != 0;
    const char *target = use_tmp ? asset_cache_tmp : dst;
    int fs_in, fs_out, rc = 0, close_rc;
    uint32_t left = size;
    fs_in = ctx->fs->open(ctx, src, CANOPUS_FS_READ);
    if (fs_in < 0) return fs_in;
    fs_out = ctx->fs->open(ctx, target, CANOPUS_FS_WRITE);
    if (fs_out < 0) {
        (void)ctx->fs->close(ctx, fs_in);
        return fs_out;
    }
    while (left > 0u) {
        uint32_t chunk = left < sizeof(asset_copy_buf[0]) ? left : (uint32_t)sizeof(asset_copy_buf[0]);
        uint32_t written = 0;
        rc = read_exact(ctx, fs_in, asset_copy_buf[0], chunk);
        if (rc < 0) break;
        while (written < chunk) {
            int32_t put = ctx->fs->write(ctx, fs_out, asset_copy_buf[0] + written, chunk - written);
            if (put < 0) { rc = put; break; }
            if (put == 0 || (uint32_t)put > chunk - written) { rc = CANOPUS_SVC_ERR_IO; break; }
            written += (uint32_t)put;
        }
        if (rc < 0) break;
        left -= chunk;
    }
    if (!rc) {
        int32_t tail = ctx->fs->read(ctx, fs_in, asset_copy_buf[0], 1u);
        if (tail < 0) rc = tail;
        else if (tail != 0) rc = CANOPUS_SVC_ERR_IO;
    }
    close_rc = ctx->fs->close(ctx, fs_out);
    (void)ctx->fs->close(ctx, fs_in);
    if (!rc && close_rc < 0) rc = close_rc;
    if (!rc && use_tmp) rc = ctx->fs->rename(ctx, target, dst);
    if (rc < 0 && use_tmp && ctx->fs->remove) (void)ctx->fs->remove(ctx, target);
    return rc;
}

static int materialize_asset(unsigned id, const struct asset_record *asset) {
    struct canopus_fs_stat st;
    int rc;
    int need_copy = 1;
    rc = asset_context->fs->stat(asset_context, asset_cache_paths[id], &st);
    if (rc == 0) {
        if (st.is_dir) return CANOPUS_SVC_ERR_ISDIR;
        if (st.size == asset->size) {
            if (synced_assets & (1u << id)) {
                need_copy = 0;
            } else {
                rc = files_equal(asset_context, asset_source_paths[id],
                                 asset_cache_paths[id], asset->size);
                if (rc < 0) return rc;
                if (rc > 0) {
                    synced_assets |= 1u << id;
                    need_copy = 0;
                }
            }
        }
    } else if (rc != CANOPUS_SVC_ERR_NOTFOUND) {
        return rc;
    }
    if (!need_copy) return 0;
    rc = ensure_dir(asset_context, asset_root);
    if (rc < 0) return rc;
    rc = ensure_dir(asset_context, asset_cache_dir);
    if (rc < 0) return rc;
    rc = copy_asset(asset_context, asset_source_paths[id],
                    asset_cache_paths[id], asset->size);
    if (rc < 0) return rc;
    synced_assets |= 1u << id;
    return 0;
}

/* Package resources are extracted by the installer into the module resource
 * store (or legacy module data root). Bind the data root and resolve each
 * declared resource by name; when full FS hooks are available, materialize a
 * real file under <data_root>/assets/ so firmware LVGL/launcher consumers that
 * read paths directly without Supervisor FS redirection always find it. */
int rh_manager_assets_install(const struct canopus_context_v1 *ctx) {
    char next_root[CANOPUS_FS_PATH_MAX];
    uint32_t length, i;
    int rc;
    if (!ctx || !ctx->fs ||
        !ctx->fs->get_data_path || !ctx->fs->stat)
        return CANOPUS_SVC_ERR_UNSUPPORTED;
    rc = ctx->fs->get_data_path(ctx, next_root, sizeof(next_root));
    if (rc < 0) return rc;
    length = text_length(next_root, sizeof(next_root));
    if (!length || length == sizeof(next_root) || next_root[0] != '/')
        return CANOPUS_SVC_ERR_ARGUMENT;
    while (length > 1u && next_root[length - 1u] == '/') next_root[--length] = 0;
    if (asset_context != ctx || !text_equal(asset_root, next_root)) {
        synced_assets = 0;
    }
    for (i = 0; i <= length; i++) asset_root[i] = next_root[i];
    rc = join_path(asset_cache_dir, asset_root, "assets");
    if (rc) return rc;
    rc = join_path(asset_cache_tmp, asset_cache_dir, ".asset.tmp");
    if (rc) return rc;
#if defined(RH_TARGET_P65) && RH_TARGET_P65
    /* The dedicated P65 package uses a distinct cache key. Multi-target
     * packages without that asset retain the existing 96px logo. */
    struct canopus_fs_stat st;
    rc = join_path(next_root, asset_root, rw6_logo.name);
    if (rc) return rc;
    rc = ctx->fs->stat(ctx, next_root, &st);
    if (rc < 0 && rc != CANOPUS_SVC_ERR_NOTFOUND) return rc;
    use_rw6_logo = (rc == 0);
#endif
    for (i = 0; i < ASSET_COUNT; i++) {
        rc = join_path(asset_source_paths[i], asset_root, asset_for(i)->name);
        if (rc) return rc;
        rc = join_path(asset_cache_paths[i], asset_cache_dir, asset_for(i)->name);
        if (rc) return rc;
        asset_resolved_paths[i] = 0;
    }
    verified_assets = 0;
    asset_context = ctx;
    return 0;
}

/* Verify an installed package resource by exact byte length and hand back a
 * real absolute path usable by LVGL and the launcher. */
int rh_manager_asset_ensure(enum rh_manager_asset requested, const char **out_path) {
    unsigned id = (unsigned)requested - ASSET_FIRST;
    const struct asset_record *asset;
    struct canopus_fs_stat stat;
    int rc;
    if (out_path) *out_path = 0;
    if (id >= ASSET_COUNT || !out_path)
        return CANOPUS_SVC_ERR_ARGUMENT;
    if (!asset_context) return CANOPUS_SVC_ERR_STATE;
    asset = asset_for(id);
    if (verified_assets & (1u << id)) {
        *out_path = asset_resolved_paths[id];
        return 0;
    }
    rc = asset_context->fs->stat(asset_context, asset_source_paths[id], &stat);
    if (rc < 0) return rc;
    if (stat.is_dir) return CANOPUS_SVC_ERR_ISDIR;
    if (stat.size != asset->size) return CANOPUS_SVC_ERR_IO;
    if (asset_context->fs->open && asset_context->fs->read &&
        asset_context->fs->write && asset_context->fs->close &&
        asset_context->fs->mkdir) {
        rc = materialize_asset(id, asset);
        if (rc < 0) return rc;
        asset_resolved_paths[id] = asset_cache_paths[id];
    } else {
        asset_resolved_paths[id] = asset_source_paths[id];
    }
    verified_assets |= 1u << id;
    *out_path = asset_resolved_paths[id];
    return 0;
}

const char *rh_manager_asset_path(enum rh_manager_asset requested) {
    unsigned id = (unsigned)requested - ASSET_FIRST;
    return id < ASSET_COUNT && (verified_assets & (1u << id))
        ? asset_resolved_paths[id] : 0;
}
