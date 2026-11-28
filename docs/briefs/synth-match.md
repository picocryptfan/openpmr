# synth-match: the Si5351 in the stock's receive state, with exact arithmetic

Agent: pmr171-dev, Opus high. Call budget 45, hard: keep the last 8 for the checks and the report. Written 28 Nov 2026 04:42 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 10 (`docs/roadmap.md`), release 0.2 (receive).

## Why

synth (`docs/reports/synth.md` on branch `synth`, not merged) found the Si5351 on the PH7/PH8 bus at 7-bit 0x60 with a 26 MHz crystal, and found it is not the HF receive LO. In receive the stock keeps CLK0 at 26 MHz and CLK1 at 22 MHz on (likely the BK4819's and the SPI4 PLL's references) and CLK2 off; CLK2 runs only in transmit, at 4 x the TX IF. The branch's driver still tunes CLK2 to 4 x the dial frequency in receive, writes CLK0 and CLK1 off, and its host test fails on 7 of 10 frequencies by 1 to 2 Hz (UHSDR truncates a float32 numerator over a fixed denominator). It can't merge like that: the test fails, the PLL and the BK4819 would lose their references, and a TX-chain clock runs during receive.

## Read only

- In the worktree: `docs/reports/synth.md`; `docs/hardware-reference.md` (search "Si5351", read that range); `firmware/test/test_si5351.c` and its stubs.
- Fork, branch `synth`: `drivers/ui/oscillator/osc_si5351a.c` (the `PMR171_BOARD` blocks: `grep -n PMR171_BOARD`), `osc_interface.c` (how a frequency change reaches the oscillator; open by function), `drivers/pmr171/pmr171_expander_glue.c`.
- Stock image, item 3 only: `~/Work/pmr171-re/swd/dump-*/flash_2M.bin` from offset `0x20000`, linked at `0x08020000`.

## What to change

Worktree `~/Work/pmr171-wt/synth`, branch `synth` in both repositories: carry on from synth's last commits (its agent has finished).

1. Fork, under `PMR171_BOARD`: at start-up the Si5351 gets the stock's receive state: CLK0 26 MHz and CLK1 22 MHz at the stock's drive, CLK2 off and powered down, register 3 as the stock writes it. Nothing on this board retunes or enables CLK2, or turns CLK0 or CLK1 off, on a frequency change: either the Si5351 is set up as a fixed clock source and not registered as UHSDR's LO, or its tuning calls do nothing here. Pick the one that changes less and say which in the report. Upstream targets unchanged.
2. Arithmetic: the register values come from integer math, exact where the ratio allows (integer or exact a + b/c dividers, as the stock does), in one portable function the host test calls. UHSDR's float routine stays for the upstream targets. Also a function that computes the transmit state (CLK2 at 4 x TX IF) for the TX keying job; nothing calls it yet.
3. TX IF: synth read the menu range as 45 to 200 MHz, but 4 x 200 MHz is far above the Si5351's output range (about 200 MHz). From the stock image: the setting's unit or scale, its default and the mode offset. Evidence and confidence per fact; "unknown" is an answer.
4. Host test, replacing the HF-LO target: the receive state's registers give 26 and 22 MHz exactly; CLK2 for a few TX IF values from item 3 within 1 Hz; the receive state leaves CLK2 disabled and powered down; a frequency change on this board writes nothing to the Si5351.
5. `docs/hardware-reference.md`: the Si5351 lines updated.

## Leave alone

No device, no `openocd`, no flashing. TX keying: the transmit state is computed, never applied. The SPI4 PLL and BK4819 drivers (later jobs), `firmware/rfpath/`, the expander TX-side mask, `pmr171/`, `tools/panelsim/` (it must still pass). Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps.

## Checks

- `make -C firmware check test`: every test passes, `test_si5351` included.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more than 39 warnings; `firmware-pmr171-negtest` still fails its pin check as it should; `firmware-pmr171-boot` passes. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it.
- `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `tools/pinmap/check.py`.
- Small commits, plain one-line messages, no trailers; push each, in both repositories.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/synth-match.md` (at most 40 lines): commits in both repositories, the receive state and how the fork holds it, the arithmetic and the test, the TX IF unit with confidence, what an SWD read would settle, Next.

## After

The coordinator merges `synth` (synth and synth-match together), then `audio-sai`.
