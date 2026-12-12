#ifndef RESOURCE_HOOK_Q66_1028_H
#define RESOURCE_HOOK_Q66_1028_H

#ifndef RESOURCE_HOOK_TARGET_H
#error "Include resource_hook_target.h rather than resource_hook_q66_1028.h directly."
#endif

/* Exact Xiaomi Band 10 (o66tc) 3.1.28 LVGL 9.1 native calendar bindings.
 * Every callable symbol carries its Thumb bit; receipt words match the even
 * entry instruction word verified directly against vela_ap.bin (SHA-256 fb726472...).
 */
#define RH_CN_CLOCK 0x0c0ea201u
#define RH_CN_LOCALTIME 0x0c11cff1u
#define RH_CN_ROOT_CREATE 0x0c22d6abu
#define RH_CN_SIZE 0x0c2bcc23u
#define RH_CN_ROOT_STYLE 0x0c382695u
#define RH_CN_IMAGE_CREATE 0x0c22d4f5u
#define RH_CN_IMAGE_SOURCE 0x0c34ce11u
#define RH_CN_IMAGE_INFO 0x0c2c38a1u
#define RH_CN_LABEL_CREATE 0x0c347b8du
#define RH_CN_LABEL_TEXT 0x0c34db6du
#define RH_CN_COLOR 0x0c2bce2fu
#define RH_CN_TEXT_ALIGN 0x0c2bce91u
#define RH_CN_FONT_STYLE 0x0c2bce65u
#define RH_CN_ALIGN 0x0c2bcb6du
#define RH_CN_FONT_RESOLVE 0x0c384e6du
#define RH_CN_FONT_CREATE 0x0c4e5d71u
#define RH_CN_FONT_DESTROY 0x0c351659u
#define RH_CN_WEEKDAY 0x0c2b4b21u
#define RH_CN_SNAPSHOT 0x0c46bd6du
#define RH_CN_SNAPSHOT_FREE 0x0c46bde5u
#define RH_CN_OBJECT_DELETE 0x0c2bdc49u
#define RH_CN_GPU_FINISH 0x0c55ad25u
#define RH_CN_CACHE_SYNC 0x0c4e0e11u
#define RH_CN_CACHE_INVALIDATE 0x0c4e0c59u
#define RH_CN_PREMULTIPLY 0x0c52f841u
#define RH_CN_INVALIDATE_BUF 0x0c31e6bdu
#define RH_CN_GENERATE 0x0c29d11du
#define RH_CN_FONT_DAY 0x200a2c34u
#define RH_CN_FONT_WEEK 0x200a25f0u
#define RH_CN_RECEIPT_GENERATE 0x47f0e92du
#define RH_CN_RECEIPT_GENERATE_NEXT 0xb0ce2400u
#define RH_CN_RECEIPT_CLOCK 0xb085b5f0u
#define RH_CN_RECEIPT_LOCALTIME 0xb082b580u
#define RH_CN_RECEIPT_SNAPSHOT 0x4605b5b0u
#define RH_CN_RECEIPT_FONT_CREATE 0xb083b590u
#define RH_CN_RECEIPT_FONT_DESTROY 0x41f0e92du
#define RH_CN_RECEIPT_GPU_FINISH 0x4c17b510u
#define RH_CN_FONT_NAME_DAY 0x2c734937u
#define RH_CN_FONT_NAME_WEEK 0x2c734937u
#define RH_CN_FONT_FALLBACK 0x2c69ea20u

#endif /* RESOURCE_HOOK_Q66_1028_H */
