# The radio's firmware, updated from our page inside Dashboard (29 Dec 2026)

Brief: page-full-5. Design: `page-full.md`, "The update: the connector writes, not the page". No radio and no Dashboard was used.

## Built
- **The writer**, `app/link/src/update.rs`: checks the image, keeps it with a note, writes it over a port of its own, checks the radio after the restart. Tests with a made-up radio in `update_tests.rs`.
- **The connector**, `app/connector/src/firmware.rs`: the page's words, the start, `busy`, what is said, carrying on at the next start, finishing with nobody there. `build.rs` takes the maker's releases from `web/stockimage.js`.
- **The page's words** are at the top of `firmware.rs`. `{"up"}` has `writes` true where this connector can write; also with `up` false, when the radio's own writer waits for a firmware.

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
- The connector's list of models has the PMR-171 as id 1, as the simulated radio says it. The firmware says 6 (`FW_MODEL_PMR171`). It works, because an unknown id is taken for the first row. The update uses the radio's own number. Not changed.
- The connector never said anything about a radio that is in its own writer: it now says that the radio waits for a firmware.

## Tests
- The writer, on the sources of `0ac8049f9`: 11 passed, 0 failed (`cargo test -p openpmr-link update::`), against a made-up radio in Rust: a cut link, a refused chunk, a lost UPDATE_END, a next start, a refusal, a leaving before the start, a stock firmware that must hear nothing.
- The connector, on the sources committed as `6e87678aa`: builds without a warning. `run.py --only` for `page_` 90 right, `rules` 30 right, `dash_tunes` 28 right, 0 failed. They show that what was there still works. **No test has written a firmware through the connector yet:** `firmware.rs`, `run_out` and the change to `ends` are built and not run.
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
Items 2, 4 and the rest of 5 and 6 of the brief. In this order:
1. **The simulated radio's writer** (`app/connector/tests/`). Build the real `firmware/fwwriter/fwwriter.c` as a shared library with a small C file beside it (a made-up flash, `fw_ops_t`, a log of the sectors erased and written) and call it by ctypes from `sim_radio.py`, so the rules are the radio's own. It needs model 6 and bits 28, 30 and 31 in HELLO_ACK, the 5 s notice, the port gone and back under another name at both restarts (name a symlink as the port in the settings: `open_port` follows it), and `updater` as its release name.
2. **`run.py`, a death at each step:** the page, the end of the input, `kill -9`, the cable, another port name, a wrong piece, a full disk, a second connector, another program at the port, SIGTERM. After each: the words, the flash compared with the image, sectors 0 and 12 to 15 as before, and that the next start carries on. Then `--listen-only` and the line from home: refused. Then a broken copy of each guard in the table above.
3. **The page.** `near_rule` in `page.rs` must let FLASH_READ and UPDATE_GET by for the backup, and `page_ack` bits 28 and 31; UPDATE_BEGIN, UPDATE_CHUNK and UPDATE_END stay refused, and `page_rules` in `run.py` has its own list to change with it. `SerialUpdate` in `web/serial-update.js` then needs a way to write that hands the image over in place of `begin` and `drive`; `backup` and the checks in `write` stay. Show Update and "Back to the stock firmware" only with `writes`.
4. The manual and the changelog, a line each, once the page has it. `run.py` whole, once.
