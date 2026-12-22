#include "resource_hook_quickapp.h"
#include "resource_hook_target.h"

#if !RH_HAS_QUICKAPP_ICONS
int rh_platform_quickapp_icon_path(const char *package, char out[RH_PATH]) {
    (void)package;
    if (out) out[0] = 0;
    return -2;
}
int rh_platform_quickapp_icon_diag(char raw[RH_PATH]) {
    if (raw) raw[0] = 0;
    return 0;
}
void rh_platform_quickapp_icon_diag_words(uint32_t words[4]) {
    if (words) {
        words[0] = 0; words[1] = 0; words[2] = 0; words[3] = 0;
    }
}
#else
/* Independently recovered from the exact AP IDBs, not a relocation rule.
 * Slot 3 is the active package-name registry; slot 4 is a different registry.
 * See targets/<exact-target>/quickapp-icons.md for instruction fingerprints. */
#if defined(RH_TARGET_P65) && RH_TARGET_P65
#define QA_SERVICE_SLOT RH_P65_QA_SERVICE_SLOT
#define QA_REGISTRY_SLOT RH_P65_QA_REGISTRY_SLOT
#define QA_SERVICE RH_P65_QA_SERVICE
#define QA_LOOKUP RH_P65_QA_LOOKUP
#define QA_PACKAGE_OFFSET RH_P65_QA_PACKAGE_OFFSET
#define QA_ICON_OFFSET RH_P65_QA_ICON_OFFSET
#define QA_APP_ROOT RH_P65_QA_APP_ROOT
#define QA_FLASH_END RH_P65_QA_FLASH_END
#elif RH_TARGET_O66
/* Exact o66 3.1.28 / 3.1.33 values come from the target header, because the
 * two firmwares moved every one of them. */
#define QA_SERVICE_SLOT RH_FW_QA_SERVICE_SLOT
#define QA_REGISTRY_SLOT RH_FW_QA_REGISTRY_SLOT
#define QA_SERVICE RH_FW_QA_SERVICE
#define QA_LOOKUP RH_FW_QA_LOOKUP
#define QA_PACKAGE_OFFSET RH_FW_QA_PACKAGE_OFFSET
#define QA_ICON_OFFSET RH_FW_QA_ICON_OFFSET
#define QA_APP_ROOT "/data/quickapp/app/"
#define QA_FLASH_START RH_FW_QA_FLASH_START
#define QA_FLASH_END RH_FW_QA_FLASH_END
#elif defined(RH_TARGET_1043) && RH_TARGET_1043
#define QA_SERVICE_SLOT 0x200eb658u
#define QA_REGISTRY_SLOT 0x200eb650u
#define QA_SERVICE 0x2cdbb054u
#define QA_LOOKUP 0x0ca69e81u
#define QA_PACKAGE_OFFSET 8u
#define QA_ICON_OFFSET 12u
#define QA_APP_ROOT "/data/app/"
#define QA_FLASH_END 0x0cde8190u
#elif defined(RH_TARGET_230) && RH_TARGET_230
#define QA_SERVICE_SLOT 0x20084e74u
#define QA_REGISTRY_SLOT 0x20084e6cu
#define QA_SERVICE 0x2ca3cb54u
#define QA_LOOKUP 0x0c6a0febu
#define QA_PACKAGE_OFFSET 12u
#define QA_ICON_OFFSET 16u
#define QA_APP_ROOT "/data/quickapp/app/"
#define QA_FLASH_END 0x0cd00000u
#elif defined(RH_TARGET_179) && RH_TARGET_179
/* Exact .179 DATA initializer and package registry; see target address map. */
#define QA_SERVICE_SLOT 0x20084e74u
#define QA_REGISTRY_SLOT 0x20084e6cu
#define QA_SERVICE 0x2ca3b5ccu
#define QA_LOOKUP 0x0c69faebu
#define QA_PACKAGE_OFFSET 12u
#define QA_ICON_OFFSET 16u
#define QA_APP_ROOT "/data/quickapp/app/"
#define QA_FLASH_END 0x0cd00000u
#elif defined(RH_TARGET_177) && RH_TARGET_177
#define QA_SERVICE_SLOT 0x20084e74u
#define QA_REGISTRY_SLOT 0x20084e6cu
#define QA_SERVICE 0x2ca3b4b4u
#define QA_LOOKUP 0x0c69fa6bu
#define QA_PACKAGE_OFFSET 12u
#define QA_ICON_OFFSET 16u
#define QA_APP_ROOT "/data/quickapp/app/"
#define QA_FLASH_END 0x0cd00000u
#else
#define QA_SERVICE_SLOT 0x20084ec4u
#define QA_REGISTRY_SLOT 0x20084ebcu
#if defined(RH_TARGET_155) && RH_TARGET_155
#define QA_SERVICE 0x2ca3da58u
#define QA_LOOKUP 0x0c6a1693u
#else
#define QA_SERVICE 0x2ca3da68u
#define QA_LOOKUP 0x0c6a16a3u
#endif
#define QA_PACKAGE_OFFSET 12u
#define QA_ICON_OFFSET 16u
#define QA_APP_ROOT "/data/quickapp/app/"
#define QA_FLASH_END 0x0cd00000u
#endif

