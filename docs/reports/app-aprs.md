# app-aprs: the APRS tile (app series 6), receive only

- Shows: the APRS tile opens a station list (call, distance and compass point from our GPS fix, age, last comment or status; newest first, knob picks, 5 a page), a station's detail on a press (position, 6-character grid, distance and bearing, path, symbol as text, heard, comment; the knob steps stations), messages on key 1 (to our call with the APRS SSID, and bulletins; newest first, unread in amber, marked read once shown), and a head line with the beacon's state (off, or its interval and last sent) and the unread count. The strip says receiving or receive off (Text decoder not APRS). Hold MENU or the press: back. Nothing sends: no key-up path, no ack, the beacon untouched.
- Reuses packet's ax25 and aprs parsers, the decoder's packet records (pmr171_dec_glue.c files each frame once, after Crypt_Open), the aprs glue's beacon state and the GPS glue's fix. New: firmware/aprsapp (station table 20 x 112 B, ageing out after 2 h, oldest replaced; message store 10 x 100 B, repeats kept once; about 3.3 KB RAM), aprsapp_rx.c (a frame filed).
- Not decoded yet: Mic-E, objects, items, weather positions: those stations list with "no position".
- Commits: main fb71b166, 9b664e06, 89904eca, 5ee75d1e (aprsapp.h without stdbool: the first build's 4 bool-conflict errors); fork 71a0fa2e.
- Tests: test_aprsapp 72 checks, 0 failed; test_uiapps 22,807 checks, 0 failed (with test_aprs). Build on fork 71a0fa2e: rc 0, 36 warnings (base 36), layout and legacy checks ok, bank 1 69,764 B free (was 79,008; above the 65,536 B floor).
- ELF: /home/user/Work/pmr171-open-source/build/flash/app-aprs-71a0fa2e.elf.
- Next: panelsim check.py and make check test running (chain pid 2537673, $CLAUDE_JOB_DIR/tmp/ap-run/sum.txt).
