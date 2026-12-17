# Report: rxaudio-followups, 17 Dec 2026

The two firmware follow-ups from Aram's reviews of #79, on top of `app-rx-audio` at a5ab40b4. Branch `rxaudio-followups`.

## Done
1. A client too small for a frame (b5ef55f0). A SUBSCRIBE to stream 5 from a client whose HELLO max payload is under AUDIO's payload (483 bytes) used to get SUBSCRIBED rate 50, and then every frame went to `too_big` and never reached it. Now it gets ERROR 16 (`OPE_TOO_BIG`, new) answering the SUBSCRIBE, and nothing is subscribed. Format 2 has a fixed 240-sample frame, so the protocol has no smaller frame to send instead. A stop (rate 0) is never refused; Bluetooth still gets rate 0 as before.
2. A flash backup pauses the audio (b5ef55f0). The first FLASH_READ on the USB port drops the frames waiting, stops the tap and pushes SUBSCRIBED stream 5 rate 0 before its FLASH_DATA. 1 s after the last FLASH_READ (`OPRXA_HOLD_MS`) the ring is emptied, the tap starts and the radio pushes SUBSCRIBED stream 5 rate 50. A SUBSCRIBE to stream 5 during the hold gets ERROR 7, busy. A BYE or closed port during the hold ends the subscription; the hold then lapses with nobody told. The logic is in `firmware/oproto/oprxaudio.c` (`oprxa_subscribe`, `oprxa_hold`, `oprxa_hold_poll`) so the host test covers it; the glue calls them.
3. `docs/protocol.md` (d75416d0): the AUDIO row, ERROR 16 in the code list, the FLASH_READ row and §7. No message layout changed, so `vectors.json` and the Python and web codecs are unchanged.

## Choices
- ERROR 16 is a new code rather than ERROR 15 (not on this link, the crypt's), so a client can show its own text for it.
- The pause is tied to FLASH_READ only. The other full-bandwidth state in the code is the serial update, whose writer answers only HELLO, PING, BYE and the update messages (`web/app.js` line 143); whether the main loop's streams run while it writes was not checked.
- The hold lasts until 1 s after the last read. How fast the web backup sends its reads was not measured.
- Only a FLASH_READ on the USB port holds the audio: the audio goes only on USB, and a backup over Bluetooth doesn't share its room.

## Not done
- The web app doesn't show the pause yet: `web/rxaudio.js` listens only for AUDIO, so a pushed SUBSCRIBED is ignored there and the player just gets no frames for the backup's length. A client that wants to show "paused for the backup" reads the pushed SUBSCRIBED.
- The first FLASH_DATA can still meet a port that audio filled to its 256-byte reserve and be dropped. Whether the web backup retries a read with no answer was not checked.

## Tests on b5ef55f0
- `firmware/build/test_oproto`: 0 failed (vectors 125 good, 153 bad). New `t_rxaudio_hold`: 19 checks. It can't build on a5ab40b4, which has no `oprxa_subscribe`, `oprxa_hold` or `oprxa_hold_poll`; its first check is the bug itself (max payload 64 told rate 50).
- Web and Python codec tests: not run, nothing in `web/` or `pmr171/` changed.

## Build
`tools/build-uhsdr.sh firmware-pmr171` on d75416d0, started detached at 01:27 UTC (pid 3467846), waited on the build lock and ended by 01:42 UTC: rc=0, 36 warnings, 0 errors; bank 1 109608 B free (`~/.cache/openpmr-jobs/rxaudio-followups/build1.log`, read by the coordinator; the job's earlier read found it still empty).

## Review round 1 (Aram, on 7a33d5e2; fix-96-1)
- 601491d6: `oprxa_hold_poll` compares `now_ms - hold_ms` as signed, so a poll whose `now` was read before the FLASH_READ's newer tick keeps the pause instead of wrapping and ending it. New check (a poll 1 ms older than the last read): failed on 7a33d5e2 (4 failed in test_oproto), passes after (oproto: 0 failed).
- 66b771db: `web/oproto.js` ERRORS[16] has its text; new test in `web/test/rxaudio.test.js` (failed before: ERRORS[16] undefined). rxaudio, oproto, keys-ui and send web tests: 51 pass, 0 fail.
- Retry question: yes, `read()` in `web/serial-update.js` asks a FLASH_READ again up to 3 tries when no FLASH_DATA comes; a refusal (ERROR) is not asked again.
- Not changed: the page still shows audio as on during the pause (not a one-line fix).
- Build: `tools/build-uhsdr.sh firmware-pmr171` on 66b771db, detached, ended by 03:50 UTC: rc=0, 192 s, 36 warnings, 0 errors; bank 1 109608 B free (`~/.cache/openpmr-jobs/fix-96-1/build.log`).

## Next
Review; merge on top of #79. Optional: show the pause in `web/rxaudio.js`.
