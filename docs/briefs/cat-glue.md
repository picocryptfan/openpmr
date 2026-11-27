# cat-glue: the PMR-171 CAT and channel modules inside the UHSDR fork (handoff step 2)

Agent: worker (pmr171-dev), Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 27 Nov 2026 17:58 UTC by the coordinator. Owner's decisions: `OPEN-FIRMWARE-HANDOFF.md` and `CLAUDE.md`.

## Why

The radio's own CAT protocol (A5 frames, USB/BT/RS-232/TCP) and its 1000-channel memory are what host software and the `pmr171/` library speak. Upstream UHSDR only has an FT-817 CAT emulation. Before: `docs/reports/2026-11-27-uhsdr-h7-baseline.md`.

## Read only

- `firmware/cat/cat_dispatch.h` (whole), `firmware/cat/cat_proto.h:70-105`, `firmware/channel/channel_manager.h`, `firmware/Makefile`.
- `uhsdr/mchf-eclipse/drivers/usb/app/usbd_cdc_if.c:300-320`, `drivers/cat/cat_driver.c:120-160` and `:1326` onward, `drivers/ui/radio_management.h`, `files.mak` around line 95, `Makefile:23-60`.
- Search UHSDR for anything else by symbol name; don't read whole files.

## What the code does now

- `uhsdr/` is its own git repository, branch `pmr171` at upstream `dcbebe5f`, clean. Gitignored by this repo.
- USB CDC receive (`usbd_cdc_if.c:306`) feeds each byte to `CatDriver_InterfaceBufferAddData` (`cat_driver.c:126`); the main loop runs `CatDriver_HandleProtocol` (`ui_driver.c:7365`), the FT-817 emulation.
- Radio control: `RadioManagement_ChangeFrequency` (`radio_management.c:675`), `_SetDemodMode` (`:1227`), `_Request_TxOn`/`_TxOff` (`:1394`, `:1403`), `_SetPowerLevel` (`:462`).
- Our modules: `struct cat_radio_ops` (16 hooks, `cat_dispatch.h:24`), `cat_ctx_init`/`cat_rx`/`cat_push_status` (`:54-63`), `chan_init(const struct chan_backend *)` (`channel_manager.h:66`). `make -C firmware check test` passes.
- `tools/build-uhsdr.sh` builds upstream H7 clean (bootloader 5 warnings, firmware 40).

## What to change

In `uhsdr/` on branch `pmr171` (commit there); the script change and the report in this repo on branch `bringup-h7`.

1. A build flag `-DPMR171_CAT`. Off: the build is upstream's (same sources, same warning counts). On: the fork's Makefile compiles `firmware/cat/*.c` and `firmware/channel/*.c` from this repo through a variable (`PMR171_FW ?= ../../firmware`), no copies.
2. `drivers/pmr171/pmr171_cat_glue.{c,h}` in the fork: a `cat_radio_ops` built on `RadioManagement_*` and `ts`; CDC receive feeds `cat_rx(..., CAT_IF_USB, ...)` from the main loop (not from the USB interrupt), replies go out over CDC. FT-817 path compiled out when the flag is on.
3. Channel manager: RAM-backed `chan_backend` for now, with a `TODO(flash)` at the hook. The stock flash layout is unknown; don't invent one.
4. Hooks with no UHSDR equivalent (DMR, GPS, Bluetooth, model identity) answer the way the dispatcher does for an unsupported command; list them in the report.
5. `tools/build-uhsdr.sh firmware-pmr171`: the firmware build with `-DPMR171_CAT` added.

## Leave alone

- TX gating: PTT goes through `RadioManagement_Request_TxOn` unchanged. Don't touch `CONFIG_TX_OUT_ENABLE`, `CONFIG_TX_DISABLE`, the PA limits or any band check: that's step 4, waiting on the owner.
- Linker scripts, the bootloader, pin maps (next job). No device: nothing goes near the radio or `openocd`.
- `firmware/cat` and `firmware/channel` sources: change them only for a real build error on ARM, and say why.

## Checks

- `tools/build-uhsdr.sh both` (upstream unchanged: same warning counts) and `tools/build-uhsdr.sh firmware-pmr171` (no new errors; list new warnings from our files), `make -C firmware check test`.
- Commit in small steps, plain one-line messages, no trailers, as `trashphyer <trashphyer@pm.me>` (`git config` in `uhsdr/` is set). No remote: don't push.

## Done when

- All three checks pass on the final commits; the fork with the flag on links and its image size is in the report.
- Report at `docs/reports/cat-glue.md` (at most 80 lines): commits in both repositories, the hook-by-hook mapping table, what's stubbed, new warnings, Next.

## After

The coordinator reviews, merges `bringup-h7` into `master` and writes the board support brief.
