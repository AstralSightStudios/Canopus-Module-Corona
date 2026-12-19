/* Host-only service adapter: exercise the production asset resolver against
 * installer-extracted package resources, with size/missing/directory faults,
 * without a firmware image. The generator's real .bin files are the fixtures,
 * so a passing run also proves the .inc byte lengths match the shipped images.
 */
#include "manager_assets.h"
#include "canopus_services.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum fault_kind { NO_FAULT, MISSING, SHORT, ISDIR, CACHED, INVALID };
#if defined(RH_TARGET_N67) && RH_TARGET_N67
#define FIRST_ASSET RH_MANAGER_ASSET_LOGO
#define FIRST_NAME "logo.bin"
#else
#define FIRST_ASSET RH_MANAGER_ASSET_STATUS_RUNNING
#define FIRST_NAME "status-running.bin"
#endif
static const char *data_root;
static const char *bundled_root;
static int materialize_write_opens;

static int map_bundled(const char *path, char *out, size_t cap) {
    size_t root_len;
    const char *rest;
    if (!bundled_root || !data_root) return 0;
    root_len = strlen(data_root);
    if (strncmp(path, data_root, root_len) != 0 || path[root_len] != '/') return 0;
    rest = path + root_len + 1u;
    if (!*rest || strchr(rest, '/') != NULL || rest[0] == '.') return 0;
    snprintf(out, cap, "%s/%s", bundled_root, rest);
    return 1;
}

static int data_path(const struct canopus_context_v1 *ctx, char *out, uint32_t size) {
    (void)ctx;
    return snprintf(out, size, "%s", data_root);
}
static int file_stat(const struct canopus_context_v1 *ctx, const char *path,
                      struct canopus_fs_stat *out) {
    struct stat st;
    char alt[512];
    (void)ctx;
    if (map_bundled(path, alt, sizeof(alt)) && stat(alt, &st) == 0) {
        out->size = (uint32_t)st.st_size;
        out->is_dir = S_ISDIR(st.st_mode);
        return 0;
    }
    if (stat(path, &st)) return errno == ENOENT ? CANOPUS_SVC_ERR_NOTFOUND : -errno;
    out->size = (uint32_t)st.st_size;
    out->is_dir = S_ISDIR(st.st_mode);
    return 0;
}
static int file_open(const struct canopus_context_v1 *ctx, const char *path, uint32_t flags) {
    char alt[512];
    int fd;
    (void)ctx;
    if ((flags & CANOPUS_FS_WRITE) == 0u) {
        if (map_bundled(path, alt, sizeof(alt))) {
            fd = open(alt, O_RDONLY);
            if (fd >= 0) return fd;
        }
        fd = open(path, O_RDONLY);
        return fd < 0 ? (errno == ENOENT ? CANOPUS_SVC_ERR_NOTFOUND : -errno) : fd;
    }
    materialize_write_opens++;
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    return fd < 0 ? (errno == ENOENT ? CANOPUS_SVC_ERR_NOTFOUND : -errno) : fd;
}
static int32_t file_read(const struct canopus_context_v1 *ctx, int32_t fd, void *buf, uint32_t len) {
    ssize_t n;
    (void)ctx;
    n = read(fd, buf, len);
    return n < 0 ? -errno : (int32_t)n;
}
static int32_t file_write(const struct canopus_context_v1 *ctx, int32_t fd, const void *buf, uint32_t len) {
    ssize_t n;
    (void)ctx;
    n = write(fd, buf, len);
    return n < 0 ? -errno : (int32_t)n;
}
static int file_close(const struct canopus_context_v1 *ctx, int32_t fd) {
    (void)ctx;
    return close(fd) < 0 ? -errno : 0;
}
static int file_mkdir(const struct canopus_context_v1 *ctx, const char *path) {
    (void)ctx;
    if (mkdir(path, 0700) < 0) {
        if (errno == EEXIST) return CANOPUS_SVC_ERR_EXIST;
        if (errno == ENOENT) return CANOPUS_SVC_ERR_NOTFOUND;
        return -errno;
    }
    return 0;
}
static int file_rename(const struct canopus_context_v1 *ctx, const char *from, const char *to) {
    (void)ctx;
    return rename(from, to) < 0 ? -errno : 0;
}
static int file_remove(const struct canopus_context_v1 *ctx, const char *path) {
    (void)ctx;
    return unlink(path) < 0 ? -errno : 0;
}

