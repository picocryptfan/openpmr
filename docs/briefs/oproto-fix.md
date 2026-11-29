# oproto-fix: the review's fixes to the link's PTT path, its state machine as a host-tested module, the filter set and the spectrum's scale

Agent: pmr171-dev, Opus high. Call budget 60, hard: about 8 for findings 1 and 2, 16 for the state machine as a module with its tests, 6 for the glue notes, 6 for the filter set, 4 for the spectrum's scale, the last 20 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 23:29 UTC by the coordinator. Owner's rules: each TX key-up needs the owner there and their OK; TX stays inside what the filters and PA cover, and that bound is not a setting (`CLAUDE.md`). Owner's decision (29 Nov 2026 23:26 UTC): RTS PTT stays UHSDR's own menu item, off by default. Roadmap 51, 75.

## Why

`oproto-review` (`docs/reports/oproto-review.md`) found the fork's link safe for receive and listen-only tests, but not for key-ups from the link: a frequency set while keyed never meets the bound again, and nothing on the radio but the USB cable ends a link's key-up. It also found two ways the accept can carry over or be pressed by mistake. This job fixes those, moves the PTT state machine into a pure module with a host test, as `rtsrule` was, and finishes what `oproto-usb` left (`docs/reports/oproto-usb.md` § Next).

## Read only

- `docs/reports/oproto-review.md` (all: the findings, the host test plan, the device steps), `docs/reports/oproto-usb.md`, `docs/protocol.md` §5 and §6, `docs/reports/tx-fixes.md` and `docs/reports/tx-protect.md` (the TX entry, the watchdogs, the trips).
- `firmware/rtsrule/` (the module and test style to follow), `firmware/oproto/`, `firmware/txpolicy/`, `firmware/keys/`.
- Fork, branch `pmr171`: the glue the review names (`set_state`, `ptt_ask`, `ptt_watch`, `on_ptt_drop`, `Pmr171Oproto_Poll`, `Pmr171Oproto_Key`, `Pmr171Cat_UsbReceive`), `RadioManagement_ChangeFrequency`, `RadioManagement_HandlePttOnOff`, UHSDR's filter selection, its scope scaling; open by function.

## What to change

Worktree `~/Work/pmr171-wt/oproto-fix`, branch `oproto-fix` here, the fork at its `uhsdr/` on branch `oproto-fix` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`.

1. Finding 1: STATE_SET's RX and TX frequencies are refused while keyed, with the protocol's error (say which code). And in TX, `RadioManagement_ChangeFrequency` asks the TX policy about the new TX frequency and unkeys when it refuses, whatever moved it (the link, the encoder, CAT), so TX can never be carried outside the bound. Say whether the RF follows the LO in TX on this board, from the code.
2. Finding 2: the operator takes control back on the radio. While the link holds TX, a press of the radio's PTT or LEFT unkeys it and sets the link to listen-only (ACCESS sent, the screen says so); the page's repeats then key nothing, and control comes back only by a new request and a new accept. LEFT does the same at any time the link has control.
3. `firmware/opctl/` (new, portable C11, no allocation): the link's access, the prompt and PTT (`ptt_ask`, `ptt_watch`, `on_ptt_drop`) as a pure function of a struct and `now`, as the review's host test plan lays out, and the glue calls it. Inside it, with a test each: a HELLO resets access to listen (finding 3a); the port's openings are counted where the line state arrives, so a close and reopen between two polls is a close (3b); the prompt takes only a short press that began after it appeared, and a refused client can't bring it back for a set time (say the default and why) (4); after a PTT off the radio didn't ask for, PTT on is ignored until the client sends PTT off (5); the pre-check asks about the TX frequency in split (8).
4. The glue notes: the receive interrupt stamps each packet's tick and the keep-alive and the idle timeout use that stamp (6); once the port is claimed, every packet goes to our link until DTR falls (7); `docs/protocol.md` §5 says replies are dropped while the host isn't reading (9), and §6 gets the PTT rule from item 3.
5. The filter set: STATE_SET's filter width chooses UHSDR's nearest filter path for the mode, the way the stock CAT's filter command does in the glue, and STATE reports what was set.
6. The spectrum's scale: SPECTRUM's floor and step in dB from UHSDR's scope scaling instead of 0. If the frame can't say the values are relative to full scale rather than calibrated, say what protocol 1.1 needs and leave the layout.
7. `docs/roadmap.md` 51 and 75 point to the report.

## Tests

`make -C firmware test` with `firmware/opctl`'s suite: every case in the review's plan, and one for each fix in item 3. Items 1, 2, 4-6 are fork glue: say for each what a device run would show.

## Leave alone

No device, no `openocd`, no flashing. `firmware/txpolicy/` and the bound (call them, don't change them); `firmware/rtsrule` and RTS PTT's menu item and default. The protocol's frame and message layouts (only §5 and §6's wording). The stock CAT's wire formats. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py`.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Never commit build files (`.d`, `.Td`, `.o`, anything a build writes); if a build deletes a tracked file, say so and leave it.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin oproto-fix` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/oproto-fix.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/oproto-fix.md` (at most 50 lines): commits in both repositories, each finding with its fix and its test, the module's size on M7 -Os, the flash and RAM the image grew by, the device steps (the review's three, then the filter set and the scale), Next.

## After

The coordinator merges `oproto-fix` (fork first), then an Opus xhigh read of its fork diff against the review's findings before any key-up from the link.
