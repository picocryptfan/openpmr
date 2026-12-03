# parity-ui: screen, keys, knob, start-up and saves, ours against the stock's

Job parity-ui, 3 Dec 2026, read only, on main c2395bbd and fork 4f130707 (`pmr171`). Line numbers are the fork's `mchf-eclipse/` at that commit. `make -s -C firmware check` passed on c2395bbd ("cores compile clean", 0 failures). Not covered: menus, page draws, the panel's SPI clock and the starting volume (`panel-speed`'s job).

## Ranked, worst first

| # | Item | Ours | Stock | How known | What the owner notices | Fix, size |
|---|---|---|---|---|---|---|
| 1 | On-screen notes block the main loop | `UiDriver_ShowTxProtect` (ui_driver.c ~2901) waits in `HAL_Delay(1000)`. It runs for every SWR, temperature, battery or TX-timer trip, every tuner end, every satellite stop and every refused channel save. PTT requests, the key scan and the knob are all handled in that loop | no stall seen in its notes (guess: not traced) | code, high | a 1 s freeze: taps during it are lost, the knob jumps afterwards, and a PTT release on a trip can take up to 1 s to act | show the note, then clear it from a timer in the loop: small (about 20 lines) |
| 2 | Keys, knob and the main screen's tasks run on the audio DMA clock | `ts.sysclock` (10 ms) only counts up in the audio interrupt (ui_driver.c 7578). The key scan, all four encoder reads, `Codec_RestartI2S_Retry` and the state machine (S-meter, frequency, voltage) wait for it | stock: the TIM3 tick (hardware ref.) | code, high; whether this board's I2S can stall: medium (tx-review finding 2 moved the protections off this clock for that reason) | if the audio DMA stops: no keys, no knob, no screen updates, and the codec retry that would fix it never runs. To the owner the radio looks hung | run the 10 ms block from `HAL_GetTick`, as the protections already do: small |
| 3 | Start-up hold | the start-up screen is held in `HAL_Delay`: 3 s on every normal start, 10 s after a firmware change (so after every flash), 15 s if any line shows a problem (ui_driver.c ~6440-6480) | to measure (row 5) | code, high | at least 3 s of start-up screen on every power-on that isn't needed | 0.3-0.5 s when all is well; keep the long hold only for red lines, and let any key skip it: small |
| 4 | Power-off | save, then `HAL_Delay(3000)` (ui_driver.c ~5104), plus any channel erase still waiting (a 128 KB sector, seconds) | to measure (row 5) | code, high | the radio stays lit 3 s or more after a power-off | wait until the save and erase are done, then cut: small |
| 5 | Spectrum and waterfall rate | scope: speed 5 × 50 ticks of the 1500 Hz audio interrupt = 167 ms, about 6 frames/s. Waterfall: 10 × 10 ticks = 67 ms, about 15 lines/s, half that with repeated lines (ui_spectrum.c 2083-2096, ui_driver.c 7589) | BW long › SPEED; its default rate is unknown (row 4) | code, high for ours | a spectrum that steps rather than flows | default speed 1-2 (25-50 ms) once `panel-speed`'s SPI clock is in, checked for CPU time: one line plus a measurement |
| 6 | Settings saved only at power-off | `UiConfiguration_SaveEepromValues` has two callers: the menu's save and power-down (ui_driver.c 5048, 5098) | the manual says the power-off state is saved; whether it also saves on change is unknown | code, medium (callers found by search) | a flat battery, a pulled battery or a crash loses every change since power-on | save after about 30 s with no changes, in RX only, wear checked: medium |
| 7 | Keys with a double-press action | a single press waits `KEYS_DOUBLE_MS` = 300 ms before acting (keys.h 112, keys_glue `keys_double`) for every key the main screen's map gives a double action (`uk_double_codes`) | no double press found; a short press acts on release | code, high | those keys act 0.3 s late on the main screen | 200 ms, or act at once where the double press only adds to the single one: small |
| 8 | Channel store erase in RX | when a save can't wait, a 128 KB bank-2 erase runs in the main loop in RX (chan_glue.c header): seconds; audio keeps going (interrupts run from bank 1) | to trace | code, medium; how often is a guess (about once every 1000 saves) | rare: a freeze of a few seconds, keys and knob dead, after a channel save | erase in the background, or hold a spare sector erased ahead: medium |
| 9 | Tuning speed-up | UHSDR's dynamic tune is off by default. When on, it assumes 4000 ticks/s against a 1500/s counter (ui_driver.c ~3560), so ×10 needs about 30 detents/s. The owner turns 7-17/s by hand | counts 2 per detent; any speed-up is untraced | code, high for ours; stock to trace with `stock-ana.sh callers 0x0805ea84` | long moves take many turns; the switch does nothing that can be felt | rates in detents/s from `HAL_GetTick`, on by default (×10 over about 8/s): small-medium |

## SWD reads to run (`tools/swd/run.py`, reads only, no halt)

1. Loop rate, ours: `heartbeat` twice, 10 s apart, idle in RX. Then the same with the waterfall on and an FT8 decode running. Words 2 and 3 are the loop count and its last tick, so loops/ms = Δcount/Δtick. There is no worst-gap word: adding one is a small fix and the only way to read the worst pause.
2. Key timing: ours, `symbol --sym pmr171_keylog` after one tap and one MENU hold (`timing` holds held ms and ms since the last event). Stock: `watch --set keys` holding MENU, timing bit 10 to the long action.
3. Knob: `watch --set encoder` on both, a fast spin of 10 detents. Ours also reads the encoder count's symbol in pmr171_keys_glue.c, to check that steps = detents.
4. Spectrum rate: no frame counter on either firmware. Use a 60 frames/s phone video of the spectrum, both firmwares, counting frame changes over 5 s.
5. Start-up and power-off: SWD can't attach at power-on, so time both firmwares with a phone video, from the power key to the first screen, to the main screen and to receive audio, and from power-off to dark. Ours by stage: the heartbeat keeps only the current stage, so stage times need a tick word per stage (small).

## As good as the stock or better (checked in code)

- Debounce 20 ms against the stock's 200; long press 1500 ms, the same as the stock's 1500 ticks; up and down repeat every 200 ms while held (keys.c 4).
- Encoder: a full-state decoder on a 1 kHz SysTick poll. A state lasts 2.5 ms or more even at 10 ms a detent, so no steps are lost at hand speeds, and bounce cancels. The stock counts single A edges.
- Defaults the same as the stock's: FM squelch 12, key beep loudness 10, brightest backlight (level 0 = the stock's 5), auto-sleep off. RF gain is 54 against the stock's 40, the owner's choice by ear.
- Not compared (stock values unknown or ours unread): fresh-store mode and band, step (index 3), AGC (WDSP index 2 against the stock's III), power (medium), S-meter and frequency display rates (a state machine step every 10 ms, S-meter at most every 40 ms).

## Docs made out of date

- `docs/hardware-reference.md`, Encoder: "Ours (job encoder): ... at each A edge `firmware/keys` counts it" contradicts the 1 kHz poll described earlier in the same paragraph. The poll is what the code does.