static void assert_same_bytes(const char *a, const char *b) {
    FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
    int ca, cb;
    assert(fa && fb);
    do {
        ca = fgetc(fa);
        cb = fgetc(fb);
        assert(ca == cb);
    } while (ca != EOF);
    fclose(fa);
    fclose(fb);
}

static void test_bundled_redirect_materialization(const char *src_dir) {
    char missing_data_root[512], src_logo[512], expected_cached[512];
    const char *resolved;
    const int writes = FIRST_ASSET == RH_MANAGER_ASSET_LOGO ? 1 : 2;
    struct stat st;
    const struct canopus_fs_obj full_fs = {
        .open = file_open, .read = file_read, .write = file_write, .close = file_close,
        .remove = file_remove, .rename = file_rename, .stat = file_stat,
        .mkdir = file_mkdir, .get_data_path = data_path,
    };
    const struct canopus_context_v1 ctx1 = { .struct_size = sizeof(ctx1), .fs = &full_fs };
    const struct canopus_context_v1 ctx2 = { .struct_size = sizeof(ctx2), .fs = &full_fs };

    snprintf(missing_data_root, sizeof(missing_data_root), "%s/m.corona", src_dir);
    data_root = missing_data_root;
    bundled_root = src_dir;
    materialize_write_opens = 0;

    /* m.corona does not exist yet; bundled resources live only in src_dir. */
    assert(stat(missing_data_root, &st) != 0);
    assert(rh_manager_assets_install(&ctx1) == 0);
    assert(rh_manager_asset_ensure(FIRST_ASSET, &resolved) == 0);
    snprintf(expected_cached, sizeof(expected_cached), "%s/assets/" FIRST_NAME, missing_data_root);
    assert(strcmp(resolved, expected_cached) == 0);
    assert(stat(resolved, &st) == 0 && S_ISREG(st.st_mode));
    snprintf(src_logo, sizeof(src_logo), "%s/" FIRST_NAME, src_dir);
    assert_same_bytes(src_logo, resolved);
    assert(materialize_write_opens == 1);

    /* Re-installing for the same context reuses the materialized file without rewriting. */
    assert(rh_manager_assets_install(&ctx1) == 0);
    assert(rh_manager_asset_ensure(FIRST_ASSET, &resolved) == 0);
    assert(materialize_write_opens == 1);

    /* Materialize logo, then flip one byte in bundled logo (same size) and reload. */
    assert(rh_manager_asset_ensure(RH_MANAGER_ASSET_LOGO, &resolved) == 0);
    assert(materialize_write_opens == writes);
    snprintf(src_logo, sizeof(src_logo), "%s/logo.bin", src_dir);
    assert_same_bytes(src_logo, resolved);

    /* Reload with unchanged bytes does not rewrite. */
    assert(rh_manager_assets_install(&ctx2) == 0);
    assert(rh_manager_asset_ensure(RH_MANAGER_ASSET_LOGO, &resolved) == 0);
    assert(materialize_write_opens == writes);

    /* Flip one byte in the bundled resource without changing file size. */
    {
        FILE *f = fopen(src_logo, "r+b");
        int b;
        assert(f);
        b = fgetc(f);
        assert(b != EOF);
        assert(fseek(f, 0, SEEK_SET) == 0);
        assert(fputc(b ^ 0x5a, f) != EOF);
        fclose(f);
    }
    assert(rh_manager_assets_install(&ctx1) == 0);
    assert(rh_manager_asset_ensure(RH_MANAGER_ASSET_LOGO, &resolved) == 0);
    assert(materialize_write_opens == writes + 1);
    assert_same_bytes(src_logo, resolved);

    bundled_root = NULL;
    data_root = src_dir;
}

