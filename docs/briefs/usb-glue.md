# usb-glue: our USB-C device looks like the stock's to the PC

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 10 for the ids and strings, 15 for the receive split, 10 for the USB/SDR setting, 3 for the doc, the last 17 for the builds, the checks and the report. Written 29 Nov 2026 17:31 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 17 and 18 (`docs/roadmap.md`), from `docs/reports/usb-trace.md` § Changes our device needs.

## Why

The goal says the stock PC software works unchanged over USB-C. usb-trace found the stock's device is UHSDR's own composite (CDC-ACM and UAC1, same core, pins, layout and formats) with its own ids and strings, a receive path that sorts each packet by its first two bytes, and a USB/SDR setting for what the radio sends the PC. Ours has UHSDR's ids and strings, and the PMR-171 CAT glue (`PMR171_CAT`) replaces UHSDR's FT-817 CAT driver outright, so hamlib and other FT-817 software lose their path. The stock keeps both: A5 A5 packets to its own CAT, the rest to UHSDR's.

## Read only

- `docs/reports/usb-trace.md` (all of it, 60 lines), `docs/reports/cat-glue.md` § How it fits.
- Fork, branch `pmr171`: `mchf-eclipse/drivers/usb/app/usbd_desc.c`, `usbd_cdc_if.c` (`CDC_Receive_FS`), `mchf-eclipse/drivers/pmr171/pmr171_cat_glue.[ch]`, `mchf-eclipse/drivers/cat/cat_driver.[ch]`, the `PMR171_CAT` block in `mchf-eclipse/Makefile`; for item 3, `ts.stream_tx_audio` and where the audio driver fills the USB ring (open by function). How the tune limits get the model id and board variant (`firmware/rfpath/rfp_tune.h`, its caller in the fork).

## What to change

Worktree `~/Work/pmr171-wt/usb-glue`, branch `usb-glue` here, the fork at its `uhsdr/` on branch `usb-glue` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD` (or `PMR171_CAT` where the glue already is); the plain `firmware` build stays as upstream.

1. Ids and strings from a table keyed by the model id and board variant, as the tune limits are: VID, PID, manufacturer, product and interface strings, the PMR-171 row from usb-trace's table. The Q900 and TBR-119 strings are unknown: their rows use the PMR-171 values, marked unknown in the code and the report.
2. CDC receive split as the stock does: a packet starting A5 A5 goes to `firmware/cat` through the glue; every other packet goes to UHSDR's FT-817 driver, built back in beside the glue (the symbol clash resolved in the glue, no upstream file renamed). A PMR-171 frame split across packets keeps going to `firmware/cat` until it ends or its parser drops it; say in the code that this is better than the stock. Replies from both go out the same CDC endpoint. The `--` path stays untraced: such packets go to the FT-817 driver, and the report says so.
3. The USB/SDR setting: the radio-to-PC stream carries receive audio (USB, the default) or I/Q (SDR), independent of the TX audio source. Use UHSDR's own stream code; if its I/Q choice is tied to the TX audio source, untie it under `PMR171_BOARD`. Saved as a new config value id at the end of the list (no existing id or default changes), and a menu entry in UHSDR's menu where audio settings live. Report where the stock puts it (RF long press) and what our panel UI would need.
4. `docs/hardware-reference.md` USB lines: usb-trace's facts in our own words (OTG_FS on PA11/PA12, composite CDC-ACM and UAC1, 48 kHz 16-bit stereo each way, the host on OTG_HS PB14/PB15).

## Leave alone

No device, no `openocd`, no flashing. `firmware/cat` (cat-fix changes it next; call its existing entry points only), `firmware/txpolicy/`, every TX-side bit: PTT over virtual RTS stays UHSDR's and goes through the TX policy check as now. The config store code (store-h7 just changed it), sectors 0, 14 and 15 and the serial EEPROM. `pmr171/`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`; `tools/pinmap/check.py`; `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 37 warnings plus any the FT-817 driver brings back, each one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4 and links no USB device or flash writer it didn't before. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back.
- A host check of item 1's table (each model and variant gives a row; an unknown model gives the PMR-171 row) if it fits under `make -C firmware test` without touching `firmware/cat`; otherwise say why not.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin usb-glue` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/usb-glue.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/usb-glue.md` (at most 50 lines): commits in both repositories, each item with its evidence, the warnings, what a device run would confirm (`lsusb -v` ids and strings; the stock PC software finds the port; hamlib's FT-817 model answers; SDR mode carries I/Q), Next.

## After

The coordinator merges `usb-glue` (fork first), then the next item in `STATUS.md` § Pick up here.
