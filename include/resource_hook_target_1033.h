#ifndef RESOURCE_HOOK_TARGET_1033_H
#define RESOURCE_HOOK_TARGET_1033_H

/* Exact Xiaomi Band 10 (o66tc) 3.1.33 identities.
 *
 * Recovered against vela_ap.bin (7,522,928 bytes, SHA-256 f8d5e314...9df7) by
 * whole-body Thumb fingerprints, anchored caller/callee neighbourhoods, the
 * shared veneer table and instruction-stream identity. Every value in
 * targets/xiaomi-band-10-3.1.33/address-map.json carries its own witness; the
 * host suite re-reads those bytes from the pinned image. Physical device
 * remains NOT_PROBED and no approval carries over from 3.1.28.
 */

#define RH_TARGET_ID_O66 "xiaomi-band-10-3.1.33"

/* QuickApp registry/service identities live here so quickapp_icon.c can stay
 * target-agnostic across the o66 family. */
#define RH_FW_QA_SERVICE_SLOT 0x20081750u
#define RH_FW_QA_REGISTRY_SLOT 0x20081748u
#define RH_FW_QA_SERVICE 0x2c68acd8u
#define RH_FW_QA_LOOKUP 0x0c471ef9u
#define RH_FW_QA_PACKAGE_OFFSET 8u
#define RH_FW_QA_ICON_OFFSET 12u
#define RH_FW_QA_FLASH_START 0x0c0a0000u
#define RH_FW_QA_FLASH_END 0x0c7cca70u

