# rx-power2: the second receive-only run (30 Nov 2026, with the owner at the radio)

The plan was `docs/device-runs.md` § rx-power. The owner gave the OK ("Ready"; "Yes you can flash" for the pin fix; "Yes go" for the experiment). Records are in `~/Work/pmr171-re/swd/runs/` (local only).

## Images
- `rx-ebc3f03b.elf` (fork `ebc3f03b`, merged): rx-screen, audio-ear, power-fix, spk-clip.
- `rx-44a41d89.elf` (fork branch `spi-speed`): SPI2 pins PI1-PI3 at high speed with pull-downs, as the stock.
- `rx-a47de54f.elf` (fork branch `panel-exp`, experiment, never to be merged): as `spi-speed`, plus the panel clock at /16 (6 MHz) and inversion off after start-up.

## Steps (UTC)
- 19:37 `verify-app` and `verify-store` pass (sector 14 matches the owner's saved copy). 19:38 `rx-ebc3f03b` written and checked.
- 19:38:43 `diag`: expanders started, panel reset writes ok, panel commands flowing (last 0x2C), no SPI2 failures, mode 0, /8 on pll3_p. 19:38:44 `gpio --label ours-rx`. 19:39:12 `heartbeat`: stage 0x15, running (the 19:38:53 read fell inside start-up's wait).
- 19:39:25 `diag`: `dim_ticks` moving, backlight blanked when idle, panel commands about 100 a second.
- Owner: black screen; a key press lights the backlight with nothing drawn; keys show nothing.
- 19:43:45-19:43:52 Power held: pressed seen, held time to 3000 ms, then no answer from the probe: the rail is cut.
- 19:45:07 cold start by the owner: our image stays on after Power is released; main loop by about 20 s; reset cause a power-on.
- 19:45:55 `rx-44a41d89` written; `gpio` shows GPIOI speed and pulls now as the stock. Screen still black, backlight on by itself.
- 19:51:16 `rx-a47de54f` written; `diag` shows /16. Screen still black, backlight on.
- 19:52:36 `restore-all --write`: stores then app restored and checked in one session (its first run on the radio). 19:53 `verify-app` and `verify-store` pass.

## Findings
A. Black screen with all three images. With 6 MHz and inversion off a panel taking commands would show white over the black fill: it stays black, so the panel takes none of our commands, at 12 or 6 MHz, slow or fast pins. Ruled out: SPI2 errors, mode, rate, pin speed, the select path, the command table (`docs/reports/panel-supply.md`). The boot test lit this panel with the same start-up table (`ui_lcd_st7789.c`): the cause is in what the full image does differently.
B. Power-off works (fork `power-fix`): a 3 s hold cuts the rail.
C. Cold start works: our image holds the power on by itself.
D. The fan runs for about a second at our image's start-up; the stock only clicks its relays (owner). Ours leaves PG12 (fan, `docs/pin-map.md`) unset where the stock drives it low.
E. Pins at rest that differ (stock against ours): PI0, PI10, PI11, PG11 out high on the stock, unset in ours; PG6, PG12, PD3, PB1 out low on the stock, unset in ours; PB12 and PG7 low on the stock, high in ours; PI1-PI3 speed and pulls (fixed in `spi-speed`).
F. Not tested: speaker audio, keys and knob (nothing on the screen to judge by), the config save at power-off.

## Next
- Compare the boot test's panel path (which drew on this panel) with the full image's, step by step: clocks, pins, bus code, the expanders, other SPI2 users, anything written after the start-up. Brief `panel-boot-diff`.
- `spi-speed` goes in with the next merge (it matches the stock); `panel-exp` stays unmerged.
- The fan at start-up: drive PG12 low early, as the stock.