/* Host memory/native-leaf injection follows the font adapter convention.
 * Production builds have no imports, heap, libc or SDK veneer dependencies. */
#ifdef RH_QUICKAPP_ICON_TEST
extern uint32_t rh_qa_read(uint32_t, unsigned);
extern uint32_t rh_qa_lookup(uint32_t, const char *);
#define word(a) rh_qa_read((a), 4)
#define byte(a) rh_qa_read((a), 1)
#define lookup(a,p) rh_qa_lookup((a),(p))
#else
static uint32_t word(uint32_t a) { return *(volatile const uint32_t *)(uintptr_t)a; }
static uint32_t byte(uint32_t a) { return *(volatile const unsigned char *)(uintptr_t)a; }
#define lookup(a,p) (((uint32_t (*)(const char *))(uintptr_t)(a))(p))
#endif

static int region(uint32_t p, uint32_t n, uint32_t lo, uint32_t hi) {
    return p >= lo && p < hi && n <= hi - p;
}
static int ram(uint32_t p, uint32_t n) {
    return region(p, n, 0x20000000u, 0x20160000u) ||
           region(p, n, 0x3c000000u, 0x3d000000u)
#if defined(RH_TARGET_1043) && RH_TARGET_1043
           /* .043 initializes Umem at 0x3c271400 with size 0x01d4ec00
            * (AP 0x0c19d4fc, consumed at 0x0c202f38). Registry nodes,
            * records and strings may occupy the upper part of this heap. */
           || region(p, n, 0x3c271400u, 0x3dfc0000u)
#endif
           ;
}
static int valid_service(uint32_t service) {
    if (word(QA_SERVICE + 12u) != QA_LOOKUP) return 0;
    if (service == QA_SERVICE) return 1;
#if RH_TARGET_O66
    /* Canopus module_activity_dispatch_install copies the firmware table
     * into RAM and replaces only the app classifier. The lookup at index 3
     * must still match the ROM table; we only call the pinned QA_LOOKUP. */
    enum { entries = 34, classifier = 13 };
    if ((service & 3u) || !ram(service, entries * 4u)) return 0;
    for (uint32_t i = 0; i < entries; ++i) {
        if (i != classifier && word(service + i * 4u) != word(QA_SERVICE + i * 4u))
            return 0;
    }
    return 1;
#elif defined(RH_TARGET_1043) && RH_TARGET_1043
    /* Physical .043 devices can move QA_SERVICE_SLOT to a Umem RAM copy of
     * the 34-entry table while keeping slot 3 at QA_LOOKUP; we only call the
     * pinned QA_LOOKUP directly. */
    enum { entries = 34 };
    uint32_t matches = 0, i;
    if ((service & 3u) || !ram(service, entries * 4u)) return 0;
    if (word(service + 12u) != QA_LOOKUP) return 0;
    for (i = 0; i < entries; ++i) {
        if (word(service + i * 4u) == word(QA_SERVICE + i * 4u)) ++matches;
    }
    return matches >= 30u;
#else
    /* Band 11 runtime moves QA_SERVICE_SLOT to a RAM-constructed dispatch
     * object whose slots duplicate the flash table (139/155/177/179/230);
     * the constructor keeps slot 3 at QA_LOOKUP. We only call the pinned
     * QA_LOOKUP directly and tolerate a bounded number of entries that the
     * runtime legitimately rebinds (e.g. its own classifier or object head). */
    enum { entries = 34 };
    uint32_t matches = 0, i;
    if ((service & 3u) || !ram(service, entries * 4u)) return 0;
    if (word(service + 12u) != QA_LOOKUP) return 0;
    for (i = 0; i < entries; ++i) {
        if (word(service + i * 4u) == word(QA_SERVICE + i * 4u)) ++matches;
    }
    return matches >= 30u;
#endif
}
#ifndef QA_FLASH_START
enum { QA_FLASH_START = 0x0c0c0000u };
#endif
static int readable(uint32_t p) {
    return ram(p, 1) || region(p, 1, QA_FLASH_START, QA_FLASH_END) ||
           region(p, 1, QA_FLASH_START + 0x20000000u, QA_FLASH_END + 0x20000000u);
}
static int string(uint32_t p, char out[RH_PATH]) {
    uint32_t i;
    for (i = 0; i < RH_PATH; ++i) {
        if (!readable(p + i)) return -1;
        out[i] = (char)byte(p + i);
        if (!out[i]) return (int)i;
    }
    return -1;
}
static int equal(const char *a, const char *b) {
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
/* Native hashmap lookup asserts on a null root and follows unchecked chains.
 * Preflight precisely the selected bucket with bounded, readable keys/nodes;
 * the owner-task contract keeps this view stable through the native call.
 * The real native lookup still selects the record (we do not substitute a
 * private name map or scan the secondary registry).
 * Returns 1 when the selected bucket is consistent, 0 when the registry is
 * empty (the native lookup would miss too), and -3 for a registry that is
 * unaligned, out of extent, or has a torn/malformed selected bucket chain.
 * The caller reports -3 separately from permanent failures: app install and
 * uninstall legitimately mutate the registry while a reload waits. */
static int registry_valid(uint32_t map, const char *package, char scratch[RH_PATH]) {
    uint32_t count, hash = 5381u, node, steps = 0, i;
    if ((map & 3u) || !ram(map, 4)) return -3;
    count = word(map);
    if (!count) return 0;
    if (count > 4096u || (count & (count - 1u)) ||
        !ram(map, 4u * (count + 1u))) return -3;
    for (i = 0; package[i]; ++i) hash = hash * 33u + (unsigned char)package[i];
    node = word(map + 4u * (1u + (hash & (count - 1u))));
    while (node) {
        int n;
        if (++steps > 1024u || (node & 3u) || !ram(node, 20)) return -3;
        n = string(word(node + 4u), scratch);
        if (n < 0 || word(node + 8u) != (uint32_t)n + 1u) return -3;
        node = word(node + 16u);
    }
    return 1;
}
/* Absolute byte pathname, collapsing redundant non-trailing "." segments
 * preserved verbatim by firmware (e.g. manifest "/common/./icon.png").
 * Reject empty/trailing-dot/traversal segments and protocol/descriptor sources.
 * The native record, not its package spelling, determines the icon pathname
 * beneath the target app root. */
static int normalize_path(const char *s, char out[RH_PATH], uint32_t *out_len) {
    uint32_t i = 1, start = 1, w = 0;
    if (s[0] != '/') return 0;
    for (;;) {
        if (s[i] == '/' || !s[i]) {
            uint32_t n = i - start;
            if (!n || (n == 2 && s[start] == '.' && s[start + 1] == '.')) return 0;
            if (n == 1 && s[start] == '.') {
                if (!s[i]) return 0;
            } else {
                uint32_t k;
                if (w + 1u + n >= RH_PATH) return 0;
                out[w++] = '/';
                for (k = 0; k < n; ++k) out[w++] = s[start + k];
            }
            if (!s[i]) {
                out[w] = 0;
                *out_len = w;
                return 1;
            }
            start = i + 1;
        } else {
            unsigned char c = (unsigned char)s[i];
            if (c < 32u || c == 127u || c == ':' || c == '\\') return 0;
        }
        ++i;
    }
}

static int valid_icon_path(const char *path, uint32_t length) {
    static const char root[] = QA_APP_ROOT;
    static const char module_root[] = "/data/canopus/m.";
    uint32_t i;
    if (length < 5u || !equal(path + length - 4u, ".bin")) return 0;
    if (length >= sizeof(root) - 1u + 5u) {
        for (i = 0; i < sizeof(root) - 1u && path[i] == root[i]; ++i) {}
        if (i == sizeof(root) - 1u) return 1;
    }
    if (length >= sizeof(module_root) - 1u + 7u) {
        for (i = 0; i < sizeof(module_root) - 1u && path[i] == module_root[i]; ++i) {}
        if (i == sizeof(module_root) - 1u) {
            while (i < length && path[i] != '/') ++i;
            if (i > sizeof(module_root) - 1u && i < length &&
                length >= i + 1u + 5u) return 1;
        }
    }
    return 0;
}

static char qa_diag_raw[RH_PATH];
static unsigned char qa_diag_stage;
static uint32_t qa_diag_words[4];
static void qa_diag_copy(const char *raw) {
    uint32_t i = 0;
    if (raw) {
        while (i + 1u < RH_PATH && raw[i]) {
            qa_diag_raw[i] = raw[i];
            ++i;
        }
    }
    qa_diag_raw[i] = 0;
}
static int qa_diag_fail(unsigned char stage, int rc) {
    qa_diag_stage = stage;
    return rc;
}
int rh_platform_quickapp_icon_diag(char raw[RH_PATH]) {
    uint32_t i = 0;
    if (raw) {
        while (i + 1u < RH_PATH && qa_diag_raw[i]) {
            raw[i] = qa_diag_raw[i];
            ++i;
        }
        raw[i] = 0;
    }
    return (int)qa_diag_stage;
}
void rh_platform_quickapp_icon_diag_words(uint32_t words[4]) {
    uint32_t i;
    if (words) {
        for (i = 0; i < 4u; ++i) words[i] = qa_diag_words[i];
    }
}

int rh_platform_quickapp_icon_path(const char *package, char out[RH_PATH]) {
    char identity[RH_PATH], path[RH_PATH];
    uint32_t service, map, app, pkg, icon, i, n, canonical_length;
    int length, registry;
    /* Resolver contract: 1 = resolved path, 0 = not registered (skip),
     * -1 = permanent argument/identity/path-policy failure, -2 = registered
     * path rejected by policy, -3 = registry busy/inconsistent and -4 = record
     * busy/replaced (both transient; config.c reports them as -2106 so a
     * receipt can ask for an immediate retry instead of blaming the config). */
    qa_diag_stage = 0;
    qa_diag_raw[0] = 0;
    qa_diag_words[0] = 0; qa_diag_words[1] = 0;
    qa_diag_words[2] = 0; qa_diag_words[3] = 0;
    if (!out) return qa_diag_fail(1u, -1);
    out[0] = 0;
    if (!package) return qa_diag_fail(1u, -1);
    /* Opaque registry key, including empty: constrain only byte length and
     * C-string/TSV transport controls, never interpret it as a pathname. */
    for (n = 0; n < RH_PATH && package[n]; ++n) {
        unsigned char c = (unsigned char)package[n];
        if (c < 32u || c == 127u) return qa_diag_fail(1u, -1);
    }
    if (n == RH_PATH) return qa_diag_fail(1u, -1);
    service = word(QA_SERVICE_SLOT);
    qa_diag_words[0] = service;
    qa_diag_words[3] = word(QA_REGISTRY_SLOT);
    if (!service) return 0;
    qa_diag_words[1] = word(QA_SERVICE + 12u);
    if (!(service & 3u) &&
        (ram(service, 16u) ||
         region(service, 16u, QA_FLASH_START, QA_FLASH_END) ||
         region(service, 16u, QA_FLASH_START + 0x20000000u, QA_FLASH_END + 0x20000000u)))
        qa_diag_words[2] = word(service + 12u);
    if (!valid_service(service)) return qa_diag_fail(2u, -1);
    map = word(QA_REGISTRY_SLOT);
    qa_diag_words[3] = map;
    if (!map) return 0;
    registry = registry_valid(map, package, identity);
    if (registry < 0) return qa_diag_fail(3u, registry);
    if (!registry) return 0;
    app = lookup(QA_LOOKUP, package);
    if (!app) return 0;
    if ((app & 3u) || !ram(app, QA_ICON_OFFSET + 4u)) return qa_diag_fail(4u, -4);
    pkg = word(app + QA_PACKAGE_OFFSET);
    icon = word(app + QA_ICON_OFFSET);
    if (string(pkg, identity) < 0 || !equal(identity, package)) return qa_diag_fail(9u, -4);
    if (!icon) return 0;
    length = string(icon, path);
    if (length < 0) return qa_diag_fail(5u, -4);
    if (!length) return 0;
    qa_diag_copy(path);
    if (path[0] != '/') return qa_diag_fail(6u, -2);
    /* Reuse dead identity scratch to avoid extra stack on Cortex-M33. */
    if (!normalize_path(path, identity, &canonical_length)) return qa_diag_fail(7u, -1);
    /* Trust the exact app record's registered path, not a package directory.
     * Retain a minimum five-byte relative pathname and lowercase BIN suffix. */
    if (!valid_icon_path(identity, canonical_length)) return qa_diag_fail(8u, -2);
    /* Recheck the borrowed owner fields before publishing the independent copy.
     * This detects replacement, not arbitrary races; owner task is mandatory. */
    if (word(QA_SERVICE_SLOT) != service || word(QA_REGISTRY_SLOT) != map ||
        word(app + QA_PACKAGE_OFFSET) != pkg || word(app + QA_ICON_OFFSET) != icon)
        return qa_diag_fail(4u, -4);
    for (i = 0; i <= canonical_length; ++i) out[i] = identity[i];
    return 1;
}
#endif /* RH_HAS_QUICKAPP_ICONS */
