# usb-files: files on a USB stick (design for version 1.1)

Brief `usb-files-1`, 24 Dec 2026, branch `usb-files` from `4d5ba482d`. Design only: no firmware code, no radio, no build. Each answer says what it rests on: **read** (in the code or a report), **counted** (measured here), or **not known**.

**Verdict.** The hardware side looks able to do it: the USB-A port has its own controller, today's image already runs it for a keyboard, and the stock bootloader reads sticks on it. Nobody has yet seen a stick under our firmware, and the port's current limit is not known. RAM is no problem. Flash is tight: the file system and stick driver take about 12.8 KB, today's image has 18.3 KB to spare above its floor, and the next release's image had none when last counted. ST's read and write calls can't be used as they are, because one bad stick could hold the radio until its watchdog restarts it.

## 1. Hardware

| Question | Answer | Rests on |
|---|---|---|
| Controller and pins | OTG_HS (`0x40040000`) on its built-in full-speed PHY, PB14 and PB15, AF12. Every stick runs at 12 Mb/s | read: `usbh_conf.c`, `docs/pin-map.md`, `usb-stick.md` §3 |
| The computer's port | the other controller, OTG_FS on PA11 and PA12 | read: `docs/hardware-reference.md` |
| Both at once | yes by design: `main.c` starts both, and the full image holds both | read; not seen on a radio |
| What powers the port | no switch pin is known. The bootloader's power routine and ours only wait 200 ms, and the bootloader read a stick on 5 and 7 Dec 2026, so the port has power while the bootloader runs | read; under our firmware not known |
| How much current | not known: no part or limit is in our docs. The factory stick asks for 100 mA | test 3 |
| Keyboard and stick together | no. The library has no hub support, so it is one or the other | read |

**A restart with a stick in.** `docs/install.md` records the bootloader going to its update screen with a stick in and no key held (5 Dec 2026). `usb-update.md`, `stock-firmware.md` and `hardware-reference.md` say it looks only with the key held. This design takes the record from the radio as right. It follows that any restart with a stick in, by a fault, the watchdog or a cable update, may leave the radio on that screen until someone is there. `FW-NEW.bin` on the stick would be installed again.

