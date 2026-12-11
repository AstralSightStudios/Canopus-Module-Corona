/* Exact o66 3.1.28 resource ABI and entry receipts.
 * Source: Magic's same-AP adapter, AGPL-3.0; see targets/xiaomi-band-10-3.1.28/README.md. */
#ifndef RESOURCE_HOOK_O66_H
#define RESOURCE_HOOK_O66_H
#include <stdint.h>

#define RH_CALENDAR_BACKGROUND "/resource/app/perpetual_calendar/launcher_icon.bin"
#define RH_CALENDAR_OUTPUT "/data/app/perpetual_calendar/calendar_icon.bin"
#define RH_O66_SCREEN_ACTIVE 0x0c2b9839u
#define RH_O66_INVALIDATE 0x0c2bb65bu
#define RH_O66_GPU_FINISH 0x0c55ad25u

int rh_o66_calendar_restore(void);
void rh_o66_background_screen(int);
#if defined(RH_O66_PLATFORM_TEST)
uint8_t rh_o66_read_byte(uintptr_t);
#else
static inline uint8_t rh_o66_read_byte(uintptr_t addr) {
    return *(const volatile uint8_t *)addr;
}
#endif
static inline int rh_o66_guard(void) {
    static const uint8_t version[8] = {0x33u, 0x2eu, 0x31u, 0x2eu, 0x32u, 0x38u, 0x0au, 0x72u};
    static const uint32_t checks[][3] = {
        {0x0c0ea200u, 0xb085b5f0u, 0xaf00460eu}, /* clock_gettime */
        {0x0c11cff0u, 0xb082b580u, 0x6038af00u}, /* localtime_r */
        {0x0c22d4f4u, 0x2100b580u, 0xf11caf00u}, /* lv_image_create */
        {0x0c22d6aau, 0x2100b580u, 0xf08eaf00u}, /* lv_obj_create */
        {0x0c233b28u, 0xb5802300u, 0x2109461au}, /* lv_obj_center */
        {0x0c29ac8cu, 0x4b20b5b0u, 0x20064a20u}, /* calendar_publish */
        {0x0c29d11cu, 0x47f0e92du, 0xb0ce2400u}, /* calendar_renderer */
        {0x0c2b4b20u, 0x460cb598u, 0x2806af00u}, /* weekday_text */
        {0x0c2b7c40u, 0x4604b590u, 0xaf00b085u}, /* lv_obj_add_event */
        {0x0c2b7cf0u, 0x41f0e92du, 0x68804605u}, /* lv_obj_remove_event */
        {0x0c2b92f4u, 0x6880b580u, 0xb148af00u}, /* lv_obj_get_child */
        {0x0c2b9838u, 0xb083b590u, 0xaf024604u}, /* lv_display_get_screen_active */
        {0x0c2bb65au, 0xb085b590u, 0xaf004604u}, /* lv_obj_invalidate */
        {0x0c2bbe6cu, 0x4ff8e92du, 0x46044b3au}, /* lv_obj_refresh_style */
        {0x0c2bc5d8u, 0x4ff8e92du, 0x46884604u}, /* lv_obj_remove_style */
        {0x0c2bc784u, 0x47f0e92du, 0x8e43b082u}, /* lv_obj_add_style */
        {0x0c2bcb6cu, 0x4604b5f0u, 0x461e4615u}, /* lv_obj_align */
        {0x0c2bcc22u, 0x4604b5b0u, 0xaf004615u}, /* lv_obj_set_size */
        {0x0c2bccdcu, 0xb082b580u, 0xaf004613u}, /* lv_obj_set_style_bg_opa */
        {0x0c2bce2eu, 0x22004613u, 0xb084b580u}, /* lv_text_color */
        {0x0c2bce64u, 0xb082b580u, 0xaf004613u}, /* lv_text_font */
        {0x0c2bce90u, 0xb082b580u, 0xaf004613u}, /* lv_text_align */
        {0x0c2bdc48u, 0x41f0e92du, 0xf890b084u}, /* lv_obj_delete */
        {0x0c2c2c26u, 0x215cb598u, 0x4604af00u}, /* lv_draw_image_init */
        {0x0c2c38a0u, 0x4604b5b0u, 0xaf00b092u}, /* lv_image_info */
        {0x0c2c38d0u, 0x43f0e92du, 0x69cbb087u}, /* lv_draw_image */
        {0x0c2f3dbcu, 0x47f0e92du, 0xb08c2a1fu}, /* font_glyph_callback */
        {0x0c2f63e0u, 0x4ff0e92du, 0x4604b08du}, /* font_path_release */
        {0x0c2f8860u, 0x2a01b590u, 0x460bb0c5u}, /* posix_open */
        {0x0c31e6bcu, 0xb087b5f0u, 0x46044d18u}, /* lv_image_cache_drop */
        {0x0c31f050u, 0x4a07b590u, 0xe9d2af00u}, /* lv_fs_get_drv */
        {0x0c31f0a0u, 0x4604b5b0u, 0xaf006800u}, /* lv_list_insert */
        {0x0c31f3ceu, 0x460bb5b0u, 0xb140af00u}, /* lv_list_remove */
        {0x0c327d6cu, 0x41f0e92du, 0xaf004606u}, /* lv_timer_create */
        {0x0c327eb4u, 0x4a04b580u, 0x4290af00u}, /* lv_free */
        {0x0c327eccu, 0x4d06b5b0u, 0x46014604u}, /* lv_timer_delete */
        {0x0c328238u, 0xb085b5f0u, 0x607aaf02u}, /* lv_style_set_prop */
        {0x0c32e228u, 0x210cb580u, 0xf6ffaf00u}, /* lv_style_init */
        {0x0c32e234u, 0x7a03b598u, 0x2bff4604u}, /* lv_style_reset */
        {0x0c32e250u, 0xb083b590u, 0x6078af00u}, /* lv_calloc_bytes */
        {0x0c347b8cu, 0x4601b598u, 0x4804af00u}, /* lv_label_create */
        {0x0c34ce10u, 0x41f0e92du, 0xb090460eu}, /* lv_image_set_source */
        {0x0c34db6cu, 0x460db5f0u, 0xaf00b083u}, /* lv_label_set_text */
        {0x0c351658u, 0x41f0e92du, 0x4604b082u}, /* font_destroy */
        {0x0c355040u, 0x4ff0e92du, 0x460db091u}, /* font_factory */
        {0x0c355d68u, 0x4ff0e92du, 0x46804616u}, /* font_create */
        {0x0c3825fcu, 0x41f0e92du, 0x4605b086u}, /* image_serialize */
        {0x0c382694u, 0xb083b5f0u, 0x46044e1bu}, /* calendar_base_style */
        {0x0c384e6cu, 0xb082b580u, 0x1d3aaf00u}, /* style_font */
        {0x0c46bd6cu, 0x4605b5b0u, 0x480eb082u}, /* lv_snapshot_take */
        {0x0c46bde4u, 0x4604b598u, 0xb120af00u}, /* lv_snapshot_free */
        {0x0c471b58u, 0xb083b590u, 0x4b072400u}, /* quickapp_lookup */
        {0x0c4f541cu, 0x6803b5f8u, 0x68db2200u}, /* lv_cache_drop */
        {0x0c4f5714u, 0xb082b5b0u, 0x4605684bu}, /* lv_cache_release */
        {0x0c52e9d0u, 0x4ff0e92du, 0x4605b087u}, /* font_manager_delete */
        {0x0c55ad24u, 0x4c17b510u, 0x36fcf8d4u}, /* vg_lite_finish */
        {0x0c5615f8u, 0x4f00f5b1u, 0x4601460au}, /* vg_cache_submit */
    };
    for (unsigned i = 0; i < sizeof(version); i++)
        if (rh_o66_read_byte(0x0c64d7adu + i) != version[i]) return 0;
    for (unsigned i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        for (unsigned j = 0; j < 8; j++)
            if (rh_o66_read_byte(checks[i][0] + j) !=
                (uint8_t)(checks[i][1 + j / 4] >> (8 * (j % 4))))
                return 0;
    }
    return 1;
}
#endif