/* Apply a fault to one resource by locating the path the resolver will use. */
static void fault_path(char *out, const char *name) {
    snprintf(out, 512, "%s/%s", data_root, name);
}

int main(int argc, char **argv) {
    char path[512];
    int i, rc, target = 0;
    const char *resolved;
    struct stat st;
    const struct canopus_fs_obj fs = {
        .get_data_path = data_path, .stat = file_stat
    };
    const struct canopus_context_v1 ctx = {
        .struct_size = sizeof(ctx), .fs = &fs
    };
    assert(argc == 3);
    data_root = argv[1];
    unsigned fault = (unsigned)atoi(argv[2]);
    assert(fault <= INVALID);

    /* ensure() before install() must report state, not resolve a path. */
    resolved = (const char *)1;
    assert(rh_manager_asset_ensure(RH_MANAGER_ASSET_LOGO, &resolved) == CANOPUS_SVC_ERR_STATE);
    assert(resolved == NULL);

    assert(rh_manager_assets_install(&ctx) == 0);
    assert(rh_manager_assets_install(&ctx) == 0);

    if (fault == INVALID) {
        for (i = 0; i < FIRST_ASSET; i++) {
            assert(rh_manager_asset_ensure((enum rh_manager_asset)i, &resolved) == CANOPUS_SVC_ERR_ARGUMENT);
            assert(resolved == NULL && rh_manager_asset_path((enum rh_manager_asset)i) == NULL);
        }
        resolved = (const char *)1;
        assert(rh_manager_asset_ensure(RH_MANAGER_ASSET_COUNT, &resolved) == CANOPUS_SVC_ERR_ARGUMENT);
        assert(resolved == NULL);
        assert(rh_manager_asset_path(RH_MANAGER_ASSET_COUNT) == NULL);
        puts("Manager assets: out-of-range id rejected");
        return 0;
    }

    /* Mutate one resolved resource according to the fault. */
    fault_path(path, fault == MISSING ? FIRST_NAME : "logo.bin");
    if (fault == MISSING) {
        assert(unlink(path) == 0);
        target = FIRST_ASSET;
    } else if (fault == SHORT) {
        assert(stat(path, &st) == 0 && st.st_size > 0);
        FILE *f = fopen(path, "wb");
        assert(f);
        for (i = 0; i + 1 < (int)st.st_size; i++) fputc(0, f);
        fclose(f);
        target = RH_MANAGER_ASSET_LOGO;
    } else if (fault == ISDIR) {
        assert(unlink(path) == 0 && mkdir(path, 0700) == 0);
        target = RH_MANAGER_ASSET_LOGO;
    }

    for (i = FIRST_ASSET; i < RH_MANAGER_ASSET_COUNT; i++) {
        resolved = (const char *)1;
        rc = rh_manager_asset_ensure((enum rh_manager_asset)i, &resolved);
        if ((int)i == target && fault != NO_FAULT && fault != CACHED) {
            assert(rc < 0 && resolved == NULL);
            assert(rh_manager_asset_path((enum rh_manager_asset)i) == NULL);
        } else {
            assert(rc == 0 && resolved && resolved[0] == '/');
            assert(rh_manager_asset_path((enum rh_manager_asset)i) == resolved);
        }
    }

    /* A second pass must return the latched paths; an unfaulted resolver is
     * stable, while a faulted resource is re-checked and fails the same way. */
    for (i = FIRST_ASSET; i < RH_MANAGER_ASSET_COUNT; i++) {
        resolved = (const char *)1;
        rc = rh_manager_asset_ensure((enum rh_manager_asset)i, &resolved);
        if ((int)i == target && fault != NO_FAULT && fault != CACHED) {
            assert(rc < 0 && resolved == NULL);
        } else {
            assert(rc == 0 && resolved);
        }
    }

    if (fault == NO_FAULT) {
        test_bundled_redirect_materialization(argv[1]);
    }

    puts("Manager assets: extracted resource resolution, size/missing/dir faults passed");
    return 0;
}
