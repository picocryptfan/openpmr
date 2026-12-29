# The radio's firmware, updated from our page inside Dashboard (29 Dec 2026)

Briefs: page-full-5, then page-full-6 (stopped at its context budget, with the proof written and not run: see Next). Design: `page-full.md`, "The update: the connector writes, not the page". No radio and no Dashboard was used.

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

## Tests
- The writer, on the sources of `0ac8049f9`: 11 passed, 0 failed (`cargo test -p openpmr-link update::`), against a made-up radio in Rust: a cut link, a refused chunk, a lost UPDATE_END, a next start, a refusal, a leaving before the start, a stock firmware that must hear nothing.
- The connector, on the sources committed as `6e87678aa`: builds without a warning. `run.py --only` for `page_` 90 right, `rules` 30 right, `dash_tunes` 28 right, 0 failed. They show that what was there still works. **No test has written a firmware through the connector yet:** `firmware.rs`, `run_out` and the change to `ends` are built and not run.
- page-full-6: `web/test/dash-update.test.js` 6 passed, 0 failed, with a made-up connector. `writer.c` compiles without a warning and loads. **Not run:** the three new cases of `run.py` (they may have mistakes of their own), and the connector with model 6 isn't built: the build waited for a merge check until the job's budget was used.
- Not run: the link's other 222 tests (`road.rs` was touched: `open_port` came out of `cable`), `needs.rs`, `run.py` whole, broken copies of the guards, anything on the page.
- `tools/capped.sh` hands on PATH and HOME alone, so a CARGO_TARGET_DIR set before it is lost and cargo builds in `app/target`. A first run of `run.py` took an old program for that reason, and its 7 failures in `dash_tunes` and others were the old program's. Ask the program for its `--version` first.

## Not known
- How long the system waits at a logout before it ends the connector for good.
- Whether the radio's port keeps its serial number in its writer: by `docs/serial-update.md` the same descriptors, not tried from here.

## For the security reader, first
1. `update::check` and `Taker`: can an image be written that was not checked, or another than the one that was handed over?
2. `firm_write`: the order of its checks, and what can change between them and the first UPDATE_BEGIN.
3. `Writer::drive` with a kept update: can it begin at a radio whose firmware runs?
4. `run_out` and `ends`: can the connector be kept alive, or be ended with the radio half written?

## For the run on a radio (ST-Link wired, by the coordinator)
1. An update by the cable, then the same with the cable pulled at about a third, then with the connector killed.
2. The port's name and serial number while the radio's writer runs.
3. The stock firmware and back by the stick last, with the backup at hand.

## Next
1. **Build and run the proof.** In `app/`: `cargo build -p openpmr-connector` and `cargo test -p openpmr-link --no-run`, with a CARGO_TARGET_DIR of its own set inside `capped.sh` (`env ...`), then `run.py CONNECTOR HOME-TEST --only firm`. Mend what it shows, in the tests or in `firmware.rs`.
2. **Broken copies of the guards:** 16 of them are listed in `~/.cache/tmp/page-mend/mut6.py` on the owner's computer, never run. It wants the link's test program at `~/.cache/tmp/page-mend/p6/home-test` and works on the last commit.
3. **Open the page's way, once `page-send` is merged** (its job has the rules, so nothing was touched here). In `page.rs`: `near_rule` lets FLASH_READ (0xBD) and UPDATE_GET (0xBF) by, as reads and on the cable alone; `SHUT` loses bits 28 and 31; UPDATE_BEGIN, UPDATE_CHUNK and UPDATE_END stay refused. `READ` in `run.py`, and the bits that `page_whole` checks, change with it. In the page: the Update page and "Back to the stock firmware" show inside Dashboard only with `PageTransport.writes`. Then the backup and the whole way are to be tried in `webview.py`.
4. Not in any test yet: a wrong piece on the cable (only in the writer's own tests), another program at the port, and the way back to the stock firmware through the connector, which needs the user's own file.
5. The link's whole tests, `needs.rs`, `run.py` whole, `web/test/serial-update.test.js` and `dash-page.test.js`.
6. A line each in the manual and the changelog, once the page shows it.
