# panel-diag run: the panel reset was on the wrong expander (30 Nov - 1 Dec 2026)

Plan: `docs/device-runs.md`, panel-diag. Images in `build/flash/`: `boot-924b1ba2.elf` (boot test), `rx-27113dfe-diag.elf`, `rx-1b4f5f5b-diag.elf`. Records in `~/Work/pmr171-re/swd/runs/`, 20261130T2234Z to 20261201T0114Z. Each flash had the owner's OK in the thread.

## Steps (UTC)
1. 30 Nov 22:34-22:35: eeprom-cache refused (the stock's RAM copy isn't present on this unit, so EEPROM safety rests on the build checks); verify-app and verify-store matched.
2. 22:35:14: boot test over the stock. Owner's photo: the boot test's text, lit. `gpio --label boot-lit`, `boot-lit-2`.
3. 22:37:59: `rx-27113dfe-diag`. Owner: black, backlit. diag at 22:38 and 22:42, `gpio rx-diag`, `rx-diag-2`. The re-start never ran: it waited for a high select, and UHSDR leaves the select low between bulk writes. Fixed in fork `1b4f5f5b` (finish the last bulk write first).
4. 1 Dec 00:22:26: `rx-1b4f5f5b-diag`. Owner: black throughout, also after the re-start at 18.3 s (diag 00:23:12). `gpio rx-diag2` 00:23:20. The screen went dark once: UHSDR's auto-sleep, not a power-off (heartbeat tick 142 s, no restart).
5. 00:25:43: boot test again, after our image, no power-off between. Owner: "nothing", black.
6. 00:30:29: restore-all; verify-app and verify-store matched at 00:31.
7. 01:09: verify-app and verify-store matched; 01:09:36 image D. Owner's photos: UHSDR's start-up screen, then our UI with the spectrum, waterfall and 13.91 V; the boot text drawn over it by the re-start at 18 s. `gpio rx-d` 01:10:01, diag 01:10:02-01:10:20. Owner: "no sound from speaker", the rest seems to work (untested).
8. 01:14:40: read of image D's expander and codec copies and SAI2 (`shadow-d`), read only.
9. 01:34: verify-store: sector 10 differs (image D wrote its own config there; 14 and 15 match). The flash went on regardless (the check was chained with `;`): harmless, since 10-11 are ours and restore-all rewrites 10-13, but a stop is a stop (guide rule added). 01:34:21 image E `rx-bd15abe0-mf5fd5f5.elf` with the owner's OK; main loop at 22 s; exp 0 0x4028, the stock's receive level (`shadow-e2`).

## What diag showed (`1b4f5f5b`)
- Display found (0x7789); about 73,000 commands, no SPI2 failures, last command 0x2C.
- Command counts as expected: SWRESET, SLPOUT, INVON and DISPON twice each (start-up and the re-start), then window and memory writes. Nothing odd in the byte stream.
- RDDID, RDDST and RDDPM read back as all 0x00, the line's idle level: MISO (PI2) likely isn't wired to the panel.
- The re-start (the boot test's own init and text, through the same bus calls) at 18.3 s: still black.
- Side finding: the audio start-up stage takes about 17 s, so the main loop starts about 18 s after reset, and the timed tasks wait for it. Separate job.

## What the run proved
The boot test lit the panel after the stock and stayed black after our image, with the same pins and no power-off between. So our image leaves something outside the processor that holds the panel, and only the stock's start-up clears it.

## Cause
- The stock keeps eight expander objects at 0x24000b20, 4 bytes each; every static reading numbers them 0-7 in memory order. Each object's first half-word is its bus address. SWD reads of the running stock (30 Nov, five bands) give 7-bit 0x26, 0x25, 0x22, 0x23, 0x24, 0x20, 0x21, 0x27.
- Our table put row n at 0x20 + n, so rows 0, 1, 5 and 6 went to the wrong chips.
- The stock's panel reset routine pulses bit 5 of object 0 (high, low, high, ending high). Object 0 is the chip at 0x26. Our image wrote 0x26 as row 6, all outputs low, so the panel was held in reset from our start-up on. The stock's running copy of object 0 has bit 5 high.
- The pulse and panel-fix image B's input-pin change both went to 0x20. Row 0's speaker amp line (bit 3) went there too.

## Fix
- Main `730adde` on `panel-diag`: `expander_startup` rows 0, 1, 5 and 6 at 0x26, 0x25, 0x20 and 0x21. Row 0's configuration is back to 0x00C0, so bit 5 is an output as in the stock.
- The simulated bus puts model n at row n's address; `test_rfpath` maps addresses to rows. A test pins the map.
- `make -C firmware check test` passes.
- Docs corrected: `expander-bus.md` table, `hardware-reference.md` (the address map, the reset line), and a correction note in `device-run-1.md`.

## Open before any TX image
- The TX-side masks were derived per row, so they still name the right bits. But our receive levels for them are the stock's start-up outputs, not its receive levels.
- In the stock's receive copy, on every band read, these are high: row 1 bits 2, 3 and 7; row 5 bits 10 and 14; row 6 bits 12 and 14. Ours hold them low.
- `device-run-1.md` compared by address and named the wrong rows.
- These lines need tracing before any TX image is flashed. Every image flashed so far was receive-only.

## Image D: lit
- Our UI from start-up, so the address map was the cause. Start-up screen warnings, all expected: config flash error (sectors 10-11 hold the stock's data, not UHSDR's format), no EEPROM (by design), PA bias 0 (TX compiled out), firmware change, and a boot delay for the errors, likely most of the 17 s before the main loop.
- `shadow-d`: every expander started, all at start-up outputs; exp 0 0x0028 (amp and reset high). Codec registers 0-9 acknowledged: DAC on and unmuted, speaker volume at the top, I2S 32-bit slave. SAI2 A master transmit with DMA, B synchronous receive.

## No sound: what the read shows
Against the stock's receive copy (seven tune reads, every band), bits the stock holds the same on every band that ours don't:
- Row 0 bit 14 high: low only while the stock's FM radio plays, so likely the receiver's audio route. Ours held it low: the likely cause. Fixed for image E (start-up output 0x4000).
- Row 1 bit 14; row 2 bits 11, 12 high and 13 low; row 3 bits 10, 11; row 4 bits 7, 12; row 6 bits 2, 4, 5, 7, 9, 11; row 7 bit 11. Unknown roles; not changed.
- Rows 3, 4 and 7 (the band path) stayed at start-up after tuning, so receive goes through no selected filter. Corrected 1 Dec 2026: this said `Pmr171RfPath_SetFrequency` has no caller, but it is called through `pmr171_rfpath_switch` from `RadioManagement_SetHWFiltersForFrequency`; the cause is open (`docs/briefs/expander-rx.md`).
- The board variant is read from row 6's inputs. `rx-switch.md` calls that chip "expander 6 (0x4C)"; 0x4C is row 0 under the corrected map, the chip whose bits 6-7 are inputs. Needs checking against the stock.

## Next
1. Image E: the merge (no re-start) with row 0 bit 14 high. With the owner's OK, flash it and listen.
2. A static audit: every expander reference in the docs and firmware, by object index or by address (the variant read above); the receive levels of the bits above and of the TX-side ones. Before the band path is wired to tuning and before any TX image.
3. Wire the band path to tuning after the audit.
4. UHSDR's start-up: no boot delay for the PMR-171's expected warnings; config sectors 10-11 formatted cleanly.
