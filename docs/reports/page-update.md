# The radio's firmware, updated from our page inside Dashboard (29 Dec 2026)

Briefs: page-full-5, then page-full-6 (the proof written, not run), then page-full-7 (the proof run, and what it found mended). Design: `page-full.md`, "The update: the connector writes, not the page". No radio and no Dashboard was used.

## Built
- **The writer**, `app/link/src/update.rs`: checks the image, keeps it with a note, writes it over a port of its own, checks the radio after the restart. Tests with a made-up radio in `update_tests.rs`.
- **The connector**, `app/connector/src/firmware.rs`: the page's words, the start, `busy`, what is said, carrying on at the next start, finishing with nobody there. `build.rs` takes the maker's releases from `web/stockimage.js`.
- **The page's words** are at the top of `firmware.rs`. `{"up"}` has `writes` true where this connector can write; also with `up` false, when the radio's own writer waits for a firmware.

- **The page** (page-full-6, `fc5711ff2`): `byConnector` in `web/serial-update.js` hands the image over in place of `begin` and `drive`; `backup` and every check in `write` stay. It goes over right after the backup, since a start needs a finger of the last second. A page opened meanwhile follows (`follow`). Nothing shows it yet: Next, 3.
- **The simulated radio** (page-full-6): `app/connector/tests/writer.c` is the firmware's own `serupd.c`, `fwwriter.c` and `fwprog.c` on a made-up flash; `Flash` in `sim_radio.py` calls it, with the port gone and back under another name at both restarts. `run.py` has three new cases: `firm_writes`, `firm_refused`, `firm_deaths`.
- **The model number:** 6 is right (`FW_MODEL_PMR171`; the firmware's HELLO_ACK sends `pmr171_rfpath_model`). The connector's list and the simulated radio said 1 and now say 6. The number 1 is the channel store's own (`CHANSTORE_MODEL_PMR171`).

## The guards, and where each is
| Guard | Where |
|---|---|
| Size, SHA-256, a startable image, the model mark, sector 9 or 11, a stock file only from the list and only as one | `update::check`, at the start and again before each UPDATE_BEGIN |
| Never sectors 0 and 12 to 15 | offsets count from sector 1 and `MOST` ends with sector 11; in the radio, `fw_guard_sector` and `fw_guard_range` |
| A finger | `Page::touched_now`: down now, or less than 1 s ago |
| Nothing sends or could | `firm_write`: the state, a held key, `Hub::in_way`. Not asked of the radio's own writer, which has no code that sends |
| Only this computer's cable, never with `--listen-only` | `Con::firm_folder`, by `whole()` |
| One writer at a time | `update::hold`, a locked file that goes with its program |
| The same radio after its restart | `update::place`, by the USB serial number |
| Nothing to a stock firmware | the note's `ended`, set before UPDATE_END; the connector ends itself after |
| No begin at a radio whose firmware runs, without a finger | `Writer::drive`: a kept update only compares there |

## Chosen here, where the design left it open
- The writer opens the port itself, after the hub has let go, so nothing else can be sent meanwhile.
- An image without a model mark is refused. The app asks instead, and can still write it.
- With the cable out, `busy` says `interrupt` true: ending the connector then harms nothing. With Dashboard gone it goes on 10 minutes at most, 1 minute with the radio out of reach.
- UPDATE_BEGIN goes out twice at most for each start of the connector, so a flash that fails is not worn.
- The two paragraphs for `design.md` were there already, so nothing was added.

## Found
- With the list at 1 every real radio was named, and its bands were taken, by the fallback to the first row (`Con::model`). The fallback stays, so a radio that says another number is still called a PMR-171 and gets its bands. Whether that is wanted for a TBR-119 or Q900 is open.
- `tools/usbctl/test_usbctl.py` and `web/test/dash-page.test.js` also have made-up radios that say 1. Not changed.
- The connector never said anything about a radio that is in its own writer: it now says that the radio waits for a firmware.

## Found by running it (page-full-7)
- **Mended in the connector, `529ced4cf`:** after an update that failed in the radio's writer, writing again ended at once with the old failure. The writer says its state unasked at a HELLO, and that was read as the answer to the new start. Now the answer is the one with the question's number. New test: `a_radio_whose_last_update_failed_is_written_again`.
- **Mended in the connector, `0827a3766`:** at a normal restart of the radio, Dashboard could read that the cable is out or that the OpenPMR app holds the port. Now that is said after 5 s out of reach.
- **Mended in the simulated radio, `81db7c61e`:** it had UPDATE_GET as 0xBC, which is UPDATE_END. The right number is 0xBF; the connector had it right, and so has `page-send`. This report's Next had the wrong one too.
- **Mended in the cases, `81db7c61e` and `f22d7ee32`:** the finger was never lifted between two starts, and a row could read an older row's ending.
- **Mended in the web tests, `457dc7e79`:** the made-up windows of `serial-update.test.js` (5 failures) and `ask.test.js` (6) had no `link.js`, which `update-ui.js` reads since `fc5711ff2`.
- **The channels CSV (`webview.py`, six rows), `ec33e6522`:** two causes. The test read the file with CRLF turned into LF. And the page counted every row of its own CSV as changed: a row says "no DCS" where this radio lists no DCS, and it can't hold the radio's own bytes. On a radio every row would have been written again. Now a row that says the same is no change (`overStored` in `channels.js`), with a test.
- `mut6.py` would have tested the wrong code: its files had the commit's time, so cargo could keep the build of the copy before. `mut7.py` beside it gives them new times.

## Tests
- `run.py --only`, connector and tests of `0827a3766`: `firm_writes` 24 right, 0 failed; `firm_refused` 23 right, 0 failed; `firm_deaths` 45 right, 1 failed: the second write after a failure, mended since in `529ced4cf` and **not run again yet**.
- The link's `update::` tests on `0827a3766`: 11 passed. The twelfth, and the code of `529ced4cf`, are **not built yet**.
- Web tests, one file at a time, on the sources of `457dc7e79`: serial-update 58, ask 14, channels 16, settings 31, watts 12, dash-page 9, dash-update 6, dash-files 5, chan-steps 5, reconnect-dfu-guards 5; 0 failed.
- `tools/capped.sh` hands on PATH and HOME alone: a CARGO_TARGET_DIR goes behind it, with `env`. Ask the program for its `--version` before a run.
- Not run: `webview.py` with the mends, the link's other tests, `needs.rs`, `run.py` whole, the 16 broken copies.

## Not known
- How long the system waits at a logout before it ends the connector for good.
- Whether the radio's port keeps its serial number in its writer: by `docs/serial-update.md` the same descriptors, not tried from here.

## For the security reader, first
1. `update::check` and `Taker`: can an image be written that was not checked, or another than the one that was handed over?
2. `firm_write`: the order of its checks, and what can change between them and the first UPDATE_BEGIN.
3. `Writer::drive` with a kept update: can it begin at a radio whose firmware runs?
4. `run_out` and `ends`: can the connector be kept alive, or be ended with the radio half written?
5. `Line::answer` (new in page-full-7): the start and the last check take only the answer with their own number. Can an older or unasked word still pass for it?

## For the run on a radio (ST-Link wired, by the coordinator)
1. An update by the cable, then the same with the cable pulled at about a third, then with the connector killed.
2. The port's name and serial number while the radio's writer runs.
3. The stock firmware and back by the stick last, with the backup at hand.
4. How long the radio is out of reach at each of its two restarts: up to 5 s is not told as a cable that is out (`Times::quiet`).

## Next
1. **When the computer is free for heavy runs:** `~/.cache/tmp/page-mend/after.sh` builds, runs the three `firm_` cases, `webview.py`, the link's whole tests and `needs.rs`. Then `mut7.py build` and `mut7.py rows` (the 16 broken copies), and `run.py` whole.
2. **Open the page's way**, on `page-send`, which already lets FLASH_READ (0xBD) and UPDATE_GET (0xBF) by. In the page, the Update page and "Back to the stock firmware" are still hidden inside Dashboard (`AWAY_NEAR` in `nav.js`): they show only with `PageTransport.writes`. Then try the backup and the whole way in `webview.py`.
3. With that, and not before, the manual ("Inside Dashboard", which says the update doesn't work there) and the changelog. For both: "With the radio on this computer's cable, Update writes the radio's firmware from the page. Leave the radio on until it says it's done: it goes on if you close the page or Dashboard, and carries on by itself when the cable is back."
4. Not in any test: a wrong piece on the cable (only in the writer's own tests), another program at the port, and the way back to the stock firmware through the connector, which needs the user's own file.
5. The layout check's old list (`#ch-restore`) is left to `page-send`.
