# exp4-setting: report

Running record. Brief: `docs/briefs/exp4-setting.md`. Stock image read with `tools/stock-ana.sh` on the SWD backup; addresses only, no bytes.

## Item 1: the setting at `+0x1f` (state struct `0x2405d3a0`, so the byte is `0x2405d3bf`)
- Two values, 0 and 1, shown as "A" and "B". High: the stepping site `0x08056be4` calls the wrap step `0x0804e194(value, dir, 0, 1)`, stores the byte, calls the expander 4 step with it, then the redraw `0x0804bec4`, which prints "A" when the byte is 0 and "B" otherwise (and moves a toggle marker: 100 for A, 0 for B).
- Where it is stepped: item 4 of a five-item panel turned by a knob (`0x08056aec`, a +1/-1 direction, a `tbb` on `+0xb5` 0-4, locked while `+0xaf` is set). The other items: 0, a level `+0x1d` sent to a staged gain routine `0x0806bba4`; 1, a value -20 to 60 in steps of 5 (`0x24003f84`); 2, `+0x23a`, 0-20; 3, `+0x00`, OFF and I-V. High for the layout, the panel's on-screen title not found.
- A/B also sets item 0's range: 0-100 in steps of 2 with A, 0-48 in steps of 1 with B (`0x08056b4c`). High.
- Pins per value (bk4819 trace of `0x0806bc70`): A (0): pins 15, 7, 8 = 0, 1, 0. B (1): 1, 0, 1. The two sides are complementary, as for an RF switch with two control lines. High for the pins.
- What A and B select (antenna port, RF path, attenuator) is not known: no string beyond "A" and "B". Low; a guess: two RF paths or ports, B with the lower level range.
- Writers of the byte (byte scan for `strb`/`strb.w` at `#0x1f` near the struct's literal, each read in context): the knob step above; the start-up restore `0x0804e182` from the saved settings (`0x30000f54 + 0x89`); the load of the five panel items from a stored record (`0x08055438`, record bytes `+0x64`-`+0x68`, A/B at `+0x68`); a copy from a channel-like record `0x0804a9b6` (`+0x21`); a reset to 0 with other settings `0x08054840`; and the command parser `0x08057b28` case at `0x08057ee0`, which sets it from a frame byte (`+0x51a`, part of a frame buffer `+0x518`-`+0x51b`) and calls the expander 4 step. Medium: the scan is heuristic.
- TX: no writer is in the TX path; the tune `0x08046fd4` passes the byte unchanged at both its sites. So the stock does not change pins 15, 7, 8 for TX; they follow A/B only. Medium: the PTT handler is still not identified.
- Our image (15 and 8 low, 7 high) matches A. Pins 15 and 8 stay refused, pin 7 stays high (brief).

## Item 2: touch and keypad reads (fork)
- `UiLcdHy28_TouchscreenDetectPress` (PG4): could not act, since `mchf_touchscreen.present` is false on `PMR171_BOARD`; a PG4 level change did nothing. High.
- But the touch code could run: `UiLcdHy28_TouchscreenHasProcessableCoordinates` (key test screen, touch calibration, cross check) calls `UiLcdHy28_TouchscreenReadCoordinates` without checking `present`; from state NONE it goes to WAIT, and the next call runs `UiLcdHy28_TouchscreenReadData`: the SPI2 prescaler set and a 7-byte XPT2046 exchange on SPI2 (the BK4819 and flash bus), select compiled out already. High.
- Fix (fork `d05e49c3`): both functions' bodies compiled out under `PMR171_BOARD`; callers see no coordinates (state stays NONE). The PG4 reads go with it.
- `Keypad_Scan` PG9, PB2: the glue's own direct keys (`km_direct` in `pmr171_keys_glue.c`, inlined by LTO): PB2 code 3, PG9 code 10, as `docs/reports/keys.md` found on the board. UHSDR's own table loop is never reached (early return). No change. High.

## Item 3: `km_read` case 5 (PE4)
- Cause: `tools/pinmap/pinmap.py` marked a TBB table's bytes as data with `n * sz + 1`, one halfword too many for an even count, so the code right after `km_read`'s 6-byte table (case 5, `ldr [GPIOE,#0x10]; ubfx #4`) was taken for data. Fix: round up to whole halfwords (`9fc2662`).
- Check: `tools/pinmap/check.py` gains `("km_read", "PE4")` (names compared without the `.lto_priv` suffix). Before the fix: `3/4 cases: FAIL` (PE4 not read); after: `4/4: pass`.

## Item 4: docs (`bdce605`)
- `docs/hardware-reference.md`: the expander 4 step's pins 15, 7, 8 follow the A/B setting, not transmit (two places); a new bullet for the setting and its SWD read (live byte `0x2405d3bf`, saved copy `0x30000fdd`). `docs/pin-map.md` already said pins 8 and 15 never move: no change. Neither doc gives PG4 to the BK4819 bus check: nothing to rename.

## Checks
- `tools/pinmap/check.py` on `9fc2662`: 84/85 OVI40 pins (98.8 %), pass; IDR reads 4/4, pass (3/4 FAIL before the fix).
- Not finished (call budget): builds, `make -C firmware check test` and panelsim. They run detached as pid 2035901 (`/tmp/exp4-setting-job/builds.sh`, log `/tmp/exp4-setting-job/builds1.log`), on the code of `6a94296` and fork `exp4-setting` head; the build guard was waiting on machine load when this was written.

## Next
Read the end of `/tmp/exp4-setting-job/builds1.log` (lines `exit <target> <code>`, the make and panelsim lines, `ALLDONE`) and compare with the expected counts: bootloader 5, firmware 40, firmware-pmr171 37 with layout, EEPROM and full pins ok, boot 4, negtest 37 failing its pin check on 5 problems. The pinmap TBB fix can add reads or writes the full pin check sees; any new problem there is a finding. If the log is gone, run the four `tools/build-uhsdr.sh` targets, then the host checks.
