# cat-spectrum: CAT 0x39 answers with a spectrum frame, as the stock does

Agent: pmr171-dev, Opus high. Call budget 50, hard: about 12 for `firmware/cat` and its tests, 6 for the host parser, 8 for the glue's spectrum source, 6 for 0x44, 4 for the span, the last 14 for the builds, the checks and the report. Written 29 Nov 2026 18:27 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 17 and 33 (`docs/roadmap.md`), `docs/reports/spectrum-trace.md` § 3.

## Why

The stock PC software polls the spectrum: each 0x39 request gets one frame holding the 512-point display spectrum, each value rounded to a byte, 520 bytes on USB and 84 (80 picked points) on the Bluetooth port, with no on/off or rate byte (`docs/reports/spectrum-trace.md`, high). Ours calls `spectrum_enable(true)` and sends nothing, and our parser expects frames the stock never sends. Until 0x39 answers, the stock software shows no spectrum.

## Read only

- `docs/reports/spectrum-trace.md` § 3 (the frame layouts, the source array, the port byte); `docs/reports/start-trace.md` (0x44's fields); `docs/reports/hamlib-check.md` (what Hamlib and PanCAT expect of 0x39 and 0x44); `docs/reports/cat-fix.md` (the reply interface, `enum cat_iface`), and the last report of whichever of serial-glue, rx-config and cw-cat merged before you (what they changed in `firmware/cat` and the glue).
- `firmware/cat/` (`cat_dispatch.[ch]` by function, `cat_proto.h`) and its tests; `pmr171/` (search "0x39", "7E": the host parser spectrum-trace calls mismatched).
- Fork, branch `pmr171`: `mchf-eclipse/drivers/pmr171/pmr171_cat_glue.[ch]`; UHSDR's spectrum code (`UiSpectrum_CalculateDisplay`, `FFT_AVGData`, the display values it makes from them), open by function.

## What to change

Worktree `~/Work/pmr171-wt/cat-spectrum`, branch `cat-spectrum` here, the fork at its `uhsdr/` on branch `cat-spectrum` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/cat`: replace `spectrum_enable` with a callback that fills 512 bytes, and answer each 0x39 with the stock's frame for the interface it came in on: the USB layout (four A5, length 0, 0x39, 512 bytes, two trailing bytes) on USB and RS-232. The stock leaves the two trailing bytes stale; ours puts a CRC16-CCITT-FALSE there, high byte first, over the 514 bytes from the length byte to the last point (not the four A5), as DJ0MZ's PanCAT web app checks it (`docs/reports/hamlib-check.md`: PanCAT turns its spectrum check on once one frame passes and off after six bad ones, which is how it copes with the stock), the 84-byte layout (four 7E, 80 points picked as the stock picks them) on Bluetooth. No reply while the callback is unset or the radio is transmitting, if the stock's handler says so (check). Bring the spectrum note in `cat_proto.h` up to date (hamlib-check found it out of date). Host tests: each layout byte for byte from a known ramp, the picking at both ends, no reply without a callback.
2. `pmr171/`: the host parser reads both layouts; its tests from the same ramp.
3. Fork glue: fill the 512 bytes from UHSDR's own display spectrum (the averaged FFT the scope draws from), rounded to bytes on the same scale the stock uses, as far as spectrum-trace found it; where the scale is unknown, say which you chose and why. Never block the main loop: copy the current frame, don't wait for a new one.
4. `firmware/cat`, 0x44: the 26-byte channel summary from `firmware/channel`, in the layout start-trace found (`docs/reports/start-trace.md`, medium): the channel number, then the fields it names (RX and TX frequency, mode) at their offsets, zeros in every byte it couldn't name. Host test: the layout from a known channel, a number past 999 clamped.
5. Spectrum span: PanCAT's author found (firmware 3.7.2) that the radio applies the manual's span codes in reverse order, and that the 48 kHz span shows a 12 kHz offset and a DC spike. Ours keeps the stock's code order (the stock PC software and PanCAT expect it; say in the report which command sets it and what `hamlib-check` found), and its 48 kHz span is centred with no offset, an improvement; host test: each span code gives the stock's span.
6. Interfaces without a driver yet (Bluetooth): the layout is in `firmware/cat` and tested on the host; nothing in the fork.

## Leave alone

No device, no `openocd`, no flashing. `firmware/txpolicy/` and every TX-side bit. 0x04 (ours has no broadcast FM app yet: stays silent, as the stock is with RADIO off). The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin cat-spectrum` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/cat-spectrum.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/cat-spectrum.md` (at most 50 lines): commits in both repositories, each item with its tests, the scale chosen, the warnings, what a device run would confirm (the stock PC software draws a spectrum over USB-C that moves with the band), Next.

## After

The coordinator merges `cat-spectrum` (fork first), then the next item in `STATUS.md` § Pick up here.
