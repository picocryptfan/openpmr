# confirmlocal-2: updates from the app need no key on the radio: a 5 s notice that a key there cancels

Agent: pmr171-dev, Opus high (the path that rewrites the firmware). Call budget 40, hard: 4 for reading, 18 for the code and tests, 14 for the checks, 4 for the report. Each build 3-6 min on a quiet machine, panelsim about 5 min; the machine is busy (a Tauri build), so the build guard may wait: run each detached and wait in calls of at most 280 s. Written 6 Dec 2026 04:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Carries on from confirmlocal-1 (read `docs/reports/confirmlocal.md` and brief -1 first). The owner (6 Dec 2026): "Im not sure if i like that feature if our goal is also to be able to use the radio 100% remotely". Done in -1: a link's KEY can't answer, cancel or run out either update question (ERROR 7 while up), the SWD key word at 0x38000020 and the `key` row. Branch `confirmlocal`, main d850bdd4, fork 52791fca (not yet compiled).

## What to do

1. **The notice**: FW_UPDATE (ROM path) and UPDATE_BEGIN (serial path) from the link that holds control go ahead without ▶. The radio shows a notice page instead of the question (who asked, what happens next, "any key on the radio cancels", the seconds left) for a named constant of 5 s, then proceeds as ▶ does today; any physical key in those 5 s cancels and answers the link with today's "no" refusal. All guards stay (TX, a send waiting, battery, model). Link keys stay refused while it is up (from -1).
2. **The setting**, if the settings table takes one without changing the store's format: "Confirm updates on the radio", default off; on gives today's ▶ question. If it can't, leave it out and say why.
3. **The app's words**: in `web/`, the update flows' "press ▶ on the radio" step says the radio shows a notice for 5 s and a key there cancels (both flows; their tests updated). Another job (fwlib) is changing the flows' first step (the firmware list): touch only the confirm step's lines.
4. **Tests**: host tests of the notice (proceeds after 5 s, a physical key cancels, a link key is refused, the guards), panelsim scenes for the notice on each path (replace the ▶-question scenes, or keep them under the setting), and `node --test web/test/`.

## Leave alone

As brief -1: the store's format, the writer program, `fwwriter.c`, the release name, TX Lock's and the TX range's defaults; sectors 0 and 10-15, the option bytes and the serial EEPROM never erased or written by anything added; no device, `openocd`, USB serial port or key-up; not `STATUS.md`, `docs/status-archive.md` or `docs/tester-guide.md`. Every test, simulator and runner through `tools/capped.sh`. A program that crashes once is a finding. Stop every run you start, and check by working folder that nothing of yours is left. Scratch under `$CLAUDE_JOB_DIR/tmp/cl-*`.

## Checks

Found by searching the build files and check scripts for `oproto_glue`, `fwupdate`, `uikeys` and `serupd`:
- by name: `test_fwupdate`, `test_serupd`, `test_uikeys`, `test_keys`, `test_oproto` and any new test; `python3 -I -m pytest -q tools/swd -k "key or rom_dfu"`;
- `~/Work/.venv/bin/python -I tools/panelsim/check.py`: rc 0, every scene passing, with the count;
- `node --test web/test/`: rc 0, with the count;
- `tools/build-uhsdr.sh firmware-pmr171`: warnings 37, bool order 0 failing, flash guard passing; `tools/check-pmr171-layout.sh` on its ELF.

Commit and push after each step, in both repositories where both change.

## Report

Add a "confirmlocal-2" section to `docs/reports/confirmlocal.md` (the whole file at most 30 lines): the notice, the setting or why not, the app's words, the tests, scenes and checks with results, Next. Commit it alone. Push both repositories. Hand back at most 4 lines.
