# tune-strobe: the stock's HF strobe and T icon during a tune, and what ts+0x142 is (16 Dec 2026)

Brief `docs/briefs/tune-strobe.md`. Static only: the stock V3.7.2 app from the SWD backup through `tools/stock-ana.sh` (a listing kept outside every repository). No radio, no TX. Confidence is for the code read, not for the hardware.

## 1. What ts+0x142 is (high)
- It is UHSDR's `ts.tune`: the flag of a carrier keyed by the tune helper. Both header comments were half right: the TUNE and the SWR sweep set it.
- Writers (all `strb` with base `ts` = `0x2405d3a0`): `0x08050d96` and `0x08050dd0` in the toggle `0x08050d6c` (`ts+0x142 = 0x08047784(!ts+0x142)`); CAT code `0x080496be` and `0x0804978a` (clear it), `0x08049856` (sets 1 after keying with `0x08046fd4(1)`); which CAT commands: not read. `0x08095450` writes +0x142 of a base not shown to be `ts` (not read).
- `0x08047784` is UHSDR's tune switch: saves the power level to `ts+0x256` and sets the tune level `ts+0x255`, calls `0x080473e8` (SwitchTxRx, TX or RX) and returns 1 when `ts+0xaf` (txrx mode) is 1.
- The helper `0x08057234(arg)`, run only with the sweep flag `ts+0x5b0` set and `ts+0x142` clear: saves the mode and power level, sets mode 2 (CW) whatever `ts+0x5d3` is (when it is set, `0x080572a0` stores 7 in the saved mode instead of `ts+0xb3`, then rejoins at `0x0805725a`, which calls `0x080550bc(2)`; what `ts+0x5d3` is: not known), steps the level off FULL, then calls the toggle with arg. Callers: `0x08057640` with arg 1 (the tuner job runs), `0x0805743e` with 0 (carrier only); `0x08057460`, `0x080575fa` with a computed arg (not read). Which caller the long TUNE key and the SWR sweep reach: not read (settings-trace-5 calls this the scan's helper).
- Readers that matter here: the HF latch `0x0805cc34` (strobe), the icon `0x08050d00`, the VSWR trip skip (protect-trace), the S factor skip (hf-power).

## 2. HF strobe during a tune (stock high; ours medium)
- The only HF TX latch call is `0x08047608` (`0x0805ccc4(band check)` -> `0x0805cc00(5)`) on SwitchTxRx's TX path. In the toggle it runs inside `0x08047784`, before `0x08050d96` writes 1. So every tune or sweep key-up reads `ts+0x142` = 0.
- Stock, tune or sweep from any mode: the helper forces mode 2 first, so code 5, CW, flag 0: strobe held low the whole key-up (`0x0805cc2e`-`0x0805cc44`). No exception for `ts+0x5d3`: when set, the 7 goes to the saved mode that is put back after the tune, not to the keyed mode (corrected in the fix round, section 5). The `ts+0x142 == 1` test only changes a key-up made while a tune carrier is already up (callers `0x0804785c`, `0x0804796e`, `0x080479b6` of SwitchTxRx; whether any runs during a tune: not read).
- Ours on #27 (fork `tuner-cw-carrier` at `ecbcf91e`): the tune keys in CW (`pmr171_tuner_glue.c:198`, `tun_mode_take(..., DEMOD_CW, ...)`), and `pmr171_txswitch_glue.c:118` sets `cw = ts.dmod_mode == DEMOD_CW && !Pmr171SwrSweep_Scan()`: strobe held low. **Same as the stock: no change for #27.**
- **Differs: the SWR sweep.** Ours clears `cw` while `Pmr171SwrSweep_Scan()` (`pmr171_swrsweep_glue.c:111`, keyed at `:95`) so a sweep pulses the strobe; the stock's sweep goes through the same helper (CW, flag 0) and holds it low. Change described, not made (the sweep is not #27's): drop `&& !Pmr171SwrSweep_Scan()` from `glue.c:118` and key the sweep in CW as the tune does, and fix the comment at `glue.c:116-117` the same way as `txswitch.h` (the `txswitch.h` TXSW_SRC_CW comment describes the stock, which has no sweep exception; ours does, at `glue.c:118`). Whether ours' `scan` is set before the key-up at `:95`: not read (medium).

## 3. The stock's T icon (high for the code; colour order medium)
- `0x08050d00(ts+0x142)`, skipped while `ts+0x5d` is non-zero (not known). Flag 1: colour `0x0000ff`. Flag 0: green `0x00ff00` when `0x0805ced4` (bit 20 of `0x24036734[ts+0xab]`, the band's stored match) is set and the tuner state `ts+0x143` is 1, else grey `0x808080`.
- `0x0000ff` is red in SEGGER emWin's default 0xBBGGRR order (the image holds the string "SEGGER emWin V"); blue if this build uses ARGB. The other two colours carry no alpha byte, as in the default order. So the stock shows red (medium) or blue while a tune is keyed, never white: ours' white (tuner-sim-check, #32) differs.
- Redrawn by the toggle at each key and unkey (`0x08050d9e`, `0x08050dbe`, `0x08050dd8`) and by the TUNE key's recall `0x0805d29c` (`0x0805d2d8`, `0x0805d2ee`), plus `0x08049766`, `0x08054742`, `0x0805664c`.
- What settles the colour: a photo of the stock's screen during a tune (a key-up: the owner's call), or reading emWin's colour conversion in the image.

## 4. Done
- `de7f3960`: `firmware/txswitch/txswitch.h` TXSW_SRC_CW comment corrected. `txcarrier.h:84` ("the tune flag") was right; unchanged.
- Docs commit (this file, `docs/stock-firmware.md` bullet after the tuner bullet, the brief's own "Written WHEN" line restored after my edit replaced it twice).

## Tests
- `make -C firmware check test` on `de7f3960`: not run. Started under the build lock , it printed nothing for 9.5 min (log empty, `make -s`; whether it was waiting on the lock or running is not known), and I stopped it (session 1854735) to hand back within the call budget. The change is a header comment only; the coordinator's checks on the merge result cover it.

## Next
- Coordinator: the sweep's strobe (section 2) and the T icon's tune colour (section 3) as jobs; PR #27 needs nothing.

## 5. Fix round (16 Dec 2026, review of PR #41)
- Wrong claim, corrected (stock-ana, `around 0x08057234` and `0x080572a0`): the exception with `ts+0x5d3` set does not hold in V3.7.2. At `0x080572a0` the 7 is stored by a `strb` in place of the saved-mode store (`0x08057252`-`0x08057258`, `ts+0xb3` to the saved byte), then `b 0x0805725a` rejoins the main path, whose `bl 0x080550bc` with r0 = 2 (`0x08057264`) sets CW. So the helper always keys in CW and the strobe is held low. That the stored byte is the saved mode at `0x24033e0f`: aramder's reading; I read the flow and not the literal-pool address. Confidence: high for the flow.
- The `TXSW_SRC_CW` comment in `txswitch.h` describes the stock. Ours differs only in the SWR sweep (`glue.c:118` clears `cw` during a scan); that comment now says so.
