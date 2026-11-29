# oproto-review: an independent read of the link's PTT path before any image with it is flashed

Agent: pmr171-dev, Opus xhigh. Call budget 25, hard, read only: about 15 for the reading, 5 for the cases below, the last 5 for the report. Written 29 Nov 2026 23:16 UTC by the coordinator. Owner's rules: each TX key-up needs the owner there and their OK; TX stays inside what the filters and PA cover, and that bound is not a setting (`CLAUDE.md`). Roadmap 51, 75.

## Why

`oproto-usb` (master `276a70c`, fork `022d628d`) lets the web app key the radio over USB: the receive split, the RTS rule, the accept prompt, PTT through the TX check, the keep-alive and the port close. Only the RTS rule has a host test; the PTT path was checked by the build alone, and the prompt's keys come from the keys glue's "likely" map. A fault here keys the radio when nobody asked or leaves it keyed, so it gets a read that isn't the author's before any image with it is flashed.

## Read only

- `docs/reports/oproto-usb.md` (all), `docs/protocol.md` §6 (the keep-alive and the RTS rule), `docs/reports/open-protocol.md` § RTS rule, `docs/reports/tx-fixes.md` (the TX entry and the watchdogs), `docs/reports/tx-protect.md` (the trip, the timer).
- `firmware/rtsrule/`, `firmware/oproto/` (the keep-alive), `firmware/txpolicy/`.
- Fork at `~/Work/pmr171-open-source/uhsdr`, read only, check out nothing: the change is `git -C uhsdr diff 022d628d^1 022d628d`. Read all of it, then its callers and UHSDR's TX entry, open by function.

## What to check

For each case: the file and function, what happens, and whether it is safe.

1. Keying with no consent: a client before the accept; a refused client; a second client; an accepted client whose port closes and reopens (does the accept carry over?); RTS at open; DTR in CW (the change after a HELLO); FT-817 clone mode and the receive split; a packet split across USB transfers; a bad packet; the stock CAT's PTT and ours at once.
2. Staying keyed: the keep-alive lost (250 and 1000 ms against the main loop's real tick); USB unplugged or suspended (does the CDC say so, and how fast); a lost PTT off; the tab closed; the TX timer and the SWR trip with the link's PTT held (do they unkey, and does the held PTT key again after); the operator's PTT and the link's together (who ends the key-up).
3. The TX check: every link PTT goes through the same check and the bound; a frequency or mode set from the link while keyed can't move TX outside the bound.
4. Blocking: no send blocks the main loop; what happens when the CDC stays busy.
5. The prompt: what a wrong key map would do (could a wrong key accept?), and whether a stuck key, a CAT key or a link message can accept it.
6. Whether the PTT state machine can move into `firmware/` as a pure function with a host test, as the RTS rule did, and the cases that test would hold.

## Leave alone

No code changes, no builds, no device, no `openocd`. Your one commit is the report, in worktree `~/Work/pmr171-wt/oproto-review`, branch `oproto-review`. Commit nothing from `vendor/` or `swd/`.

## Done when

Report at `docs/reports/oproto-review.md` (at most 60 lines): the verdict (safe to flash as merged or not, and why); findings ranked, each with its severity (blocks flashing, fix before a release, or a note), its failure case and the smallest fix; the host test plan; Next. Run anything that can loop under `timeout`; stop your processes by pid.

## After

The coordinator writes the fixes into `oproto-fix` (building lane) with the filter set, the operator taking control back on the radio, the spectrum's dB scale and the RTS setting.
