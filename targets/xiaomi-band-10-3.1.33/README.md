# Xiaomi Band 10 3.1.33 exact identity recovery

Physical device: **NOT_PROBED**. This target carries no approval of any kind and
no capability state changes. Every record stays `restricted` / `PENDING` /
`not_probed`; nothing is promoted from 3.1.28. GPU/cache fault recovery, pixel
output, performance and framework restart safety are not established by static
recovery.

The exact firmware analyzed is `o66tc_v3.1.33` (`vela_ap.bin`, 7,522,928 bytes,
SHA-256 `f8d5e314c6297e43d24078c5dc1f3b7205612d9a49f8d29d2ec45a2f959b9df7`).
XIP flash starts at `0x0c0a0000` (end `0x0c7cca70`); the cached flash alias
starts at `0x2c0a0000`; startup `.data` spans `[0x2007eac8, 0x20092ed4)` and
`.bss` runs to `0x200dab48`. Panel resolution is `212 x 520`, running LVGL 9.1
(`o66_cn`). The build string is `e1fe402:nx_bestbsp_ap`.

The `o66cn`, `o66nfc` and `o66tc` packages are byte-identical for this release,
so one AP identity covers all three SKUs.

## Why this is a re-derivation, not a re-base

3.1.28 and 3.1.33 are the same product line but not a relocatable layout. Of the
95 macros that carry a 3.1.28 byte witness, 56 still match the 3.1.33 image
uniquely, and their displacements are all different and non-uniform — from
`-0x520c4` to `+0x219b8`. A single delta would have silently produced wrong
callable addresses. Each value here therefore comes from its own match.

## Evidence classes

Every macro in `address-map.json` records the class that produced it and, where
the value lives in the image, a byte witness the host suite re-reads.

| Class | Count | What it proves |
| --- | --- | --- |
| `unique-body` | 68 | The whole Thumb body fingerprint (>= 8 instructions) is unique in the 3.1.33 image |
| `veneer-table` | 25 | Position in the 225-entry veneer table, which keeps its length and order |
| `caller-votes` / `caller-consensus` | 12 | Anchored source callers call exactly one target callee at >= 90 % |
| `callees` / `callees-partial` / `adjacency` | 15 | Anchored callee and neighbour consistency for short bodies |
| `callee-inverse` / `unique-callee-thunk` / `bracketed-neighbours` | 4 | Orphan callbacks pinned by their single callee or their bracketing anchors |
| `callee-set` | 2 | Distinctive callee neighbourhood after a merge/split |
| `data-ref` | 25 | The slot's data references from anchored functions vote uniquely |
| `structure-offset-verified` | 13 | Layout offsets re-derived from the 3.1.33 instruction stream |
| `verified-literal` / `capability-flag` | rest | Receipt words, paths and capability flags |

## Native roots, caches and background owners

| Identity | 3.1.33 value | 3.1.28 | Basis |
| --- | --- | --- | --- |
| Default display slot | `0x200a233c` | `0x200a2404` | data-ref 61/1 |
| LVGL global / image cache / header cache | `0x200a2328` / `0x200a2424` / `0x200a2428` | `0x200a23f0` / `0x200a24ec` / `0x200a24f0` | data-ref, cluster-relative |
| Image / image-cache / header-cache classes | `0x2c6a8af4` / `0x2c6c06ac` / `0x2c6c0684` | `0x2c6a69ac` / `0x2c6d4564` / `0x2c6d453c` | data-ref |
| POSIX driver / cache size / open slot | `0x200a24cc` / `0x200a24d0` / `0x200a24d8` | `0x200a2594` / `0x200a2598` / `0x200a25a0` | data-ref, cluster-relative |
| POSIX open callback | `0x0c2aeea9` | `0x0c2f8861` | unique-body and driver initializer |
| Draw-buffer handlers | `0x200a2400` | `0x200a24c8` | data-ref |
| Launcher root / cache | `0x200aac9c` / `0x200aacb4` | `0x200aad48` / `0x200aad5c` | data-ref |
| More-page root / cache | `0x200ab318` / `0x200ab43c` | `0x200ab370` / `0x200ab49c` | data-ref |
| Control-center root slot | `0x200a6f14` | `0x200a5e18` | data-ref |
| Notification container / list | `0x200aaca0` / `0x200ac9ac` | `0x200aad4c` / `0x200ac808` | data-ref |
| QuickApp registry / service | `0x20081748` / `0x20081750`, service `0x2c68acd8` | `0x20081418` / `0x20081420`, `0x2c681f04` | data-ref 107/1 |
| FreeType context / font manager | `0x200a2500` / `0x200a250c` | `0x200a25c8` / `0x200a25d4` | data-ref, cluster-relative |
| BES D-cache sync / invalidate | `0x0c4e0fd9` / `0x0c4e0e21` | `0x0c4e0e11` / `0x0c4e0c59` | veneer-table |

