# Xiaomi Band 10 3.1.28 exact identity recovery

Physical device: **NOT_PROBED**. The identity work below does not change any
framework symbol policy, approval state, or capability. Restricted/PENDING
states remain unchanged. GPU/cache fault recovery, pixels, performance, and
framework restart safety are not established by static recovery.

The exact firmware analyzed is `o66tc_v3.1.28` (`vela_ap.bin`, 7,515,648 bytes,
SHA-256 `fb726472416e99ba11d1c20ce8f0d4f0831a6e9a673d63bb5918e2c3921d8845`).
XIP flash starts at `0x0c0a0000` (end `0x0c7cae00`); cached flash alias starts at
`0x2c0a0000`; startup `.data`/`.bss` span `[0x2007eac8, 0x200dab48)`. Panel
resolution is `212 x 520` (`0xd4 x 0x208`), running LVGL 9.1 (`o66_cn`).

## Native roots, caches, and background owners

| Identity | 3.1.28 value | Exact AP evidence |
| --- | --- | --- |
| Default display slot | `0x200a2404` | Width `0x0c2b96f5` and height `0x0c2b9715` accessors (`+688` active screen, `+728` event list, `784`B node) |
| LVGL global, image cache, header cache | `0x200a23f0`, `0x200a24ec`, `0x200a24f0` | LVGL initializer and cache consumers; cache list at `+44`/`+48` |
| Image/cache classes | `0x2c6a69ac`, `0x2c6d4564`, `0x2c6d453c` | Image constructor and exact cache class vtables (`w=+64`, `h=+68`, `src_type=+92`) |
| POSIX driver/cache/open slot | `0x200a2594`, `0x200a2598`, `0x200a25a0` | Initializer registers `'/'`, `cache_size=0`, and callable `0x0c2f8861` |
| Draw-buffer handlers | `0x200a24c8` | Used internally by 4-arg `lv_draw_buf_create` (`0x0c2c2145`) |
| Launcher root/cache | `0x200aad48`, `0x200aad5c` | Launcher app list creation and update |
| More-page root/cache | `0x200ab370`, `0x200ab49c` | More-page list creation and update |
| Control-center root slot | `0x200a5e18` | `app_control_page_create` (`0x0c293791`); holds root directly (`bg_child(root)` uses base class `0x2c6a6a60`) |
| Notification container/list | `0x200aad4c`, `0x200ac808` | Notification dispatcher and list class `0x2c6d214c` |
| QuickApp registry / service | `0x20081418`, `0x20081420`, `0x0c471b81` | Service `0x2c681f04`, app record `+8` package, `+12` icon |
| FreeType context / font manager | `0x200a25c8`, `0x200a25d4` | `lv_freetype_font_init`/`delete`, `24`B face key, bitmap/outline callbacks (`+24` event, `+28` face cache, `556` idle list) |
| BES D-cache maintenance | `0x0c4e0e11`, `0x0c4e0c59` | 3-arg `hal_cache_sync(id, addr, len)` (`0xFFFFFFFFu` cleans all) and `hal_cache_invalidate(id, addr, len)` |

## Corona integration

Build with `sh scripts/build.sh xiaomi-band-10-3.1.28`. The build checks the
pack and generated header against the pinned AP hash, then scopes the extra
constants in `build.toml` to a temporary single-target manifest. The standalone
CLI verify command does not read manifest constants. Packaging compares the
staged ELF against the verified build copy and verifies the package and CMI2.

The O66 platform, cache tests and background implementation come from Corona
PR #4 (ea922a9), adapted from Magic 6ac3b1a under AGPL-3.0. The runtime checks
firmware entry bytes before touching native caches. Cache retirement runs on
the UI timer and drops individual paths. Active-screen invalidation preserves
existing image geometry. Background discovery covers launcher, control center,
notifications and widgets. The adapter tracks object deletion (event 35)
and captures a static blur on the first visible frame of a configured panel.
Automatic UI restart is disabled for this target.

### Shared o66 blur timing

Both 3.1.28 and 3.1.33 send display event 53 after layout and before setting
the rendering flag at display byte 58, bit 1. The call sites are 0x0c2be52c
and 0x0c26e244 respectively. RH_LB_DISPLAY_EVENT_ADD takes the event list at
display + 728. RH_FW_INVALIDATE_AREA takes a display and a rectangle. The
native object wrappers call it at 0x0c2bb650 and 0x0c26bf8e.

Only a transition from clipped/hidden to visible arms a capture. A poll can
rearm two retries and request redraw, but never takes a snapshot. Returning
to the face retires the image. Every new entry captures even when the root,
selection and engine addresses were recycled. One descriptor remains pinned
until GPU completion, including across configuration changes. All surfaces
resolve it at draw time. The 48 × 123 RGB888 filter workspace is reused
until blur is disabled.

The host model covers four directions, clipping, uninterrupted screen-on
face changes, descriptor retirement and pixel parity. Verify gesture timing,
GPU output and long-run stability separately on each device.

The shared font transaction uses the 32-byte FreeType context, 24-byte face
key and 784-byte display layout. QuickApp lookup follows the service table
at offset 12. Canopus publishes a RAM copy of the 34-entry activity table
when registering a module launcher. Only index 13 (app classification) may
differ. Mirage confirms that two list links precede the app record strings.
The PR author's hardware results apply to the original PR build only.
