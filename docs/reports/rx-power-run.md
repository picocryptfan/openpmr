# rx-power run on the radio, 30 Nov 2026

Image `build/flash/rx-5580785f.elf` (fork `5580785f`, passed by `rx2-review`), by the plan in `docs/device-runs.md`. The owner's OK at 17:01 UTC. Runner records are in `~/Work/pmr171-re/swd/runs/` (local only).

| Step | UTC | Result |
|---|---|---|
| 1 | 17:01-17:06 | Refused twice: target not answering, probe at 3.19 V. The owner checked the radio; at 17:05 the app matched. Sector 14 differed (the stock saved the audio session's settings), so `save-store` at 17:06, then `verify-store` matched |
| 2 | 17:07 | openocd wrote and verified the image, but the runner said "write did not land": openocd counts the write padded to the 32-byte flash word (694912 for 694892 bytes). A false refusal (C) |
| 3 | 17:07:24 | `diag` about 2 s after the reset: magic ok, the rest still zero (start-up not done) (D) |
| 4 | 17:07:58-17:08:09 | heartbeat: running, no fault record |
| 5 | 17:08:11 | `diag`: audio interrupt 1501 ticks/s; backlight level 0 (full), not blanked, PD2 output high; display type 9, ID 0x7789; power key polled, released; green LED on. RCC_RSR 0x01fe0000 (not cleared in this image) |
| 6 | 17:10-17:30 | The owner: screen black, keys unlit (expected). After AUTO-SLEEP a key press lit the backlight, so keys reach the firmware, but nothing is drawn (A). Knob, BAND, MODE and audio couldn't be checked without a screen |
| 7 | - | Skipped (no screen) |
| 8 | 17:37:51 | Power held 4-5 s: held 800, 2630, 3020 ms, then the main loop stopped and the screen went dark. PC8 is the Power key and the 3 s hold works. But SWD still answered for 60 s after the owner let go: the MCU kept running (B) |
| 9 | 17:39:30-17:40:18 | `restore-all`: stores, then app, verified; core reset and running |
| 10 | 17:40 | `verify-app` and `verify-store` match (sector 14 equals the 17:06 copy) |

## Findings

- **A. Black screen:** the backlight works but no picture reaches the panel (the ID `0x7789` in `diag` is a constant in our code, not the panel's reply: `docs/reports/rx3-review.md`, so the panel's answer is not shown). Compare our ST7789V start against the stock's (reset through expander 0 bit 5, the init sequence, SPI mode for writes, window and RAM-write commands).
- **B. Power-off:** driving PC13 low stops the main loop and darkens the screen, but the rail stayed on: SWD answered for 60 s after the release. The ST-Link does not power the MCU (the owner, 17:48 UTC: it doesn't work with the radio off), so the stock's off state, which got no SWD answer at 17:01, is the MCU without power, not a low-power mode. The probe's 3.19 V may be its own supply and proves nothing about the target. Find what else the stock does at power-off beyond PC13 low, and match it.
- **C. Runner write check:** accept openocd's count rounded up to 32 bytes, and nothing else.
- **D. Plan:** read `diag` at about 5 s, not 2 s.
- **E. Plan:** step 1 starts with the radio on and awake. When `verify-store` names only sector 14, run `save-store`, then `verify-store` again. Step 1 also begins with the owner turning the stock off with Power and on again, so the stock saves its settings to the serial EEPROM (it saves only at a normal power-off or a menu save): the 17:07 reset for the flash lost the afternoon's audio settings this way.

## Next

Job `rx-screen` (`docs/briefs/rx-screen.md`) for A to E; a review of its changes, then the same plan again with the owner.
