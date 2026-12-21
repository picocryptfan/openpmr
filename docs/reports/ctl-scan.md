# ctl-scan: start and stop scans from the app (job 5d, part of #237)

Branch `ctl-scan` from master 642cfbdf. Host only, no radio, no firmware build. 21 Dec 2026 UTC.

## The radio's own scans (file:line on 642cfbdf)
- One scan engine (`firmware/scan`), two kinds: band and channels. Priority is not a scan of its own: SET's priority channel is watched inside either kind (`pmr171_chanui_glue.c:208`, `scan_set_priority`).
- Start: long RIGHT (up) or long LEFT (down). VFO mode: SET's Scan range picks it, 0 the band, 1 SET's two channels, 2 all channels (`chanui.c:414-418`, `chanui.c:154` for the two-channel bound); channel mode: all channels (`chanui.c:427`). The glue starts it in `scan_begin` (`pmr171_chanui_glue.c:187-214`): band from the band table's edges (or the tune limits outside it) on the tuning step; resume, wait and time from SET's scan rows.
- Stop by a key: any key but LEFT and RIGHT (`chanui.c:401-405`), the knob (`chanui.c:521`). LEFT and RIGHT skip that way.
- Stops on its own: PTT or TX (`pmr171_chanui_glue.c:365`, checked first in the tick, `:389`); a signal when SET's resume is "stop" (`scan.h:25`, SCAN_STOP_SIGNAL); nothing to scan (SCAN_STOP_EMPTY, "No channels to scan"). With resume "carrier" or "time" it holds on a signal and moves on.
- The scan keys nothing: `scan_step` has no TX output (`scan.h`), and PTT stops it.

## What changed
- c455872c (code): protocol 1.9. SCAN_CTL 0xAF (client; start and skip need control, a stop needs none): u8 action 0 stop, 1 start, 2 skip; u8 kind 0 as the keys, 1 band (VFO mode only), 2 channels; u8 dir 0 up, 1 down. SCAN_STATE 0xC0 (radio): u8 state 0 idle, 1 scanning, 2 held on a signal; u8 kind 0 band, 1 channels; u8 stop (`enum scan_stop`); u8 flags bit 0 on the priority channel; u16 channel (0xFFFF none); u32 Hz. Cap bit 22. It follows #241 (1.7, 0xA7, cap bit 23) and #243 (1.8, 0xA3, cap bit 21) and uses none of their ids or bits.
  - `chanui_link_scan` (`firmware/chanui`) gives the act the keys give, with the same `scan_dir` and `scan_chan`; the glue runs it through the same `act()` the keys use. A start the keys wouldn't make (one running, the list, a menu, the pick or name entry up, a band scan in channel mode) is ERROR 7; so is a start or skip while TX is on or asked for. A stop or skip with nothing running does nothing.
  - Glue: `Pmr171ChanUi_LinkScan`, `Pmr171ChanUi_ScanInfo`; SCAN_STATE answered to SCAN_CTL, pushed after HELLO and on taking control, and on a change (a frequency change alone at most every 250 ms).
  - Codecs C, Python, JS; `web/link.js` keeps SCAN_STATE (`scan` event) and gains `scanCtl(action, kind, down)`.
- 1e54f985 (docs): `docs/protocol.md` 1.9, the two rows, cap bit 22, the versioning line.

## Tests (each new one fails without the change: the types, cap bit and version don't exist on master)
- `test_chanui` 0 failed (new `t_linkscan`: for every Scan range, VFO and channel mode and both directions the link's start equals long LEFT/RIGHT's act, direction and kind; refusals; stop and skip as the keys while scanning).
- `test_oproto` 0 failed, 127 good and 156 bad vectors (new `t_scan_ctl`; 6 shared vectors: `scan_ctl`, `scan_state`, `scan_ctl_action`, `scan_ctl_dir`, `scan_ctl_short`, `scan_state_stop`).
- `python3 -m pytest -q pmr171/tests/test_oproto.py` 23 passed on c455872c (new `test_scan_ctl`).
- `node --test web/test/` 332 of 332 (vector counts 127 and +4 bad; `power-step.test.js` minor 9). The C and node runs were on the tree of c455872c less its last Python-test-only change (the vector counts).
- Version-naming tests moved to 9: `test_oproto.c` t_update, `power-step.test.js`.

## Not done
- The app's Scan and Stop controls on the Receive view (brief goal 3): not written (budget).
- The firmware build `tools/build-uhsdr.sh firmware-pmr171`: not run (budget), so the glue is not compiled; text, data and bss not known. `pmr171_oproto_glue.c` now includes `pmr171_chanui_glue.h` and calls two chanui-glue functions: if the oproto glue is built in a configuration without the chanui glue, the link fails; not checked.
- No JS test of its own for `scanCtl`.

## Radio rows (receive only, for the coordinator)
1. HELLO: HELLO_ACK has cap bit 22; a SCAN_STATE follows (state 0).
2. VFO mode, Scan range band, SCAN_CTL start kind 0 dir 0: the frequency steps up as long RIGHT does; SCAN_STATE state 1 kind 0, Hz moving.
3. SCAN_CTL skip dir 1: it turns down, as LEFT does. SCAN_CTL stop with no control held: it stops; SCAN_STATE stop 1 and the Hz where it stopped.
4. Channel mode, start kind 0: the channels scan; kind 1 there: ERROR 7.
5. Resume set to stop, a signal over the level: it stops; SCAN_STATE stop 3, channel and Hz of the signal.
6. With the channels list up, start: ERROR 7. PTT is not part of these rows (no TX).

## Next
Write the Receive view's Scan (up, down) and Stop buttons and the scan line from the `scan` event (`web/index.html` line 402, beside the DSP section; cap bit 22), a `web/test/` test for them, then build firmware-pmr171 through `tools/build-uhsdr.sh` once no merge check runs, and give text, data and bss.

## ctl-scan-2 (21 Dec 2026)
- App (22ffcc24): a Scan section on the Receive view (`web/scan.js`, `web/scan-ui.js`, `index.html`, `nav.js`): Scan (as the radio's keys, the band or the channels, up or down), Skip and Stop, enabled from cap bit 22 and SCAN_STATE, the state shown in words. `web/test/scan.test.js` (4 tests; `web/scan.js` is not in c0817c0a, so they fail there); `nav.test.js`'s capability list gains `scan`.
- The two glues: no target links `pmr171_oproto_glue.c` without `pmr171_chanui_glue.c`. Both are in the one `ifneq PMR171_BOARD` block of `uhsdr/mchf-eclipse/Makefile` (:239, lines :255 and :257). The host tests in `firmware/Makefile` take awk extracts of the oproto glue only (:898, :911, :915, :932, :1264), none holding `scan_state` (glue :858) or the SCAN_CTL case (glue :1297); panelsim includes only the header. No stub needed, no change made.
- Tests on 22ffcc24: `node --test web/test/` 336 tests, 334 pass, 2 fail (serial-update.test.js:284, a lost link mid-write; the channels read of all 1000), neither touched by this change; rerun once, alone (serial-update.test.js and stockbackup.test.js): 31 pass, 0 fail.
- Firmware build: not run (the job's call budget); left to the merge-check queue, which gives the size line.
