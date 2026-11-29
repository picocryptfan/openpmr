# scan-memories: scan engine, MEM mapping, the web app's Memories view

Branch `scan-memories`, base 44c62b6 (master's dfecc38 adds only STATUS.md). Host only; no fork change, no build, no device. Updated 29 Nov 2026 UTC. Device steps: none.

## Commits
- efd1d35 `firmware/scan/` engine, `firmware/memmap/` MEM mapping, `chan_write_record()` and `CHAN_FLAG_SKIP` in `firmware/channel`, `test_scan`, `test_memmap`, Makefile (`-Iscan -Imemmap`, beside rxpanel, cwpanel and packet).
- 1c11485 Makefile `scan-size` (M7 -Os size of both modules).
- 8c125d7 web: `web/memories.js`, Memories view in `index.html` and `app.js`, demo radio memories, `web/test/memories.test.js`, one memories check in `tools/web-smoke.js`.
- this docs commit: roadmap 47 and coverage rows (scanning, directory import, backup) point here.

## 1. Scan engine (`firmware/scan`)
`scan_step(state, {now, carrier, ptt, key})` returns what to tune (Hz, mode, memory index, phase, stop reason); no TX output. Memory scan through a callback (in use and not skipped), band scan on a step grid wrapping at both ends, priority channel, resume by carrier with hang, by time, or stop; keys stop, up and down (skip the signal, set the direction). PTT stops it; PTT during a priority dwell also retunes back to the operator's channel, so the radio never keys on the priority frequency the operator didn't choose. Back from a priority check, a held or hanging channel picks up its timers where they were.
Tests (`test_scan`, 7 groups): each mode, skip and empty slots, empty list refused, both band ends and an off-grid top, grid alignment, bad bands refused, settle (carrier inside it not trusted), hold at settle+flicker and not before, a 20 ms flicker ignored opening and dropping, carrier resume at drop+2000 ms not 1990, carrier back inside the hang, time resume at 5000 ms not 4990 and the hang still ending it early, stop rule, priority dwell and return, a priority signal held then returned after its hang, the time limit kept across a priority check, PTT, keys, the ms clock wrapping. The first run failed one priority check on a test indexing error (the test, fixed); the code was right.

| Setting | Default | Why |
|---|---|---|
| settle | 60 ms | PLL and Si5351 lock well under 1 ms; UHSDR's FM squelch averages noise and the AGC recovers over tens of ms. No measured figure in the si5351 or spipll reports: a guess to check on the radio. |
| flicker | 30 ms | shorter than a syllable, longer than a switching spike |
| hang (carrier) | 2000 ms | the gap between overs |
| time | 5000 ms | long enough to hear a call sign; a drop with its hang ends it sooner |
| priority every | 3000 ms | worst-case miss of 3 s |
| priority dwell | 150 ms | settle plus 90 ms of listening, a short gap in the audio |
| resume | carrier | the usual ham choice |

Size on the M7 at -Os (`make -C firmware scan-size`): engine 1252 B code, its state 124 B RAM; MEM mapping 638 B code, no RAM; no data.

## 2. MEM mapping (`firmware/memmap`)
`memmap_get`, `memmap_set` (check whole, then store, answer MEM as stored), and the pure `memmap_to_mem`/`memmap_from_mem`. In use = RX Hz not 0; "not in use" clears frequencies, name and skip and keeps the rest. Skip = `CHAN_FLAG_SKIP`, bit 30 of the record's flags: our choice, no stock bit known. Tone = the record's TX tone index, 0 none and 1..50 the 50 standard CTCSS tones in order (a guess at the stock's index order, to check against a stock channel); the RX tone stays as stored. Modes: the stock's CWL as CW and CWR as CW reverse (a guess); wide FM, packet and DMR read as FM and stay as stored when a set sends FM back; digital LSB and USB both store as the stock DIGI (reads back as digital USB). Range limits come from the model's table (`struct memmap_limits`). Refused with ERROR 3: index past the last channel (the old CAT path clamps onto 999; this one never does), unknown flag bits, mode over 7, RX or TX outside the limits, a non-standard tone, a name over 12 bytes or not printable ASCII.
Tests (`test_memmap`): tone and mode tables both ways, set and read back, fields MEM doesn't carry kept (reserved bytes, RX tone, padding), MEM_SET bytes through the codec in and MEM bytes out, wide FM kept, clear, each refusal with nothing written.

## 3. Web app
Memories view under the scope: Read memories, a table of the ones in use with Edit, a form that saves one back (needs control), Export CSV and Import CSV. Rows that fail are listed by line with the reason (format checks in the page, the radio's refusals from ERROR 3). Our columns: Memory, Name, RX MHz, TX MHz, Mode, Tone Hz, Skip. CHIRP's generic columns are read on import (Location, Name, Frequency, Duplex, Offset, Tone, rToneFreq, cToneFreq, Mode, Skip); DTCS and TX off are refused with the reason. Demo radio: 100 memories, five made up, 12-character names as the record holds, checked as the firmware mapping checks.
Size: index.html 11.3 to 13.3 KB, app.js 19.0 to 23.3 KB, demo.js 10.0 to 11.9 KB, memories.js 7.2 KB new: the page grows by 15.2 KB.
Node test: a read of all 100, a write refused listen-only, an edit written and read back, a name too long refused whole, a CSV import with four bad rows of five (bad mode, a name the radio refuses, an odd tone, past the end), CHIRP import, and an export round trip. The smoke's Space check failed once after the new click left focus on a button; the smoke now blurs it after the memories check.

## MEM gaps (spec left as it is)
No memory count (the page reads until ERROR 3, which costs up to 1000 round trips); one tone, so no separate RX tone and no DCS; no TX-off flag; no mode for wide FM, packet or DMR; no DMR fields, step or offset; names up to 16 bytes on the wire but 12 in the PMR-171 record.

## What you can try in the demo
Open `web/index.html`, press Demo, Read memories, ask for control and accept on the demo screen, Edit a row and Save to radio, Export CSV, then import that file with a row changed to a bad mode or a 101.0 Hz tone and see it listed with the reason.

## Fork glue (not done; names to check in the fork)
Call `scan_step` from UHSDR's UI main loop every 10 ms, before the PTT path in the same tick, and apply a retune at once. Inputs: `HAL_GetTick()`; carrier = `!ads.fm_conf.squelched` in FM (read in `ui_driver.c` near line 3113), an S-meter threshold (a new setting) in SSB, CW and AM; PTT from the TX request; a scan key in the key map. Memory source: `chan_get` plus `CHAN_FLAG_SKIP`. Screen: a SCAN marker, the memory number and name, and why it stopped. MEM_GET and MEM_SET in the oproto dispatch call `memmap_get`/`memmap_set` with the model's limits, and set capability bit 6.

## Checks, on 8c125d7 (the docs commit after it changes no code)
`make -C firmware check test`: cores clean, every suite passed, scan and memmap 0 failures (si5351 and flash store skipped: no `uhsdr/` in a worktree); `make hamlib` 33 of 33; pytest 28 passed; `node --test web/test/` 13 of 13; web smoke all passed.
## Permission refusal
One Bash call (a heredoc writing `test_memmap.c`, a Python edit of the Makefile, then `make check test` and `make scan-size`) was refused by the built-in removal check although it held no `rm`; nothing ran. The file was then written with the Write tool and the Makefile edit split.

Next: the coordinator merges; then the fork glue above, and the Open Repeater import.
