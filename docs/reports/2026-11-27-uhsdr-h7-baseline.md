# UHSDR H7 baseline build (handoff step 1)

27 Nov 2026, coordinator session. Result: upstream UHSDR builds clean for the OVI40 H7 target on this machine. Nothing flashed, no device touched.

## Fork point

- Upstream `https://github.com/df8oe/UHSDR`, default branch `active-devel`, tip `dcbebe5f` (6 Nov 2021, "releasing new daily build of firmware version 2.12.2"). `mchf-eclipse/src/uhsdr_version.h` says 2.12.2, the version the stock firmware reports. Upstream has had no commits since, so the tip is the fork point.
- Checked out at `uhsdr/` (partial clone, `--filter=blob:none`), new local branch `pmr171` at `dcbebe5f`, no own commits yet.

## Build

- Toolchain: `arm-none-eabi-gcc` 16.2.0 (Arch), GNU Make 4.4.1. No patches needed.
- Flags from upstream CI (`uhsdr/.travis.yml:39,41`): `BUILDFOR=H7 TRX_ID=i40h7 TRX_NAME=OVI40H7`; bootloader `CONFIGFLAGS=-DUI_BRD_OVI40`; firmware `CONFIGFLAGS="-DUI_BRD_OVI40 -DRF_BRD_MCHF -DRF_BRD_OVI40"`.
- Bootloader and firmware must be built in separate runs with a clean between: one `make firmware bootloader` run shares objects across the two CFLAGS sets and fails to link. `tools/build-uhsdr.sh` does it right.
- Without `RF_BRD_MCHF` the firmware fails to link (`mchf_pa` is only defined for the mcHF and Lapwing RF boards, `drivers/ui/radio_management.c:287-310`).

| image | text | data | bss | time | warnings | reset vector |
|---|---|---|---|---|---|---|
| `bl-i40h7` | 37,008 | 124 | 40,980 | 9 s | 5 | `0x080002d9` |
| `fw-i40h7` | 560,132 | 3,224 | 106,552 | 34 s | 40 | `0x080602d9` |

## Flash layout: upstream vs. stock

- Upstream H7: bootloader at `0x08000000` (128 KB, `linker/arm-gcc-link-bootloader_h7.ld:6`), app at `0x08060000` (`linker/arm-gcc-link_h7.ld:5`).
- Stock radio (vector tables read from the SWD backup): bootloader reset handler `0x0800d479`, app vector table at `0x08020000` with reset handler `0x080303e9`, initial stack `0x2407fff8` in both (same as upstream).
- So Guohetec ships its own bootloader and moved the app to `0x08020000`. Our firmware must link at `0x08020000` to boot behind the stock bootloader, which keeps the USB-stick update path and makes the stock image a one-step restore. Flashing upstream's bootloader would replace that path: don't, until ours is proven.

## TX gating in upstream UHSDR (for handoff step 4)

- Upstream has its own out-of-band gate: menu items `CONFIG_TX_OUT_ENABLE` ("TX on Out-Of-Band Freq.", low power only, off by default) and `CONFIG_TX_DISABLE` (`drivers/ui/menu/ui_menu_structure.c:120-121`).
- The PA table also bounds TX: `mchf_pa` `min_freq`/`max_freq` (1.8 to 32 MHz for the mcHF PA).
- Step 4 has to replace both with a table of what the PMR-171's own filters and PA cover, not just delete the region check.

## Next

- Step 2: CAT and channel modules into the fork (`docs/briefs/cat-glue.md`).
- Then the board support job: relink at `0x08020000`, pin map, display, RF control.
