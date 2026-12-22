# revert-stock: going back to the stock firmware from the app

Brief `revert-stock` (22 Dec 2026). Branch `revert-stock`, from `origin/master` 845abc2b. No radio, no key-up, no firmware build.

## Measured (local copies, sizes and addresses only; nothing stock in the repository)
- The maker's update files kept locally: PMR-171 V3.7.6, 1,134,380 bytes, last byte at 0x08134F2B; the file on the stick that came with this unit, 1,127,552 bytes, last byte at 0x0813347F; TBR-119, 1,134,380 bytes; Q900, 1,134,372 bytes. All four end in sector 9, with stack pointer 0x2407FFF8 and a reset vector inside the file.
- Measured again in round 2 (sizes only): the PMR-171 V3.7.7 file kept locally is 1,369,200 bytes, last byte at 0x0816E46F, in sector 11. It does not fit sectors 1-9, so this path refuses it (`checkImage`, then the writer's BEGIN check). The four files above are the ones that fit.
- The unit's flash backup: sectors 0-9, 14 and 15 hold data, 10-13 are blank. Its app ends at 0x0813347F and equals the stick's file byte for byte.
- The TBR-119 file and the PMR-171 V3.7.6 file are the same size and differ in 3 of 277 4 KB blocks (Q900: 221). Size and shape can't tell the models apart.
- Words in every stock file that fall in 0x08140000-0x081BFFFF (sectors 10-13): 15. In Hz that range is also 135.53-136.05 MHz, and 136 MHz is a band edge, so the count can't say whether the stock reads sectors 10-13: not known.

## Design
1. **Where the image comes from.** The person's own file: the maker's update file (FW-NEW.bin) for the model, a copy of sectors 1-9 (1,179,648 bytes), or a whole 2 MB flash read made with an ST-Link, cut to sectors 1-9.
2. **Recognition** (`web/stockimage.js`). Only by size and SHA-256 against a list of the maker's releases, each tied to one model (HELLO_ACK's model id). A file must equal an entry's size; a copy or a flash read must hold an entry's bytes from its start (the stick leaves up to 31 stale bytes after the file's end; they aren't written). A match for another model is refused by name, anything else is refused. A match must also pass `checkImage` (stack pointer, Thumb reset vector inside, end inside sector 9). The list ships empty until question 1 is answered, so today every file is refused.
3. **How far.** Sectors 1-9: every file measured but V3.7.7 ends in 9, so the writer's update guard (1-9) holds it unchanged. No stock-image mode in the firmware and no guard change; sectors 0 and 10-15 and the EEPROM stay out of the writer's reach. A file past sector 9 is refused by `checkImage` and again by the writer's BEGIN check.
4. **The writer** (`docs/serial-update.md`): the backup of the running OpenPMR first (the way back, by stick), BEGIN with the list's model stated (the writer refuses another model) and the variant not stated, then the radio's 5 s notice, sector 1 erased first, chunks with CRC-32 and read-back, SHA-256 before the vectors, vectors last, the whole image hashed again, the reboot mark, the reset. Every refusal (TX, TX waiting, battery, floor, model, image) holds as it is.
5. **The end.** The stock firmware has no open protocol, so the page can't check it after the restart. The writer's done state, with the job's size and SHA-256, ends the job and clears the mark (`stockDone`). If the link goes after UPDATE_END and nothing answers, the page says how to tell (the stock starts, or the radio switches off) and keeps the mark.
6. **A cut or a failure.** As the serial update: a cut before word 0 leaves a radio that switches off at power-on; the stick (FW-NEW.bin, `docs/install.md`) or the ST-Link puts an image back. Sector 0 is never touched.
7. **What the stock finds.** Sector 14 (its channels and settings) as it left it: OpenPMR never writes 14, and a stick install of OpenPMR erases only up to its own last sector. Whether an ST-Link install of OpenPMR wrote 14 depends on the range used: not checked here. Sectors 10-13: OpenPMR's store, left as it is (question 2). The EEPROM calibration: untouched.
8. **Part 2: the stock backup written back over the stock CAT.** Designed in `docs/reports/stock-backup.md` § Part 2: 0x53 model check, a fresh "before" read saved first, channels by 0x40 and 0x43 with a read-back, 0x43 never above channel 255, settings only through a per-byte table of setter and value proven on a stock radio, 0x1D never sent, untraced bytes never written. It writes only what the backup holds, through the stock's own commands: never flash, the EEPROM or calibration. Not built: each setter row needs a stock radio run.
9. **What the person sees** (radio on OpenPMR, connected, control taken): Update the radio › step 1 backs up › open "Go back to the stock firmware" › pick the file › the page names it ("FW-NEW.bin is …") or says why not › "Write the stock firmware" › a confirm naming the stick as the way back › the radio's 5 s notice › erasing, writing, checking › "Done … press Disconnect". Later, part 2 offers the stock backup file.

## Questions for the owner
1. May the app carry the size and SHA-256 of each maker's release it accepts (PMR-171 V3.7.6 and the stick's file now; TBR-119 and Q900 when those models come)? A hash holds no stock bytes, but it is taken from the maker's files. Recommend yes. If no answer: the list stays empty and every file is refused.
2. Should OpenPMR erase its own store (sectors 10-13) before the stock image goes on, so the stock finds them blank as it left them? Recommend yes: whether the stock reads them is not known. If no answer: they stay, and a later reinstall of OpenPMR finds its settings. Needs a new request; the store's guard already allows 10-13.
3. Should a well-formed file the list doesn't know be written after a second confirm? Recommend no: TBR-119 and PMR-171 files differ in 3 blocks, so a wrong model's file can't be caught any other way. If no answer: refused.

