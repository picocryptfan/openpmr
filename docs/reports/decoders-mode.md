# decoders-mode: decoders come on with their mode, modes start on their usual frequency

Branch `decoders-mode` in both repositories. Main 8564ed86 (code, tests), da59a6ed (panelsim); fork be4107bc (glue), 688d9abe (enum-compare warnings fixed).

- Modes list: FT4, Olivia, NavTex, DSC, Feld Hell, APRS, SSTV and WeFax added after JS8 (20 modes; the old 12 keep their numbers and rows). Picking one sets id 523 (FT8 1, FT4 2, JS8, WSPR 7, Olivia 8) or id 540 (NavTex 1, DSC 2 on HF or 3 from 30 MHz, Hell 4, APRS 5, SSTV 6, WeFax 7) and clears the other; any other mode clears both, so the decoder stops (`uk_mode_523`, `uk_mode_dec`, `uk_mode_heard`, firmware/uikeys). FT8 now always means FT8: FT4 has its own row.
- Start frequency: one table, `um_dial_rows` in firmware/uimodes, by mode, ITU region (from the Region setting; Canada and US are ITU 2) and the span the radio is on: dial, sideband (USB for FT8, FT4, JS8, WSPR), filter about 3 kHz (FM keeps its own). Not forced: the frequency a mode is left at is kept per mode and band and wins next time (`um_dial_leave`), in RAM only (lost at power off; a default I chose). No row: stays put, key line says "No usual frequency for it here: tuned as it was". Receive only; refused while sending or tuning, as before.
- Rows "Digital decoding" (523) and "Text decoder" (540): on no model's page (`ST_M_NONE`), store ids and values kept.
- Tests that failed before: test_uimodes test_dial (40 checks: FT8 7.074, JS8 7.078, WSPR 7.0386 on 40 m, NavTex 517 kHz dial for 518 kHz, APRS by region, SSTV LSB, memory wins, WSPR rows equal `uk_wspr_dial`), test_uikeys FT4/Olivia checks. Tests changed with the spec, for review: test_settings, test_menuwalk, test_uiapps (every row shown, now every row but 523 and 540), test_uikeys (last list row is WeFax; FT8 no longer takes the last FT4 choice).
- Panelsim: `pickft8` (7.150 USB, FT8 picked: 7.074 USB, FT8 screen up) and `pickwspr60` (60 m, WSPR: stays on 5.357, says so).
- Guesses to confirm: SSTV 3.733 (ITU 1), 7.171 (ITU 2 only); JS8 17 m 18.104 and 6 m 50.318; DSC HF dials assume the decoder's 1700 Hz centre. No rows for Olivia, Feld Hell, WeFax (no one usual frequency), APRS in ITU 3, WSPR on 60 m.

- Checks on main 0d633413, fork 688d9abe: build rc=0, warnings 36 (base 36), bank 1 80,396 B free (floor 65,536); panelsim 83/83 (pickft8, pickwspr60 ok); `make -C firmware check test` rc=0, no failures. ELF: `build/flash/decoders-mode-688d9abe.elf` in the main checkout.
- Gap found: on a mode with its own screen (FT8, JS8, WSPR) the screen covers the key line, so "No usual frequency..." is not seen there (pickwspr60.png); it shows on the main view (the decoder modes). Fix: a pending message the uimodes glue shows when the screen opens.
- Owner's radio steps: 1. USB on 7.150, MODE, pick FT8: 7.074 USB, FT8 screen, decodes. 2. Tune to 7.076, MODE, USB, MODE, FT8 again: back on 7.076. 3. 20 m, JS8: 14.078. 4. MODE, NavTex: 517.000 USB (518 kHz signal), text in the decoder box; MODE, USB: the text stops. 5. 60 m, WSPR: stays on the frequency. 6. Settings, Receive: no "Digital decoding" or "Text decoder" rows. Nothing keys.

Next: the gap above, then a merge review.
