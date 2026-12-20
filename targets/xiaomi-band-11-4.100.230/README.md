# Xiaomi Band 11 4.100.230 (q66ys)

This build targets `vela_ap.bin` from `miwear.watch.q66ys_v4.100.230_full_8935222e.bin`.
The AP is 12,300,996 bytes with SHA256 `44388c5afac1381767abd2c5e72605cb78b3697d9a812233d8f89369953c5f7c`.
The tested Canopus target pack is revision 2. A working Supervisor for this exact firmware is required.
Physical device **NOT_PROBED**. The module package does not install the Supervisor.

## Reproduce

Run from the module repository with the matching Canopus checkout, ARM clang and ld.lld.
The firmware tests require Unicorn, Capstone and pyelftools in `FIRMWARE_PYTHON`.

```sh
mkdir -p build/firmware-analysis
unzip -p ../../mifw/miwear.watch.q66ys_v4.100.230_full_8935222e.bin vela_ap.bin \
  > build/firmware-analysis/vela_ap_4.100.230.bin
python3 tests/test_target_230.py
FIRMWARE_PYTHON=python3 python3 scripts/build-delivery.py dist/0.3.10-band11-230 \
  --target xiaomi-band-11-4.100.230 --firmware-tests
```

For an ELF only, run `sh scripts/build.sh xiaomi-band-11-4.100.230`.
The script checks both framework identities and applies `build.toml` to this AP only.

## Mirage verification

The production Corona 0.3.10 package, SHA256
`c4c9082aaa99fc521463b0f4cbecf20ebdbcf55acf7e22898798775e26dafcd7`,
was installed through the AstroBox bridge on a fresh q66 device using the exact AP.
The .230 Supervisor came from Canopus commit `36fb567f`. No test hooks or manual
module resource extraction were used. A single synthetic theme in the module data
directory provided one calendar image mapping. Visual review confirmed one loaded
rule, theme details, a successful reload response and return to the active state.
This checks rule loading and the reload transaction. It does not verify the rendered
calendar pixels or a change of theme during reload.

For a separate fresh install, extract the OTA into a directory named after the
container without the `.bin` extension. Use dedicated Mirage directories.

```sh
python3 scripts/test-manager-emulator.py 230 \
  --library build/mirage-230/library --work build/mirage-230/empty-check \
  --firmware-source build/mirage-230/miwear.watch.q66ys_v4.100.230_full_8935222e \
  --installer-dir ../Canopus-Private/dist/installer-xiaomi-band-11-4.100.230/face \
  --package dist/0.3.10-band11-230/corona-0.3.10.canopus \
  --scenario tests/fixtures/manager-emulator/230-empty.json
```

The Chinese system divider is a plain status row. The home comparison covers the
status card and checks the reload button separately because the two action subtitles
scroll horizontally. Physical display, GPU/cache behavior and font switching remain
unverified.

## Address evidence

`address-map.json` records compiled constants and AP byte samples. Subtract `0x0c0c0000`
for XIP or `0x2c0c0000` for cached flash to obtain file offsets. `addresses` maps the
.177 calendar test harness to .230. The adapter uses the .230 header values directly.
Framework identities come from the matching pack's `symbols/` and `evidence/fw-match/`.
For module globals, matching .179 and .230 function bodies provide references at the
same instruction offsets. Counts record matching references to the selected address.

- LVGL initialization at `0x0c3a955c` loads `0x200bd0b8`. Display, image cache and header
  cache slots are at +24, +296 and +300. The POSIX driver receives `/`, cache size 4096
  and the open callback `0x0c3a6159` at +464, +468 and +476. The decoder at `0x0c39c110`
  passes `0x200bd1b8` as the draw buffer handler table to `0x0c3812b4`.
- The pack lists `background_visible_area` as a candidate. The .230 body at `0x0c383eec`
  matches the full 222-byte .155 implementation except for two BLs at +40 and +128.
  Both call `0x0c909124` in place of `0x0c9097b4`, with identical 10-byte null-checked
  getters at object +44. `tests/test_target_230.py` verifies both calls and the reference
  body digest. The exact build profile includes only `0x0c383eed` for this Thumb call.
  The framework pack, approval and device evidence remain unchanged.
- Font cache callbacks use the pack's FreeType records including the metrics destructor
  `0x0c39fd95`. Font destruction at `0x0c49258c` checks the fallback `0x2ca13fe8`.
  The calendar generator occupies `[0x0c547938, 0x0c547ad6)` and uses the day and
  weekday style handles `0x200c45fc` and `0x200c5b08`.
- Startup copies DATA from `0x2cc4b074` to `[0x2007dcc8, 0x200addac)`. The service slot
  `0x20084e74` loads `0x2ca3cb54` from `0x2cc52220`. Slot 3 calls `0x0c6a0fea`, whose
  package lookup uses registry `0x20084e6c`. App install `0x0c6aac98` copies the package
  and icon fields at +12 and +16. The registry returns the 80-byte app record.

The LVGL suite executes the display list and POSIX driver setup instructions and calls
the complete visibility function on a synthetic display, checking clipping, hidden objects,
hidden ancestors and screen membership. The file-open test runs the original path formatter
with modeled ROM memcpy and VFS open, including descriptor zero. The original font resolver
walks a synthetic two-family list using the real family strings and a modeled ROM comparison.
The calendar suite runs the stock generator with modeled UI, clock, files and GPU.
The QuickApp suite executes package lookup, hashing, bucket traversal and record retrieval
on a synthetic registry with a modeled ROM string comparison. These suites do not exercise
installation, the full Manager UI, GPU behavior or on-device font reload.
