# Serial update on the radio: device runs, 6 Dec 2026

Coordinator, over SWD and the USB cable, no key-up, AF volume 0 throughout (`ts.rx_gain[0]` read after each flash and restart). Records in `~/Work/pmr171-re/swd/runs/` (local).

## Images

- dev: main 4d7fd239 / fork a80321c4, by ST-Link 04:32 UTC.
- floortest-1: the same with `SU_FLOOR_MV` 13000, a test image only, never merged (04:50 UTC). The battery read 13.9-14.0 V, under the 14.4 V floor, and was not charging; the dev image refused the update with "its battery is too low for an update", as designed.
- floortest-2: floortest-1 plus the two firmware fixes below (05:14 UTC).

## Results

1. Backup over USB (`pmr171 fw backup`, dev image, 04:41 UTC): byte for byte the SWD read of sectors 1-9 (SHA-256 f843cebc...).
2. Update over USB (floortest-2, 05:16 UTC): the accept on the radio (▶ by the SWD key row), backup 20 s, the 5 s notice, the writer took over (USB re-enumerated), erase 8 s, write 6 s, check, restart; the hash over the link matched. SWD read of sectors 1-9 equals `FW-NEW.bin`; sectors 0, 14 and 15 match the stock backup; diag no problems.
3. Link cut (05:17 UTC): the CLI killed at 30 % of the write; 10 s later the same command found the writer holding the image, carried on from its offset with no backup, and finished; the hash matched; SWD read equals `FW-NEW.bin`; diag no problems.

## Found and fixed

- UPDATE_GET (empty) always answered idle, so the CLI and the app took the 5 s notice as cancelled ("The radio is idle"). Fork 1291a71f: confirm while a BEGIN's notice is up.
- The link's 5 s idle check compared tick times unsigned: a packet stamped after the main loop read `now` counted as 49 days old and closed the session mid-backup ("it lost the session", twice in five backups). Main bd33f155: signed, in `rtsrule_idle` and the decoder's idle drop, with host tests.
- The CLI sent nothing while the radio asked for the accept, so the radio closed the session after 5 s and the accept went nowhere. Branch `cli-accept` f3cc7c08: a PING every 1.5 s, up to 60 s, plain words, no control asked after the end, the notice's words.
- The prompt takes ▶ and ◀ only on the main screen and doesn't light a dark screen: job prompt-any-1.
- Bit 28 set in HELLO_ACK: fork ffd94735.
- Found after test.3 went on (07:00 UTC): with bit 28 on, the running app answered UPDATE_GET with held 0, so the CLI's and the app's backup would have read no sector. Branch `heldfix`: the app reports its held sectors (`su_held`), and both clients read all nine when a radio says none.

Side effect: two ▶ presses before the CLI fix reached the main screen and may have tuned the radio up two steps (7.031100 MHz after).

## Not tested

The update over Bluetooth; the RX-only image; an update at the 14.4 V floor itself (needs the charger on).

## Next

One merge check for `cli-accept`, `updget` and `prompt-any`; a test build with the serial update on, written to the radio by the app over USB.
