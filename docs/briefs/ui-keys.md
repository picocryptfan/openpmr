# ui-keys: the mockup's keys, panels and band list on the radio

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 65, hard (room for the checks run; raised from 55 at 03:55 UTC for the mic keys): about 9 for reading, 39 for code and tests, 6 for the checks, the last 6 for the plan, docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 02:42 UTC by the coordinator; check it against `docs/reports/main-view.md` before starting. Building lane, both repositories. Second of four UI jobs (`docs/briefs/main-view.md` § After). Narrowed 1 Dec 2026 03:48 UTC: the panels move to a follow-up job, so the owner gets a radio they can test sooner. Worktrees `~/Work/pmr171-wt/ui-keys` and its `uhsdr/`, branch `ui-keys`: `master` and fork `pmr171` with `main-view` merged in. `main-view-3` is still working on branch `main-view` (the drawing in `pmr171_mainview_glue.c`: encoder boxes, the meter choice, split, waterfall, spectrum labels): leave those parts alone, and merge `origin/main-view` again in both repositories just before the checks.

## Why

The owner, 1 Dec 2026, on the mockup (`docs/screen-mockup.html`): "I want it exactly as you showed me in the artifact. We will test from there". On image F (UHSDR's keys): "this ui is hard to test. You can't key frequencies or change the scroll speed or navigate menus". `main-view` draws the main screen. This job makes the radio's keys move around it as the mockup's do, so the owner can test on the radio.

## Read only

- `docs/screen-mockup.html`, its script by name: `KM` and the maps `MAIN`, `K`, `press`, `popKey`, `entryKey`, `POP` (each panel's rows, ranges and values), `drawPop`, `BAR` and `drawBar`, `labelsOn`, `setMode`, `HOMEOF`, `jump`, `setBand`, `BANDS`, `STEPS`. The key table under the screen shows the same per screen. The mockup's 600 ms hold is for a mouse; on the radio, a long press is what `firmware/keys` already fires (the stock's 1500 ms).
- `docs/reports/main-view.md` (what's drawn and where its hooks are), `docs/reports/keys.md` (Stock facts, Defaults chosen), `docs/reports/rx-config.md`, `docs/reports/cw-cat.md` (`firmware/rxpanel`: the RF, AF, DSP and CW values), `docs/reports/rx-panels.md`.
- `firmware/keys/`, `firmware/rxpanel/`. In the fork, by function: where key events reach UHSDR's UI, and the `main-view` layout code.

## What to do

The owner, 1 Dec 2026 03:54 UTC: "Make sure you reference guohetec's manual on how physical buttons operate. Short and long press, and don't forget the mic buttons". What each physical key does, short and long, follows the stock: `docs/stock-firmware.md` § 1 (the key table, the hand mic, the encoder; written from the manual's pages 5-7), and the manual itself, local only, at `~/Work/pmr171-re/vendor/PMR171Manual2_1updated2026.pdf` pages 5-7 where § 1 leaves a detail out (never quote or commit it; describe in our own words). The mockup sets what the screens look like. Where the mockup's `MAIN` gives a key a different job than the stock, the stock's wins; list each such key in the report.

0. **Mic keys:** `firmware/keys` already decodes the hand mic's two ladders (`keys_mic_decode`, `keys_mic_raw`: ADC3 input 7 on PF8, input 10 on PC0), but the fork never reads them. Read them in the fork (check first that nothing in UHSDR already uses ADC3 or those pins, and add them to the pin check's allow-list as analog inputs), and feed each mic key into the same key map as the panel key it repeats (the manual's p. 6: A, B, C, D, P1-P4, UP, DWN, `*`, `#` repeat BAND, MODE, AF, RF, BW, MENU, the arrows, TUNE and NR). The mic's PTT stays out of this receive-only image. Host test: each mic code gives its panel key's action.
1. **Key map:** every key on the main screen, short and long, as the mockup's `MAIN` does, through one table of ours keyed by screen (so `ui-apps` and `ui-modes` add theirs). A key that transmits (TUNE long, `.` long, 1-4 long) does nothing yet in this receive-only image and the key line says so; no TX call is reached. Host test of the table: each key, short and long, gives the mockup's action.
2. **Panels (only if calls remain after items 3, 4 and the checks; else the follow-up job does them):** AF, RF, BW's span panel, DSP, PA, CW, CTCSS, USB audio and offset, drawn as the mockup's `drawPop`, on the values `firmware/rxpanel` and UHSDR already hold. The knob and ◀ ▶ change a value, ▲ ▼ pick a row, MENU or the knob press closes, the panel's own key closes, any other key closes it and does its own job. A value with nothing behind it yet is drawn and marked, not faked.
3. **Band list**, **typed frequency** (digits, `.`, MENU tunes, hold MENU cancels) and **the tuning step** (the knob's step, shown underlined, changed as the mockup's `STEPS`), as the mockup; the band list from our band table, never hard-coded to the PMR-171.
4. **The key line and sleep:** the bottom line names the keys for the screen and panel shown, for 5 s after a key press, "always on" in SET. In sleep, the first key only wakes.
5. **Pictures:** the band list, the typed frequency and any panel done, the mockup's and ours side by side as in `main-view`, every difference listed.
6. **Image G:** `tools/build-uhsdr.sh firmware-pmr171-rx`, copied to `build/flash/rx-<fork short sha>-m<main short sha>-ui.elf` in the main checkout, and a plan in `docs/device-runs.md`: the owner presses through the key table on the radio, each flash with their OK in the thread.
7. **Report** `docs/reports/ui-keys.md`, at most 40 lines: each item with its commits and tests, the picture paths and differences, the warnings, the image, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, the band path, other config ids. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!`, then wait on that pid in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). It runs `make -C firmware check test`, the panelsim check, the SWD tests, and `firmware-pmr171` then `firmware-pmr171-rx`, each build waiting its turn. If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `ui-keys` is pushed in both repositories with the checks passing, and image G is in `build/flash/`. The order is items 1, 0, 3, 4, then the checks and image G, then 2 and 5 if calls remain, the report last. Hand back at most 8 lines.
