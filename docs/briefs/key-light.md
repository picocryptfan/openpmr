# key-light: what lights the keys in the stock, and our firmware doing the same

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 48, hard (room for the checks run): about 6 for reading, 12 for the trace, 12 for code and tests, 4 for builds, the last 4 for the plan, docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 about 02:45 UTC by the coordinator. Both lanes, both repositories.

## Why

The owner, 1 Dec 2026: "Id like the keys to be lit up automatically". Our firmware never lights them: `pmr171_key_led` (KEY-LED, id 495) is stored only, its output not traced (`pmr171_lights_glue.h`). `docs/stock-firmware.md` § 3 calls SET › LED_BRIGHTNESS the key light brightness (six levels, default 5), but `settings-fork` put it on the green LED (PB9). `power-trace.md` guessed row 0 bit 3 is the key light; `panel-diag-run.md` found that bit is the speaker amp line.

## Read only

- `docs/reports/settings-fork.md`, `docs/reports/power-trace.md` (the backlight lines), `docs/stock-firmware.md` § 3 (KEY-LED, LED_BRIGHTNESS, AUTO-SLEEP), `docs/reports/expander-audit.md` § 1 (the expander helpers).
- The fork: `drivers/pmr171/pmr171_lights_glue.[ch]`, and where they're called.
- `tools/stock-ana.sh` and `tools/stockana/graph.py` headers. Case and row numbers from `stock-ana.sh cases`, never from `jt`.

## What to do

1. **Trace:** the stock's writers of the KEY-LED and LED_BRIGHTNESS settings to their outputs: an expander bit (which row, by object), a GPIO or a timer channel (which pin, the PWM's period and duty per level). When the key light goes on and off: start-up, AUTO-SLEEP, wake, a key press, TX. Confidence on each. If the code doesn't settle the output, name the candidates and a read-only SWD check that would (an `expanders` or GPIO read with the light on and with it off, the stock on the radio).
2. **Fork:** drive the key light from what item 1 settles: on from start-up at the LED_BRIGHTNESS level, off when the screen sleeps and on again at wake, KEY-LED as its switch, default on. If LED_BRIGHTNESS belongs to the keys and not to PB9, move it and say what PB9 is left with. If item 1 doesn't settle the output, change nothing here and stop after item 3.
3. **Plan** in `docs/device-runs.md`: the SWD check from item 1 if it is needed, and what the owner looks at after the next image is flashed (keys lit from start-up, each LED_BRIGHTNESS level, off and on with the screen's sleep).
4. **Report** `docs/reports/key-light.md`, at most 30 lines: each item with commits and tests, the warnings, Next. One line in `docs/findings.md`; fix `stock-firmware.md` and `settings-fork.md` where item 1 corrects them.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, the expander start-up table (`expander-rx` is changing it), the panel or UI code, other config ids. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!`, then wait on that pid in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). It runs `make -C firmware check test`, the panelsim check, the SWD tests, and `firmware-pmr171` then `firmware-pmr171-rx`, each build waiting its turn. If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `key-light` is pushed in both repositories with the checks passing (the worktrees and base commits are in the start message). Hand back at most 8 lines.