Callable pointers retain the Thumb bit. Instruction witnesses and the guard
read bytes at even addresses. The driver initializer at `0x0c2dd620` uses the
four literals at `0x0c2dd840` through `0x0c2dd84c` for offsets 12 through 24.
The host test copies those words from the AP image into the driver model and
checks both the original open callback and the three adjacent callbacks.
- The 0.3.5 package cleared bit 0 and failed driver validation (`-2008`).
- Font reload has no firmware-level harness for o66 (the unicorn font suites
  only cover .139/.155/.043/P65). A 3.1.33 device report described blank
  system fonts after a reload transaction; no module-side trace was exported,
  so the transaction is unproven on this firmware until
  `/data/offlinelog/resource-hook-startup.log` and a status query are captured.
The QuickApp service table at `0x2c68acd8` also stores a Thumb pointer at +12.

The 13 members of the LVGL/POSIX global cluster keep their exact relative
layout (`-0x14` through `+0x1d0` from the display slot). The host suite asserts
this as a block, because a single wrong slot would still look plausible alone.

In Mirage, activating Corona changes the activity dispatch slot at
`0x20081750` from `0x2c68acd8` to a RAM copy of the 34-entry table. Canopus
replaces index 13 (app classification). The adapter verifies all other entries
against the firmware table and calls the pinned package lookup at index 3.
The app record starts with two list links. The strings at +8 and +12 resolve
to `com.canopus.module.corona` and `/data/canopus/m.corona/assets/logo.bin`.

## Corona integration

Build with `sh scripts/build.sh xiaomi-band-10-3.1.33`. The build checks the
pack and generated header against the pinned AP hash, then scopes the extra
constants in `build.toml` to a temporary single-target manifest. Packaging
compares the staged ELF against the verified build copy and verifies the
package and CMI2.

3.1.33 shares the o66 adapter with 3.1.28 through `RH_TARGET_O66`, so there is
one calendar/background/cache implementation and two exact address sets. The
identity guard in `resource_hook_o66.h` reads a per-firmware table
(`resource_hook_o66_1028.h` / `resource_hook_o66_1033.h`), so a mismatched image
fails before any native cache or calendar state is touched. Automatic UI restart
remains disabled for this target.

The shared font transaction uses the 32-byte FreeType context, 24-byte face key
and 784-byte display layout; all three are re-derived here rather than inherited.
The static day/week font slots moved (`0x200a2ce4` / `0x200a2510`) because the
bundled font set changed, while the `MiSans-Medium` name string kept its table
position.

The QuickApp lookup chain (adapter, wrapper, hashmap, DJB2, bucket search and
the ROM comparison leaf) now executes against both exact AP images in
`tests/firmware_quickapp_icon.py`. Resolver failures are split: `-2106`
reports a registry busy or replaced mid-flight (retry), while `-2104` keeps
meaning a permanent argument/identity/path failure.

### Background discovery in Mirage

The LVGL display list begins at `0x200a232c` on 3.1.33. Its first word is
784 and its head at `+4` matches the default display pointer. The previous
background code read the 3.1.28 head slot `0x200a23f8`, which held the Thumb
pointer `0x0c2665f1` in Mirage. Following its supposed next link produced
`0xe62c6981`, outside display RAM. The old build reported reload success but
found no watchface and produced no blur snapshot. Mirage did not reproduce
a reset. A physical crash trace is still needed to confirm the reset cause.

Both targets now derive the head from `RH_FW_FR_DISPLAY_LIST`. With launcher
blur selected, three Manager reloads per target completed in Mirage. After
returning to the watchface, both produced a 212 × 520 RGB565 snapshot with
448-byte stride and displayed it behind the launcher. The 3.1.33 run started
without an active configuration. The 3.1.28 run restored launcher and
notification blur from disk. Only the launcher was checked visually.

The Mirage results above predate entry-triggered capture. The shared o66
adapter now observes display event 53 and captures on the first visible
frame of a configured panel. See the 3.1.28 target notes for the timing,
ownership rules and host coverage. The new path still needs device testing.

## What is still open

- Physical device: nothing has been run on hardware. The 3.1.28 emulator and
  device results do not transfer.
- The GPU/cache fault path, static-blur frame timing and battery compositing are
  unproven on this firmware.
- `RH_FW_FR_METRICS_DESTROY` and `RH_LB_VISIBLE_AREA` were placed from structural
  evidence (an orphan three-instruction body and a distinctive callee set) rather
  than a body fingerprint, because the build changed those bodies. They carry
  that reason in `address-map.json` and should be the first functions re-checked
  on hardware.
