# synth-match: report

Job `synth-match`, brief `docs/briefs/synth-match.md`, 28 Nov 2026. No device, no `openocd`. Carries on from synth.

## Commits (branch `synth`)

- Fork: `224cc365` receive state at start-up, no retune (`osc_si5351a.c`, `Makefile`).
- Here: `977baeb` `firmware/si5351/` plans and the new host test; `9b90185` test reports unwritten registers as failures; `444626a` hardware reference (docs only); this report (docs only).

## Receive state, and how the fork holds it

- From `si5351_rx_plan(26 MHz)` at `Si5351a_Init`: PLL B = 32 x 26 = 832 MHz (integer), MS0 /32 gives CLK0 26 MHz, MS1 37 + 9/11 gives CLK1 22 MHz, both exact. CLK0 drive code 2, CLK1 3 (the stock's final receive values). CLK2 control 0x80 (powered down), PLL B reset, register 3 0xFC.
- Choice: the tuning calls do nothing here (`prepareNextFrequency` and `changeToNextFrequency` return OK and write nothing). It changes less than unregistering: with `osc` left NULL, `Osc_Init` would probe for an Si570 (`USE_OSC_SI570` is on), and the start-up screen would log "Local Oscillator NOT Detected".
- UHSDR's start-up writes (phase offsets, all clocks off) are skipped on this board. The float routine stays for upstream targets.
- Defaults chosen: the receive state uses the nominal 26 MHz, so `setPPM` changes nothing on this board. Control bytes follow AN619 (MS_INT set when b = 0); the stock's control byte layout isn't traced.

## Arithmetic and test

- `si5351_frac`: a + b/c by gcd, exact when the reduced denominator fits 20 bits, else the best fraction from continued fractions (64-bit integers only, no `__int128`).
- `si5351_tx_plan(xtal, tx_if, offset)`: the transmit state for the TX keying job, called by nothing yet. CLK2 on PLL A at 4 x (IF + offset), with the stock's rule: a third above 270 MHz, a fifth above 810 MHz, R /64 up to 500 kHz and /8 up to 4 MHz, fractional multisynth up to 100 MHz, then integer /6 and /4. Register 3 0xFA. PLL B, MS0, MS1, CLK0 and CLK1 are not written.
- Finding: above 150 MHz the stock's /4 puts PLL A above 900 MHz (1.067 GHz at a 200 MHz IF). I copied it as the stock has it. The TX keying job should check this.
- `test_si5351` covers the start-up registers (26 and 22 MHz exactly, CLK2 off and powered down, 0xFC, PLL B in range). Five dial changes through `osc` must write nothing. TX IF 45, 60, 70, 100, 145 and 200 MHz, with offsets of 0, +6, -6 and -12 kHz, must land within 1 Hz with 0xFA and CLK0/CLK1 kept. It also checks the fraction finder.
- On the fork's previous driver `8c9d73f9` the new test fails 8 checks, including "no write on a frequency change". On `224cc365` it has 0 failures.

## TX IF (stock image, static)

- Unit Hz, range 45 000 000 - 200 000 000. The menu code adds a step setting to the 32-bit word at settings `+0x4c` and clamps it to literals 200 000 000 and 45 000 000. A second item descriptor holds the same pair. Two anchors: high.
- Default 45 MHz. The menu's input branch 2 stores 45 000 000, and a settings-reset routine stores 45 000 000 at `+0x4c`. That routine's base register wasn't confirmed as the settings block: medium.
- Mode offset (`0x08032fd4`): settings `+0x1f8` values 1-4 give +6000, -6000, +12000 and -12000 Hz, anything else 0. It is skipped when `0x0804552c` returns true (modes 2 and 6 under conditions). Values: high. What `+0x1f8` is: unknown.
- So 4 x 200 MHz is reached by asking 266.7 MHz (a third). The synth job's "160 MHz" was wrong, and the hardware reference is now corrected.

## Checks (here `9b90185`, fork `224cc365`; builds ran on `977baeb`, and `9b90185` changes only the test)

- `make -C firmware check test`: cores clean; cat, txpolicy, calib, expander, rfpath and si5351 all pass.
- `build-uhsdr.sh`: `both` 5 and 40 warnings. `firmware-pmr171`: 39 warnings; layout, EEPROM and pins ok (20/20). `-negtest` fails its pin check (PA9, PG4) as it should. `-boot`: ok (11/11).
- panelsim: 5/5 scenes. pinmap: 84/85, pass. No dependencies or permissions added.

## What an SWD read would settle

- In RX and TX: Si5351 registers 3, 16-18 and 26-65. Also the settings words `+0x4c` and `+0x1f8`, which settle the drive bits, MS_INT and the default.

## Next

- TX keying job: apply `si5351_tx_plan`, and decide on the over-900 MHz VCO.
- `Si5351a_getMin/MaxFrequency` still give UHSDR's 1.8-72.5 MHz, and `UiDriver_InitBandSet` bounds the bands with them. The band and tuning job should replace them.
