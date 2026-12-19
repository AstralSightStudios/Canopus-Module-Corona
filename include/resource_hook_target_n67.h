#ifndef RESOURCE_HOOK_TARGET_N67_H
#define RESOURCE_HOOK_TARGET_N67_H

/* N67 3.1.190, LVGL 8. See targets/xiaomi-band-9-pro-3.1.190/.
 * Both drivers have an 8-byte prefix. Their handles are not interchangeable. */
#define RH_FW_POSIX_DRIVER 0x200bf330u
#define RH_FW_POSIX_OPEN_SLOT (RH_FW_POSIX_DRIVER + 8u)
#define RH_FW_POSIX_OPEN 0x0c24b2b1u
#define RH_N67_ARCHIVE_DRIVER 0x200d121cu
#define RH_N67_CACHE_API 0x200bf37cu
#define RH_N67_CACHE_LRU 0x200c0460u
#define RH_N67_CACHE_OPEN 0x0c26f249u
#define RH_N67_CACHE_RESIZE 0x0c267a99u
#define RH_N67_CACHE_INVALIDATE 0x0c267c61u
/* Stock launcher update_icon(void) and its owned LVGL image descriptor. */
#define RH_N67_CALENDAR_UPDATE 0x0c2a43c9u
#define RH_N67_CALENDAR_SLOT 0x200cb67cu
#define RH_N67_LOCALTIME 0x0c0f12d5u
#define RH_N67_TEXT_COLOR 0x0c24303bu
#define RH_N67_TEXT_ALIGN 0x0c24308bu
#define RH_N67_OBJ_ALIGN 0x0c23afe3u
#define RH_N67_OBJ_DELETE 0x0c242785u
#define RH_N67_OBJ_INVALIDATE 0x0c23b38bu
#define RH_N67_SNAPSHOT_TAKE 0x0c43b6f5u
#define RH_N67_SNAPSHOT_FREE 0x0c43478bu
#define RH_N67_FALLBACK_FONT 0x2c681730u
#define RH_N67_VERSION 0x0c080810u
#define RH_N67_BUILD 0x0c080850u
#define RH_N67_BUILD_ID "CONBINE_LTALM054_T1190_09161923_release_6006"

struct canopus_context_v1;
struct rh_state;
struct rh_mapping_view;
struct rh_calendar_config;
int rh_n67_render_calendar(const struct rh_calendar_config *, unsigned force);
int rh_n67_calendar_owned(void);
int rh_n67_cache_ready(void);
int rh_n67_retire_images(const struct rh_mapping_view *, const struct rh_mapping_view *);
int rh_n67_install_archive(const struct canopus_context_v1 *, struct rh_state *,
                           int (*resolve)(const char *, char *));
void rh_n67_remove_archive(const struct canopus_context_v1 *);

#endif
