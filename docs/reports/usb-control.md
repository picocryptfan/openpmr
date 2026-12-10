# usb-control: control from the USB cable, every decoder from a client

Brief `docs/briefs/usb-control.md`, with the coordinator's two changes of 10 Dec 2026 (the owner: default Allow; control kept through a restart). Branch `usb-control` in both repositories.

## Done
- **USB control** (Links group, store id 817, item 0x4000 + 817): "Ask on the radio" or "Allow". Default `OPCTL_USB_DEFAULT` at `firmware/opctl/opctl.h:26`, now `OPCTL_USB_ALLOW` (flip to `OPCTL_USB_ASK` in that one line). `opctl_usb_control()` is set each pass by the glue, port 0 (USB) alone; Bluetooth keeps the prompt. Still one port at a time (busy), still the 10 s hold-off after a take-back, still every TX rule (the TX check is untouched). Saved in the store like any setting (ui_configuration.c entry, id 817; `EEPROM_FIRST_UNUSED` 818).
- **On the screen**: the status strip shows "USB CTL" or "BT CTL" while a client holds control (checked on the strip's once-a-second clock tick).
- **Every decoder from a client**: a settings row "Mode" (item 0x1031, Modes group) does what the Mode key does, so each decoder comes on with its mode: CW (with the CW decoder row 404), RTTY, PSK31, FT8, FT4, JS8, Olivia, NavTex, DSC, Feld Hell, APRS and packet, SSTV, WeFax, WSPR, FreeDV. `docs/protocol.md` SET_VALUE row. The web app has a "Decoder mode" list beside Mode. `tools/rx-trial.py` takes `--decoder MODE=<name>`.
- **After a restart**: the web app (`relink.js` `rejoin`) and `tools/rx-trial.py` (`regain`) open the link again and send CONTROL by themselves; on Allow the radio grants it at once.
- Stock-style CAT frames (A5 CAT): nothing here touches them; their path never asks opctl for control.

## Tests (each fails with its line out)
- `test_opctl` usb_control: Allow on USB granted at once; Ask prompts; Allow on another port prompts; busy while another port holds it; hold-off after a take-back. Mutations: `c->usb &&` out 3 fails, the setting test out 3, the grant out 9, `held_elsewhere` out 2.
- `test_settings`: a fresh store comes up Allow at id 817; the Mode row's 20 choices match `uk_mode_name` (20 fail with the compare broken). The store-id bound moved from 814 to 818 for id 817.
- web `relink.test.js` rejoin (5 tests; each of its 3 lines out fails 2, 2, 1); `oproto.test.js` the Mode row's names against settings.c.
- `tools/test-rx-trial-regain.py`: regain asks with CONTROL once the port is back, gives up at its cap (fails with control=False).

## Builds and device
- `firmware-pmr171` on fork `3929cc77` (main `bafa7c3e`): rc 0, 36 warnings, layout, pins, legacy and bool order checks ok, bank 1 80,452 B free (floor 65,536). The first build failed: `opctl.h` brings `<stdbool.h>` into `ui_configuration.c` (bool order); fixed by `firmware/opctl/opctl_usb.h`.
- Flashed with `tools/swd/run.py flash-boot-test --write` (10 Dec 2026 02:04 UTC, record `20261210T020452Z-flash-boot-test.txt` in pmr171-re): written, read back, running. ELF sha256 starts `c95f6e1f599e5fc4`.
- Row A, receive only, no key-up: HELLO and CONTROL on `/dev/ttyACM0` got control (access 2) in 0.01 s with nobody at the radio; SET_GET of item 0x4000 + 817 read 1 (Allow). Control given back, BYE. The radio is left on this build, "USB control" on Allow (the owner's change).

## Next
1. `firmware-pmr171-rx` on the same commits: rc 0, 36 warnings, bank 1 152,700 B free. Still running at hand-off (pid 1455419, started 02:05 UTC): `make -s -C firmware check test FLASH_SRC=/nonexistent`; summary `$CLAUDE_JOB_DIR/tmp/usbc-1/checks.sum`. Not yet run: panelsim (`tools/panelsim/check.py`).
2. Device rows not run (call budget): the restart row (control held, openocd `reset run`, control back in about 10 s with no prompt); `tools/rx-trial-rows.txt` rows RTTY, PSK31 (add `--decoder set:MODE=RTTY` / `set:MODE=PSK31`), APRS 2 m (`set:MODE=APRS`), NavTex 518 kHz (`set:MODE=NavTex`), FT8 40 m. A fresh `rx-trial.py menu` read is needed first so the Mode row's choices are in the menu file.

## usb-control-2
Run 10 Dec 2026 02:06-02:45 UTC on commits `bafa7c3e` (main) and fork `3929cc77`; no code changed, receive only, no key-up. Raw logs in `$CLAUDE_JOB_DIR/tmp/usbc2-*`.
- **Checks**: `firmware-pmr171-rx` rc 0, 36 warnings, bank 1 152,700 B free. `make -s -C firmware check test FLASH_SRC=/nonexistent` rc 2: 9 ok lines, 1 FAIL: `test/test_fmapp.c:114` (`first_unused == 817`; the branch's id 817 moved `EEPROM_FIRST_UNUSED` to 818, so the test needs 818 and its comment updated). `make test` stopped there: the tests after test_fmapp did not run (not known whether they pass). Not fixed (no code changes in this job).
- **Panelsim** (`tools/panelsim/check.py`) rc 1, 21 min: host build 0 warnings, main build 0 new fork warnings, 124 of 126 scenes pass. Fails: `setbeacon` (selected row "CW offset", expected "CW beacon") and `setkoch` (selected "Beacon dot length", expected "Koch trainer"): the scenes' row counts are off by one or more, so the new settings rows moved them (cause not checked; not known whether this branch or the base).
- **Restart row**: client held control, openocd `reset run` through `tools/capped.sh` (rc 0, store untouched), `regain` had control again 5.0 s after the reset ended with no prompt; "USB control" read 1 (Allow) before and after. Pass.
- **Menu**: fresh read, 283 items; the Mode row has 21 choices (LSB to other); Mode read 0 (LSB).
- **RTTY 40 m** (7.0964 MHz found, 20.8 dB peak, Mode row set RTTY, decoder 5): 180 s, 1631 frames, TEXT frames 370 characters (content not kept here), no errors. Pass.
- **PSK31 40 m**: none found (2.6 dB over median); row not collected.
- **APRS 2 m** 144.390 MHz (Mode row APRS, decoder 17), 600 s: 3929 frames, no packet or text frames, no errors. NAVTEX 518 kHz (Mode row NavTex, decoder 14), 300 s: 1975 frames, no text frames, no errors. The Mode row took each decoder on and off (read back 17, 14, 0); no signal decoded, not known whether any was on air.
- **FT8 40 m** 7.074 MHz through FT8_CTL, 120 s (8 slots): FT8_STATE mode 1 for all 8 slots then back to 0, 805 frames, no decode frames, no errors.
- **Finding, cause not known**: in the APRS, NAVTEX and FT8 rows the STATE read back mode 0 where the row asked 5 or 1 (the RTTY row's 7 held). What would settle it: read STATE after a STATE_SET mode 1 and 5 with the Mode row on LSB, in a row of its own.
- State put back by the runner (3.503 MHz, mode 0, decoders off); link ended with BYE; the radio is on this build, "USB control" Allow (the owner's rule), nothing ringing. 
Next: fix test_fmapp.c:114 (818) and find the setbeacon and setkoch scene change, then run `make -k -s -C firmware test FLASH_SRC=/nonexistent` for the tests after it.

## usb-control-3
Run 10 Dec 2026 02:56-03:29 UTC (`date -u`).
- **test_fmapp**: id 817 is this branch's `EEPROM_PMR171_USB_CONTROL` (fork `e8e6ffcd`), so `EEPROM_FIRST_UNUSED` is 818; the test expects 818 with the comment saying why.
- **Panelsim** `setbeacon`, `setkoch`: this branch's Mode row (group 4, after "Text decoder") sits above the CW beacon and Koch rows, a move on purpose; the scenes turn one more (28, 31).
- **Mode 0**: the usb-control-2 summary shows the mode read 0 in the STATE that answers the STATE_SET, before the row's decoder was set, so neither the Mode row nor the decoder can have caused it. Asked 7 held, 1 and 5 did not. Fork `pmr171_oproto_glue.c` set_state applies a mode only when UHSDR's `RadioManagement_IsApplicableDemodMode` allows it: with "LSB/USB auto" on, USB only where the auto side is USB (under 10 MHz it is LSB); FM only with "FM on Mode" on or on 10 m. A refused mode is dropped without an error. Not the Mode row and not the runner (it reads STATE's mode byte, which held 7 and 1 where the radio took them).
- **Mode row** (02:56 UTC, receive only, no key-up, radio free first; raw in `$CLAUDE_JOB_DIR/tmp/usbc3-logs`): "LSB/USB auto" 2, "FM on Mode" 0. Mode row on LSB: STATE_SET 7.074 MHz mode 1 answered 0, mode 5 answered 0; 14.074 MHz mode 1 answered 1, mode 5 answered 1; back to 7.074 MHz mode 1 held 1 (already USB, nothing to apply). The same 1.5 s later. Mode row on APRS (the radio went FM, mode 5, at 7.074 MHz): STATE_SET mode 1 answered 5. Each matches the applicability check above; the cause is UHSDR's check, not this branch. Not fixed (the brief's third case). Put back: 3.503 MHz mode 0, Mode row LSB, "USB control" 1 (Allow).
- **Covered by `cat-modes`** (main `461b339e`, fork `44222bc8`, its report items 2 and 3): its fix makes the link's STATE_SET apply USB or LSB against the LSB/USB auto side and NFM without "FM on Mode" (fork `pmr171_oproto_glue.c:381`, the rule CAT 0x0A shares), the two refusals this row shows. Checked by code and by this row; nothing for usb-control outside it, so not fixed here: merge `cat-modes`.
- **Checks** 02:57-03:29 UTC on `6ec3ecbe` (code as `6510d9ee`), fork `3929cc77` (unchanged): `make -k -s -C firmware check test FLASH_SRC=/nonexistent` rc 0, 39 ok lines, 0 FAIL (the tests after test_fmapp all ran and pass); panelsim rc 0, 126/126 scenes, 0 warnings; `node --test web/test/` 279 of 279; `firmware-pmr171` and `firmware-pmr171-rx` rc 0, 36 warnings each, flash guard 59 checks 0 failed, rx layout, legacy, eeprom and pins ok.
Next: merge `cat-modes` for the mode 0 refusals; nothing left on this job.
