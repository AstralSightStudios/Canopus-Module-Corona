#ifndef RESOURCE_HOOK_Q66_1033_H
#define RESOURCE_HOOK_Q66_1033_H

#ifndef RESOURCE_HOOK_TARGET_H
#error "Include resource_hook_target.h rather than resource_hook_q66_1033.h directly."
#endif

/* Exact Xiaomi Band 10 (o66tc) 3.1.33 LVGL 9.1 native calendar bindings.
 * Every callable symbol carries its Thumb bit; the receipt words were re-read
 * from the 3.1.33 image and match the 3.1.28 receipts, so the calendar guard
 * still rejects a mismatched firmware.
 */

#define RH_CN_CENTER 0x0c238998u
#define RH_CN_BG_OPA 0x0c26cd30u
#define RH_CN_FONT_CREATE_RAW 0x0c3159fcu
#define RH_CN_IMAGE_SERIALIZE 0x0c37dae4u
#define RH_CN_DRAW_IMAGE 0x0c27372cu
#define RH_CN_VG_CACHE_SUBMIT 0x0c562740u
#define RH_LB_DISPLAY_EVENT_LIST 0x200a232cu
#define RH_LB_SPEC_CHILD_COUNT 0x200a23f8u
#define RH_LB_MAIN_OWNER 0x200aac84u
#define RH_LB_MAIN_LIST 0x200aad0cu
#define RH_LB_WATCHFACE_ROOT 0x200b27fcu
#define RH_LB_WATCHFACE_CACHE 0x200b293cu
#define RH_LB_OBJECT_CLASS 0x2c6ae704u
#define RH_LB_FONT_FALLBACK 0x2c736cf4u
#define RH_FW_POSIX_OPEN_B 0x0c2aef20u
#define RH_FW_POSIX_OPEN_C 0x0c2aef64u
#define RH_FW_POSIX_OPEN_D 0x0c2aefb4u
#define RH_LB_OBJECT_GET_CHILD 0x0c269f08u
#define RH_LB_OBJECT_REMOVE_STYLE 0x0c26c698u
#define RH_LB_OBJECT_ADD_STYLE 0x0c26c7a8u
#define RH_LB_DRAW_IMAGE_INIT 0x0c272a82u
#define RH_LB_STYLE_SET_PROP 0x0c2dc858u
#define RH_LB_STYLE_INIT 0x0c2dcfc4u
#define RH_LB_STYLE_RESET 0x0c2dd058u
#define RH_LB_FR_DRAW_SLOT 0x200a240cu
#define RH_FLASH_XIP_START 0x0c0a0000u
#define RH_FLASH_XIP_END 0x0c7cca70u
#define RH_FLASH_CACHED_START 0x2c0a0000u
#define RH_FLASH_CACHED_END 0x2c7cca70u
#define RH_CN_SCREEN_ACTIVE 0x0c26a464u
#define RH_CN_CLOCK 0x0c0ea200u
#define RH_CN_LOCALTIME 0x0c11cff0u
#define RH_CN_ROOT_CREATE 0x0c23222eu
#define RH_CN_SIZE 0x0c26cc76u
#define RH_CN_ROOT_STYLE 0x0c3826f0u
#define RH_CN_IMAGE_CREATE 0x0c232078u
#define RH_CN_IMAGE_SOURCE 0x0c30b8bcu
#define RH_CN_IMAGE_INFO 0x0c2736fcu
#define RH_CN_LABEL_CREATE 0x0c30901cu
#define RH_CN_LABEL_TEXT 0x0c30c730u
#define RH_CN_COLOR 0x0c26ce82u
#define RH_CN_TEXT_ALIGN 0x0c26cee4u
#define RH_CN_FONT_STYLE 0x0c26ceb8u
#define RH_CN_ALIGN 0x0c26cbc0u
#define RH_CN_FONT_RESOLVE 0x0c3838dcu
#define RH_CN_FONT_CREATE 0x0c4e6d18u
#define RH_CN_FONT_DESTROY 0x0c312da0u
#define RH_CN_WEEKDAY 0x0c2d4ed8u
#define RH_CN_SNAPSHOT 0x0c46a450u
#define RH_CN_SNAPSHOT_FREE 0x0c46a4c8u
#define RH_CN_OBJECT_DELETE 0x0c26d960u
#define RH_CN_GPU_FINISH 0x0c55be6cu
#define RH_CN_CACHE_SYNC 0x0c4e0fd8u
#define RH_CN_CACHE_INVALIDATE 0x0c4e0e20u
#define RH_CN_PREMULTIPLY 0x0c530c10u
#define RH_CN_INVALIDATE_BUF 0x0c2d8348u
#define RH_CN_GENERATE 0x0c2bead4u
#define RH_CN_FONT_DAY 0x200a2ce4u
#define RH_CN_FONT_WEEK 0x200a2510u
#define RH_CN_RECEIPT_GENERATE 0x47f0e92du
#define RH_CN_RECEIPT_GENERATE_NEXT 0xb0ce2400u
#define RH_CN_RECEIPT_CLOCK 0xb085b5f0u
#define RH_CN_RECEIPT_LOCALTIME 0xb082b580u
#define RH_CN_RECEIPT_SNAPSHOT 0x4605b5b0u
#define RH_CN_RECEIPT_FONT_CREATE 0xb083b590u
#define RH_CN_RECEIPT_FONT_DESTROY 0x41f0e92du
#define RH_CN_RECEIPT_GPU_FINISH 0x4c17b510u
#define RH_CN_FONT_NAME_DAY 0x2c7361ffu
#define RH_CN_FONT_NAME_WEEK 0x2c7361ffu
#define RH_CN_FONT_FALLBACK 0x2c69d5c8u

#endif /* RESOURCE_HOOK_Q66_1033_H */