**To try at the radio**, receive only except test 8. Tests 1 to 4 need no new image.
1. Seen: turn the radio on, wait for the main screen, then put a FAT32 stick in. Read `hUsbHostHS` with `tools/swd/run.py symbol ELF --sym hUsbHostHS`, twice, a second apart. First byte 12: the stick was read and refused because it isn't a keyboard, which is the pass. 0: nothing seen. 5: stuck while being read.
2. Both ports: the same with the USB-C cable in, CAT and audio running on the computer. CAT still answers and the audio has no gaps.
3. Current: a USB meter between port and stick; note volts and mA, idle. Without a meter, the bench supply's log with the stick in and out (Aram has one).
4. Noise: note the noise level on 40 m, 20 m and 2 m with the stick out, then in. Again with job 1's image while it reads.
5. Speed (job 1's image): 1,000 single reads across the stick, then ten minutes of writing 24,000 bytes a second, on three makes of stick. Note the median and worst time, the CPU left free and the longest main-loop pass.
6. Pulled out: pull the stick during a write, five times. The radio carries on; then `fsck.fat -n` on a computer.
7. Restart with a stick in that has no `FW-NEW.bin`: what the screen shows, and whether pulling the stick starts the radio. You there, with the ST-Link connected.
8. Keyed (lowest step, a ham band, under the TX rules): key up during a read, then during a write. The longest keyed main-loop pass is no longer than without a stick, and the transfer carries on after.

## 2. Budget

**Flash, counted.** Compiled alone with the radio's processor flags and linked with unused code dropped, without LTO. The USB host core is not in it, since the image has it already.

| Build | Flash | Note |
|---|---|---|
| Read and write, long names, `-Os` | about 12.8 KB | the choice; 15.2 KB at `-O2` |
| The same with 8.3 names | about 10.0 KB | names from UTC don't fit in eight letters |
| The same plus exFAT | 3.6 KB more | and 0.7 KB more RAM |

`space-study.md` has 19.8 KB for the same parts and `js8-words-2.md` 5,752 bytes for reading only; the options differ. Our own code on top (recorder, pictures, backup, page, link) is not counted: each job reports its size.

**Room, counted** on the full image of the merge check at `9b1f246ca` (master with #405): about 83,800 bytes free in bank 1, floor 65,536, so 18.3 KB to use; about 14,100 in sectors 8-9, floor 4,096, so 10.0 KB to use. The next release's image had 30,780 bytes free in bank 1 when flash-room-6 counted it, which is under the floor. So 1.1 needs more room first, for example the 256 KB that `js8-words-2.md` expects from #300. FatFs runs only in the main loop, so it may live in sectors 8-9; it calls its disk functions through a table, which needs their names in `tools/bank2-addr-allow.txt`.

**RAM, counted.** FatFs takes 564 bytes for the stick, 560 for each open file, 512 for a long name and 332 for a folder listing: 2.5 KB with two files open. These and the file task's stack (4 KB to start with; its real use to be measured) fit in the 29,184 free bytes of `sram1`. The recorder's buffer goes in SRAM4: 64 KB, no user today, the first 1 KB left alone for the bootloader's mark. That holds 2.7 s of recording. SRAM4 has not been tried on the radio. The instant replay idea wants it too: replay has it while no recording runs, and reads the recording's file while one does.

**What blocks, and for how long** (read, unless it says otherwise)
- ST's read or write call loops until the stick answers, for up to 10 s for each sector asked. Eight sectors could be 80 s. The watchdog restarts the radio after about 32 s in receive, and the stall guard after 1 s keyed.
- Plugging anything in holds the main loop for 300 ms, then 100 ms more. **This is in today's image**, for a keyboard too: PTT let go in that time is acted on late, and 250 ms without an SWR reading trips TX. Not tried on the radio. Job 1 takes these waits out.
- A sector is 8 packets of 64 bytes plus the command and the answer; at most 19 such packets fit in a millisecond. How long sticks take on top is not known (test 5).
- Receive audio is not held up: it runs at interrupt priority 0 and the stick at 14. FreeDV and noise reduction run below the stick, at 15, and could be. While a stick is busy, ST's interrupt handler asks again at once each time, an interrupt per try; the load is not known (test 5). Job 1 asks once a millisecond instead.

**The way round it: a file task.** FatFs waits inside its calls, so it gets a small stack of its own. The main loop hands it at most 2 ms a pass (a starting value) and takes the processor back whenever the stick is busy. It is never entered from an interrupt. Knob, PTT, screen and links carry on however slow the stick is, and a stick that says nothing for 2 s is marked as failed. On a computer the same code runs over a disk image.

## 3. The files

Everything lives in one folder, `OPENPMR`. The radio creates nothing else in the stick's top folder.

| Folder | File | Format | Size |
|---|---|---|---|
| `REC` | `20261224-101500Z-7074.0-USB.wav` | WAV, 12,000 Hz, 16-bit, mono; a new file each UTC hour | 86.4 MB an hour; 32 GB holds 370 hours |
| `CLIPS` | the voice keyer's clips, which are lost at power-off today | WAV, 8,000 Hz, 16-bit | 57.6 MB an hour |
| `PICS` | `20261224-101500Z-14230.0-M1.png`, and `-FAX` | PNG, not compressed, a row at a time | Robot 36 230 KB, Martin M1 and Scottie S1 246 KB, PD120 952 KB, fax at 120 lines a minute 13 MB an hour |
| `BACKUP` | `20261224-101500Z-PMR171.json` | the app's own backup format, settings and channels | not counted |
| `LOG` | contacts, stations heard, JS8 text by day | ADIF, CSV, plain text | small; not counted |
| `JS8` | `WORDS.BIN` | §4 | 8.4 MB |

- **Names.** The radio's clock, set by GPS or the app, in UTC. With no clock set, `NOCLOCK-0001` and up. A backup's name and contents carry no serial number, so it can be shared.
- **Sticks.** FAT32 or FAT16, 512-byte sectors, the first partition or none, as the bootloader reads them. Anything else shows "Needs FAT32: format it in the app". The radio never formats.
- **Pictures.** A PNG's height and checks are filled in as it grows, so a picture cut short should still open; the job tests that in several programs. One row is held in RAM.
- **Full.** Checked before a start. A recording stops and closes properly with 10 MB left. A backup that doesn't fit is refused before it starts.
- **Slow.** When the buffer overflows, silence of the same length goes into the file, so its times stay true, and the screen says how much was lost.
- **Pulled out.** The file's length and header are brought up to date every 10 s, so a recording loses at most about its last 13 s. The page says "Stick pulled out". Nothing is written to the next stick until it has been read afresh.
- **Write-protected.** Found when the radio makes its folder. Words, playing and restoring still work; the rest says "Read-only stick".
- **Never a half backup.** Written as `.tmp`, closed, opened again, read back and checked, and only then given its name. An older backup is never overwritten. A `.tmp` left in `BACKUP` is deleted next time. FAT keeps no journal, so a stick pulled in the middle of a write can still damage itself; the page has "Take out safely" for that.
- **What a backup leaves out.** Crypt keys and passphrases, and the unit's calibration. A restore checks the model and the checksum, lists what would change, and skips TX settings unless you tick them, as `docs/protocol.md` has it for the app.

## 4. JS8's words

- **File.** Record n is word n of JS8Call's 262,144, 32 bytes each, after a 512-byte header with a version and a checksum. One word is one read. FatFs's fast seek keeps the file's place table in RAM, so a split-up file costs no extra reads.
- **Few lookups.** With 13,900 words in flash, a message needed 0.23 reads on average and 3 at most in the test messages (`js8-words-2.md` §4). The radio has 15,600 now.
- **Time limit.** The decoder never waits for the stick. A word the radio doesn't have goes on a list of 32 and shows as "?" at first. The file task fetches it and the line is drawn again. The message to the app is held for at most 1 s for its words, then goes out as it is; JS8's shortest slot is 6 s. If test 5 finds a read slower than about 300 ms, a message with three missing words misses that second and keeps a "?" in the app only.
- **No stick, a pulled one or a bad file:** today's words and "?", with no wait. While keyed, lookups wait for receive.
- **Sending** keeps the list in flash: finding the best pieces takes many reads a word.
- **Where the file comes from.** The app builds it from JS8Call's list (GPLv3, credited in the file and the app) and puts it on the stick at the computer, as it does `FW-NEW.bin`. It is never committed.

## 5. What you see

- A new app, FILES, in the Apps grid (MENU). No key and no hold changes, as you asked on 2 Dec 2026. The keys work as in KEYER: the knob moves, a press chooses, 1 to 4 are the actions, MENU held goes back.
- Rows: Stick (name and room left, or why it can't be used); 1 Record, with time and size; 2 Recordings, a press plays; 3 Back up now; Restore; JS8 words (full list, or the radio's); Save pictures (on); 4 Take out safely. Deleting asks first and reaches only `OPENPMR`.
- The main screen shows REC while recording. A recording leaves out your own TX. A stick holding `FW-NEW.bin` shows "This stick holds an update: take it out before you turn the radio off".
- Recorded messages and clips are read into the keyer's own memory (30.7 s) before a key-up, never from the stick during one. Received audio is still never sent.
- The app over the link: the stick's state, a file list, fetch, put and delete, inside `OPENPMR` only. Put and delete need control and are refused while keyed. Pictures, logs, clips and backups are quick to fetch. An hour's recording takes 3 hours at Bluetooth's 8 KB/s, so the app says to use USB-C or carry the stick over; the USB-C speed for this is not known. Message numbers come from the coordinator's list; none is taken here.
- The stick does not appear on the computer as a drive through the radio: two machines writing one FAT disk would damage it.

## 6. The jobs, one agent each

| # | Job | On a computer first | From the radio |
|---|---|---|---|
| 1 | `usb-port`: no waits when something is plugged in, keyboard and stick both known, reads and writes a step at a time with a short limit, nothing begun while keyed, two drives at most on a stick (ST's code has no cap), the class search stopped at the last class | a made-up stick: slow, silent, stalled, pulled out, four drives | tests 1 to 5 and 8 |
| 2 | `stick-files`: FatFs, the file task, folders, names, every refusal, `.tmp` then rename | a disk image from `mkfs.fat`, cut after every single write, checked by `fsck.fat` | tests 6 and 7 |
| 3 | `stick-js8`: the word file, its maker in the app, the lookups | the 732 test messages over an image: no "?" | a day's JS8, receive only |
| 4 | `stick-backup`: backup and restore, and the FILES page | the app reads the radio's file and the radio reads the app's; the page in panelsim | back up, change ten things, restore |
| 5 | `stick-rec`: recorder and player | an hour of made-up audio, times checked to the sample | a one-hour recording while you use the radio |
| 6 | `stick-pics`: SSTV and fax | the core tests' pictures, opened by other programs | one picture off air |
| 7 | `stick-link`: the messages and the app's page | the app against a stand-in radio | list, fetch and put over USB-C and Bluetooth |
| 8 | `stick-log`: contacts, stations heard, JS8 text | the ADIF read by a logging program | an evening's use |

Jobs 1 and 2 can run side by side once they agree on two calls, read a sector and write a sector. The order of 3 to 8 is yours (words, backups, recorder, log), with pictures and the app between. Tests 1 to 4 come before any job. If the port doesn't see a stick, everything but job 2 stops there.

## 7. What it must never do

- Send a new command to the stick from the moment a key-up is asked for until receive is back. A packet on its way finishes; the rest waits in RAM. Whether every stick accepts such a pause is not known (test 8); one that doesn't gets the command again after TX.
- Hold the main loop for longer than its share, keyed or not.
- Write the radio's flash. A restore goes only through the settings and channel stores (sectors 10-13). Sectors 0, 14, 15 and the EEPROM have no path from this code, and the layout check fails a build that adds one.
- Create, copy or rename any file to `FW-NEW.bin`, in any case of letters, or put a file in the stick's top folder; the link's put is refused the same way. A copy of the firmware goes in `OPENPMR` under another name.
- Key TX, or send a recording of received audio.
- Put keys or passphrases on the stick.

## Questions, yes or no

1. FAT32 and FAT16 sticks only, no exFAT? **Yes**: the bootloader can't read exFAT either, and the app formats sticks. If you say nothing: yes.
2. With a stick in, should the radio refuse a restart or a cable update asked for by the app, and say "Take the stick out first"? **Yes**: it could be left on the update screen. If you say nothing: yes.
3. Recordings at 12 kHz, 16-bit (86.4 MB an hour), a new file each hour, your own TX left out? **Yes**: any program plays them, and FT8 programs can decode them. If you say nothing: yes.
4. Backups without your crypt keys, and restores that skip TX settings unless you tick them? **Yes**: a lost stick then gives nothing away. If you say nothing: yes.
5. FILES in the Apps grid, with recording started only from its page and no key changed? **Yes**, a key can come later. If you say nothing: yes.

Next: the answers; tests 1 to 4 at the radio; then briefs for `usb-port` and `stick-files`. Docs that disagree on the bootloader and a stick at power-on: `install.md` against `usb-update.md`, `stock-firmware.md` and `hardware-reference.md`; test 7 settles them.
