# expander-bus: the PH7/PH8 soft I2C bus and the eight expanders, with EEPROM writes impossible at the bus

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 02:52 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 8 and 10 (`docs/roadmap.md`), groundwork for 0.2 (receive).

## Why

The RF paths, the panel's reset, some key inputs and the TX keying all sit on eight 16-bit expanders on a bit-banged I2C bus (PH7 and PH8), the same bus as the EEPROM that holds the unit's calibration (0xA8). Since full-pins our image doesn't touch that bus at all, and receive can't work without it. This job adds the bus and the expander driver, puts every expander in the state the stock sets at start-up with every TX-side bit at its receive level, and makes an EEPROM write impossible at the bus itself, below the config store's guard.

## Read only

- `docs/hardware-reference.md`: search "expander" (the panel reset, the input bits, the chip table, the low-pass and band-pass lines); don't read it whole.
- `docs/reports/rf-switch.md` § Expander bits and § TX/RX sequence; `docs/reports/board-io.md` § Keys, encoder, power button; `docs/reports/eeprom-guard.md` § The EEPROM; `docs/reports/full-pins.md` (the allow-list and the PH7/PH8 rule).
- `tools/boardchips/boardchips.py` header (how the stock's bus routines were found); `firmware/Makefile` and `firmware/txpolicy/` for the module style; `firmware/test/`.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_full_pins.h`, `pmr171_txpolicy_glue.c` (how a `firmware/` module is wired in), `mchf-eclipse/Makefile:208-240`.
- Stock image: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`.

## What the code does now

- `tools/check-pmr171-pins.py --full` refuses PH7 and PH8 anywhere in the full image; the full image touches 18 allow-listed pins. I2C has no pins, so UHSDR's oscillator and codec probes time out at start-up.
- The config store's EEPROM writers are compiled out under `PMR171_BOARD`; `tools/check-pmr171-eeprom.sh` proves it.

## What to change

Worktree `~/Work/pmr171-wt/expander-bus`, branch `expander-bus` here, the fork at its `uhsdr/` on branch `expander-bus` from `origin/pmr171` (the coordinator makes both and sets the commit identity).

1. From the stock image: the bus's timing and protocol (clock rate, stretching, repeated start, ACK and error handling), and the start-up: per expander, the order and the values written to the output, polarity and direction registers, and which bits are TX-side (from the TX/RX sequence). Evidence and confidence per fact; "unknown" is an answer.
2. `firmware/softi2c/`: portable C11 bit-banged I2C master over pin hooks the caller supplies (drive SCL, drive or release SDA, read SDA, delay). Its API has two calls, write and write-then-read with a repeated start. For the 24xx address range (7-bit 0x50-0x57) write is always refused, and write-then-read is allowed with at most two address bytes; nothing else can reach that range.
3. `firmware/expander/`: a PCA9555-class driver over `softi2c` with shadow registers; the stock's start-up as a data table; a TX-side mask per expander, so the setter refuses to move a TX-side bit off its receive level (TX keying adds its own path later).
4. Host tests in `firmware/test/`: a simulated bus with eight expanders and a 24xx EEPROM model that fails the test on any write cycle. Show that start-up writes match the table, TX-side bits are refused, and no sequence of API calls (a fuzz run included) puts a write cycle on the EEPROM. Wire them into `make -C firmware check test`.
5. Fork, under `PMR171_BOARD`: PH7/PH8 hooks (open-drain), the modules linked as `txpolicy` is, and the expander start-up run early in start-up, with the panel reset through expander 0 bit 5 as the stock does it. The full-image pin check allows PH7/PH8 only in the hook functions; the EEPROM check also confirms the `softi2c` refusal is in the image. Upstream targets unchanged.
6. Results in `docs/hardware-reference.md` (the expander start-up, in our own words) and `docs/pin-map.md` (PH7/PH8).

## Leave alone

No device, no `openocd`, no flashing. TX keying: no API moves a TX-side bit. Band and filter switching for receive: the next job. Key reading (roadmap 8), the accelerometer (don't address it unless the stock's start-up does), the oscillator and codec probes. `pmr171/`, `tools/panelsim/` (it must still pass). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`, the new tests included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 39 warnings; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes (11 pins). Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin expander-bus` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/expander-bus.md` (at most 80 lines): commits in both repositories, the bus protocol and start-up table with confidence, how EEPROM writes are made impossible and how the tests prove it, the TX-side mask, what an SWD read would settle, Next.

## After

The coordinator merges `expander-bus`, then receive band and filter switching on the expanders (roadmap 10).