#define RH_CALENDAR_BACKGROUND "/resource/app/perpetual_calendar/launcher_icon.bin"
#define RH_CALENDAR_OUTPUT "/data/app/perpetual_calendar/calendar_icon.bin"
#define RH_FW_CALENDAR_PUBLISH 0x0c2bb551u
#define RH_FW_CALENDAR_LAUNCHER_SLOT 0x200855f8u
#define RH_FW_CALENDAR_GENERATE 0x0c2bead5u
#define RH_FW_POSIX_DRIVER 0x200a24ccu
#define RH_FW_POSIX_CACHE_SIZE 0x200a24d0u
#define RH_FW_POSIX_EXPECT_CACHE_SIZE 0u
#define RH_FW_POSIX_OPEN_SLOT 0x200a24d8u
#define RH_FW_POSIX_OPEN 0x0c2aeea9u
#define RH_FW_IMAGE_CACHE_SLOT 0x200a2424u
#define RH_FW_HEADER_CACHE_SLOT 0x200a2428u
#define RH_FW_IMAGE_CACHE_CLASS 0x2c6c06acu
#define RH_FW_HEADER_CACHE_CLASS 0x2c6c0684u
#define RH_FW_CACHE_DROP 0x0c2dc205u
#define RH_FW_CACHE_RELEASE 0x0c4f6fadu
#define RH_FW_CACHE_LIST_SIZE_OFFSET 44u
#define RH_FW_CACHE_LIST_HEAD_OFFSET 48u
#define RH_FW_IMAGE_OBJECT_CLASS 0x2c6a8af4u
#define RH_FW_IMAGE_SET_SRC 0x0c30b8bdu
#define RH_FW_IMAGE_GET_INFO 0x0c2736fdu
#define RH_FW_IMAGE_SOURCE_TYPE_OFFSET 92u
#define RH_FW_IMAGE_W_OFFSET 64u
#define RH_FW_IMAGE_H_OFFSET 68u
#define RH_FW_SPEC_CHILD_COUNT_OFFSET 44u
#define RH_FW_OBJECT_TREE_WALK 0x0c26a28du
#define RH_FW_OBJECT_STYLE_GET 0x0c268e11u
#define RH_FW_OBJECT_STYLE_REFRESH 0x0c26c51du
#define RH_FW_OBJECT_STYLE_SET 0x0c26c9d9u
#define RH_FW_DISPLAY_SLOT 0x200a233cu
#define RH_FW_DISPLAY_ACTIVE_SCREEN_OFFSET 0x2ecu
#define RH_FW_DISPLAY_EVENT_LIST_OFFSET 728u
#define RH_FW_DISPLAY_NODE_SIZE 784u
#define RH_FW_INVALIDATE_AREA 0x0c26be31u
#define RH_FW_DISPLAY_WIDTH 0x0c26a321u
#define RH_FW_DISPLAY_HEIGHT 0x0c26a341u
#define RH_FW_UIKIT_SLOT 0x200a250cu
#define RH_FW_UIKIT_MANAGER_OFFSET 28u
#define RH_FW_MANAGER_PATH_LIST_HEAD_OFFSET 28u
#define RH_FW_FONT_ADD_PATH 0x0c312cf1u
#define RH_FW_FONT_REMOVE_PATH 0x0c529f8du
#define RH_FW_FONT_RESOLVE_PATH 0x0c3110f5u
#define RH_FW_FONT_SET_PIXEL_SIZE 0x0c12d32bu
#define RH_FW_FR_INITIALIZED_SLOT 0x200a2328u
#define RH_FW_FR_DISPLAY_LIST 0x200a232cu
#define RH_FW_FR_STYLE_ENABLED_SLOT 0x200a234cu
#define RH_FW_FR_DRAW_SLOT 0x200a242cu
#define RH_FW_FR_CONTEXT_SLOT 0x200a2500u
#define RH_FW_FR_FACE_SIZE 24u
#define RH_FR_HAS_VECTOR_LABEL 0
#define RH_FW_FR_ALLOC 0x0c2d9ee7u
#define RH_FW_FR_FREE 0x0c2d99f5u
#define RH_FW_FR_CACHE_INIT 0x0c2dc191u
#define RH_FW_FR_CACHE_ACQUIRE 0x0c4f6f95u
#define RH_FW_FR_CACHE_ACQUIRE_CREATE 0x0c2dc2d9u
#define RH_FW_FR_LIST_REMOVE 0x0c2d89c1u
#define RH_FW_FR_DROP_FACE_ID 0x0c2a4719u
#define RH_FW_FR_FT_MUL_FIX 0x0c12cac5u
#define RH_FW_FR_FACE_COMPARE 0x0c2a9587u
#define RH_FW_FR_FACE_CREATE 0x0c2a1c4du
#define RH_FW_FR_FACE_DESTROY 0x0c2a9555u
#define RH_FW_FR_METRICS_COMPARE 0x0c2a8a3fu
#define RH_FW_FR_METRICS_CREATE 0x0c2a98f9u
#define RH_FW_FR_METRICS_DESTROY 0x0c2a8a39u
#define RH_FW_FR_METRICS 0x0c2a9a75u
#define RH_FW_FR_OUTLINE 0x0c2a95cdu
#define RH_FW_FR_GLYPH_RELEASE 0x0c2a95e9u
#define RH_FW_FR_OUTLINE_COMPARE 0x0c2a8a71u
#define RH_FW_FR_OUTLINE_CREATE 0x0c2b0341u
#define RH_FW_FR_OUTLINE_DESTROY 0x0c2a9d05u
#define RH_FW_FR_OUTLINE_EVENT 0x0c27aa75u
#define RH_FW_FR_SW_DISPATCH 0x0c2795e5u
#define RH_FW_FR_VG_DISPATCH 0x0c281d41u
#define RH_FW_FR_GLYPH_PENDING_FREE 0x0c2a137du
#define RH_FW_FR_IMAGE_PENDING_FREE 0x0c2a1199u
#define RH_FW_FR_GRADIENT_PENDING_FREE 0x0c2a1199u
#define RH_LB_STYLE_SET RH_FW_OBJECT_STYLE_SET
#define RH_LB_OBJECT_EVENT_ADD 0x0c268965u
#define RH_LB_OBJECT_EVENT_REMOVE 0x0c268a15u
#define RH_LB_RECT_INIT 0x0c2732d5u
#define RH_LB_RECT_DRAW 0x0c27381du
#define RH_LB_LIST_CLASS 0x2c6b26acu
#define RH_LB_BASE_CLASS 0x2c6b2718u
#define RH_LB_MAIN_ROOT_SLOT 0x200aac9cu
#define RH_LB_MAIN_CACHE_SLOT 0x200aacb4u
#define RH_LB_MORE_ROOT_SLOT 0x200ab318u
#define RH_LB_MORE_CACHE_SLOT 0x200ab43cu
#define RH_LB_CONTROL_PRESENTER_SLOT 0x200a6f14u
#define RH_LB_NOTIFY_CONTAINER_SLOT 0x200aaca0u
#define RH_LB_NOTIFY_LIST_SLOT 0x200ac9acu
#define RH_LB_NOTIFY_LIST_CLASS 0x2c6d67a4u
#define RH_LB_DISPLAY_EVENT_ADD 0x0c2da389u
#define RH_LB_EVENT_ARRAY_AT 0x0c2d879du
#define RH_LB_EVENT_ARRAY_RESIZE 0x0c2dc725u
#define RH_LB_MEMMOVE 0x0c4e1449u
#define RH_LB_LAYOUT_UPDATE 0x0c26d3c1u
#define RH_LB_VISIBLE_AREA 0x0c26ab87u
#define RH_LB_GPU_FINISH 0x0c55be6du
#define RH_LB_DCACHE_SYNC 0x0c4e0fd9u
#define RH_LB_DCACHE_INVALIDATE 0x0c4e0e21u
#define RH_LB_MEMORY_BARRIER __asm__ volatile("dsb 0xf" ::: "memory")
#define RH_LB_SNAPSHOT_TAKE 0x0c3670d1u
#define RH_LB_SNAPSHOT_FREE 0x0c36562bu
#define RH_LB_DRAW_BUF_CREATE 0x0c271fa1u
#define RH_LB_DRAW_BUF_HANDLERS 0x200a2400u

#endif /* RESOURCE_HOOK_TARGET_1033_H */