## Built
- `d205b20c`: `web/stockimage.js` (new); `web/serial-update.js` stock mode (`stock: true`: done ends the job, `STOCK_LOST` when the link goes after the end); `web/dfu-ui.js` and `web/index.html` ("Go back to the stock firmware" in the update panel); `firmware/test/test_fwwriter.c` `test_stock_size` (a 1,134,380-byte made-up image with the model stated: only sectors of 1-9 erased, 0 and 10-15 untouched; another model refused, nothing erased). No firmware source changed.
- Failing before: the new test "back to the stock firmware: the writer's done ends it" against master's `web/serial-update.js` (845abc2b) fails with "The radio hasn't come back after the update"; it passes on d205b20c. `stockimage.test.js` and `test_stock_size` are new tests of new or unchanged code, so no failing run before them.
- Defaults chosen: the list empty; the variant not stated; the mark kept when the end isn't seen. No dependencies added, no permission changes.

## Checks (on d205b20c)
- `node --test web/test/stockimage.test.js web/test/serial-update.test.js`: 22/22 pass.
- `build/test_fwwriter`: ok, 587 checks, 0 failed (4,228 power cuts, 137 link drops).
- Not run here: the full web suite, web-smoke and the host suite (the merge-check queue runs them).

## Left
- Question 1's entries in `KNOWN` (the coordinator computes them from the local copies), question 2's store erase.
- `.github/CODEOWNERS`: `web/stockimage.js` beside `web/serial-update.js` (a rules file, so left to the coordinator).
- Docs made out of date: none; `docs/install.md` could gain the way back.

## Device steps (each with the owner's OK and an SWD backup first; no key-up)
1. With a filled list: write the maker's file over USB from the app; the stock starts; note whether its channels are as it left them.
2. Over Bluetooth, the same.
3. Cable pulled mid-write: Continue finishes it.
4. Back to OpenPMR by stick, and its settings in 10-13 as question 2 decides.
5. After step 1, with setting 409 on: the page makes no reopen (no RTS rise) until Connect is pressed by hand.

## Round 2: Aram's review at 5c97159e (22 Dec)
Brief `revert-stock-2`. The brief says "once a stock write starts"; the code needs the page to reopen the port for the hand-over to the writer, and the stock can run only after the vectors, which come after UPDATE_END, so the hold starts at the stock job's UPDATE_END (Aram's own fix point).
- High, port reopened after the stock restart (`482bc0ea`): `relink.js` `hold()`/`free()`; while held, `reconnect`, `comeBack` and `rejoin` do nothing. `serial-update.js` holds just before a stock job's UPDATE_END (and on a DONE seen first), `link()` then never reopens (it throws `STOCK_LOST` at once), no HELLO again, and `stockDone` closes a link that stayed up (Bluetooth) with no BYE (`Session.close({ bye: false })`), which lowers DTR and RTS. Only Connect pressed by hand (`app.js`) frees it. A page reload also clears it: nothing reconnects on load, as far as the code shows.
- RTS and DTR on an open: the page makes no open while held. A Connect by hand opens as before (`link.js`: the open raises DTR and RTS, then the page sets RTS low and DTR on). Not built: DTR low, or no open pulse, on a Connect after a stock write; whether Web Serial can open without the pulse, and whether DTR reaches anything on the stock, are not known.
- Medium, stale stock mark (`482bc0ea`): `dropStale(s)` drops a stock mark when the radio answers as OpenPMR and its writer says idle. `resume()` (Continue) asks it first and says the write was dropped, with no UPDATE_BEGIN; `backup()` asks it, so Back up works again.
- Medium, one gate (`482bc0ea`): `stockimage.js` `match()` (any model); `SerialUpdate.write` refuses a listed stock image unless `stock: true`, and with `stock: true` refuses anything not listed for the connected model (its own gate, the model taken from the list); `dfu-flow.js` `Flow.write` (ROM path) and the "use another file" picker refuse listed images. While `KNOWN` is empty no file is listed, so these refusals catch nothing yet; the stock button refuses everything.
- Medium, V3.7.7: measured above. Proposal: keep refusing it here (today's behaviour) and name the stick, in `recognise()`'s words and the panel's hint. A writer stock mode up to sector 11 (never 0, 14 or 15) would change no rule in `CLAUDE.md`, but it erases sectors 10-11, where OpenPMR keeps its store today, and needs firmware and `test_fwwriter` changes; not built, waiting on the owner's questions 46-48 on #290 as asked.
- Low: `checkKnown()` (size 8 to 1,179,648, 64 lowercase hex, u8 model, a name, no hash twice) with a test that `KNOWN` passes; the done text no longer promises the stock's channels; tests for `STOCK_LOST`, a missed DONE, the stale mark then reinstall, no reopen after the stock job's end, and the gate (`33a3f113` makes them run on a page without the hold).
- Failing before: the four new serial-update tests run against 5c97159e's `web/*.js` all fail (held: "the port is held"; missed DONE: no hold words; stale mark: no drop; gate: "Missing expected rejection"); the three new stockimage tests fail there too (no `checkKnown`, no `match`, no V3.7.7 words).
- Checks on 482bc0ea: `node --test` serial-update, stockimage, relink, dfu, link-serial, session, native-transport: 87/87 pass. On 33a3f113: serial-update 22/22 pass. Writer unchanged, so `test_fwwriter` not run. Not run: the full web suite, web-smoke, the host suite (the merge-check queue).
- Left for the next review: `index.html` loads `stockimage.js` after `serial-update.js` (both look it up lazily, so it works); `.github/CODEOWNERS` for `web/stockimage.js`.

Next: the owner's answers, then the coordinator fills `KNOWN` (it must pass `checkKnown`) and runs step 1.
