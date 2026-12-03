# olivia-glue-2: finish olivia-glue (the failing web test, the build lines, panelsim, the vectors)

Agent: pmr171-dev, Opus high (the protocol and the fork's settings). Call budget 24, hard: about 3 for reading, 6 for item 1, 4 for item 2, 7 for item 3, the last 4 for the report. Written 3 Dec 2026 14:23 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/olivia-glue-2`, branch `olivia-glue-2` in main (from `olivia-glue`, 62b67e1) and the fork (`uhsdr/`, from `olivia-glue`, 54e6759a). Read `docs/reports/olivia-glue.md` and `docs/briefs/olivia-glue.md` (what the job was asked). olivia-glue ran out of calls with these left.

## What to do

1. **The failing web test:** `node --test web/test/` fails 1 of 150: `web/test/olivia.test.js` 50, "find, send and run use the menu items and FT8_CTL mode 8", `OprotoError: FT8_CTL: {"mode":8}` from `checkValues` in `web/oproto.js` (502). FT8_CTL's mode range in the codec doesn't take Olivia's 8. Make the codec, the Python codec (`pmr171/` or wherever the protocol's Python side lives) and the vectors agree with `docs/protocol.md`'s FT8_CTL row and with the fork's value; if the protocol row doesn't say 8 yet, update it. All web tests passing, the protocol vectors passing.
2. **The build lines:** olivia-glue left `tools/build-uhsdr.sh firmware-pmr171-rx` and the layout check running; their logs are `$CLAUDE_JOB_DIR/tmp/og-build/rx.log` and `layout.log`. If its process (pid 1568249) is still alive, wait for it (check every 4 to 5 minutes, never `sleep`; stop it if it is still waiting after 20 minutes and build the rx image yourself). Quote both images' rc, warnings (count them as `tools/build-uhsdr.sh` prints them; olivia-glue's own count gave 0 against the 37 expected, so it was wrong) and bank 1 free, and the layout result line.
3. **Panelsim and `run-olivia`:** `python3 tools/panelsim/check.py` once (in the background, about 10 minutes, checked every 4 to 5 minutes) with olivia-glue's stubs: every scene passing. `make -C firmware run-olivia run-rsmp`, `make -s -C firmware check`.

## Leave alone

`firmware/olivia/` except a bug you find (say so), `pmr171_cwtext_glue.c`, `web/decoders.js` and `web/decoders-ui.js` (another job's), `firmware/datac/` and `firmware/arq/`, the TX path, the store's format beyond ids 667-668, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/o2-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

Builds only through `tools/build-uhsdr.sh`, one at a time (it waits for the shared lock). Commit and push after each item (`git push -q -u origin olivia-glue-2` the first time in each repository that changes).

## Report

Update `docs/reports/olivia-glue.md` in place: the build, layout, node, vectors and panelsim lines as they now stand, with an "olivia-glue-2" line naming the fixes and their commits; keep the file at most 30 lines. Commit it alone. Branch pushed. Hand back at most 4 lines.
