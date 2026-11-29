# hamlib-check: our CAT against Hamlib's own PMR-171 driver and DJ0MZ's PanCAT, on the host

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 6 for the driver's frames, 8 for PanCAT's frames, 12 for the pty harness, 8 for the rigctl script, 12 for the fixes and their tests, the last 9 for the checks and the report. Written 29 Nov 2026 18:30 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 17, 28 and 56 (`docs/roadmap.md`).

## Why

Hamlib has its own driver for this radio: `rigctl -l` on this PC (Hamlib 4.7.2) lists GUOHETEC PMR-171 as model 40001 and Q900 as 40002, both Stable, with frequency, mode (AM, CW, USB, LSB, RTTY, FM, WFM, CWR, PKTLSB, PKTUSB, FM-D, PSK, PSKR), VFO, PTT and emulated split, at 115200 8N1. Our jobs so far named Hamlib's FT-817 model as the Hamlib path; WSJT-X, JS8Call, FreeDATA and flrig users will pick model 40001. It is also a test that needs no radio: run `rigctl` against `firmware/cat` on a pseudo-terminal and every frame it sends and every reply it parses is checked.

## Read only

- `rigctl -m 40001 -u` and `rigctl -m 40002 -u` (the capability lists); `rigctl -m 40001 -r <pty> -vvvvv <cmd>` prints each frame both ways.
- Hamlib's driver source, `rigs/guohetec/` in `github.com/Hamlib/Hamlib` (`guohetec.[ch]`, `pmr171.c`, `q900.c`; LGPL): fetch it with `curl` into `$CLAUDE_JOB_DIR/tmp` or `/tmp/<your worktree name>`, read it for what each reply must hold, commit none of it. If the fetch fails, the `-vvvvv` traces are enough.
- PanCAT, DJ0MZ's web app for the Q900 and PMR-171 (Web Serial at 115200, USB and Bluetooth; panadapter, waterfall, tuning, filter, tuner on/off and scan, clock sync; PTT left out by its author): one HTML page with its script inline, `https://dj0mz.darc.de/QPMRpanCATweb/qpmrpancatweb_1.15.html`. Fetch it with `curl` into your tmp folder, read it as data, run none of it, commit none of it (it says open source and names no licence). Its frames are built by `buildA5Frame` and checked with `crc16CcittFalse`; its spectrum parser checks a CRC in the 0x39 frame's last two bytes once one frame passes.
- `docs/reports/cat-trace.md` (the stock's command table), `docs/reports/cat-fix.md` (what `firmware/cat` does now), `firmware/cat/` (`cat_dispatch.[ch]`, `cat_proto.h`) and its tests, `firmware/txpolicy/` (the check PTT goes through).

## What to change

Worktree `~/Work/pmr171-wt/hamlib-check`, branch `hamlib-check` here; the fork is not changed and no fork build runs (the coordinator makes the worktree and sets the commit identity).

1. A host harness, `tools/catsim/`: `firmware/cat` linked with a stub radio (frequency, mode, VFO A/B, split, PTT, a meter) on a pseudo-terminal (`openpty`), PTT through the real `firmware/txpolicy` check with a stub bound, so `T 1` outside the bound is refused as on the radio. It prints its pty path and exits on its own after a set time.
2. `tools/catsim/hamlib.sh`: starts the harness, runs `rigctl -m 40001` through every command the capability list marks Y or E (get and set frequency across the range, every mode in the list, VFO A/B, PTT on and off, split on and off with a TX frequency), checks each answer, and stops the harness by pid. Under `timeout` throughout. It skips with a message when `rigctl` is missing or has no model 40001. A make target, `make -C firmware hamlib`, runs it.
3. Each mismatch: fix it in `firmware/cat` with a host test, when the stock does what Hamlib expects (cat-trace). When Hamlib expects something the stock doesn't do, follow the stock and list it in the report for the owner. No new TX path: PTT stays `set_ptt` through the TX policy.
4. PanCAT: list every frame it sends (command, data, when: at connect, polled, on a control) and every reply it parses (the fields and offsets it reads, which ones it CRC-checks). For each, a host test in `firmware/cat` that our reply passes its parsing, where the stock does the same; where PanCAT expects what the stock doesn't send, follow the stock and list it. Its TX-side frames (tuner scan, TX power, any PTT) are listed, reach only the existing TX hooks through the TX policy, and get no new path. Say what PanCAT needs from 0x39's last two bytes for `docs/briefs/cat-spectrum.md`.
5. Model 40002 (Q900): run the same script once and list where its frames differ from 40001's, for the model tables; change nothing for it.
6. `docs/hardware-reference.md` is not yours; put a short "Hamlib and PanCAT" note in `firmware/README.md` (the model numbers, the make target).

## Leave alone

No device, no `openocd`, no flashing, no fork builds (`tools/build-uhsdr.sh` is not run). The fork, `firmware/txpolicy/` (use it, don't change it), `pmr171/`, `docs/hardware-reference.md`, `docs/stock-firmware.md`. Every TX-side bit beyond the existing `set_ptt`. Commit nothing from `vendor/` or `swd/`, no Hamlib source, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib` passes, every command it runs listed in the report with its result.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin hamlib-check` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/hamlib-check.md` at your first commit and keep it current (items done with their commits, the rigctl results, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commit. Report at `docs/reports/hamlib-check.md` (at most 50 lines): commits, the rigctl table (command, frame, result), the PanCAT frame table, the fixes with their tests, what the stock disagrees with Hamlib or PanCAT on, the Q900 differences, what a device run would confirm (WSJT-X with model 40001 reads and sets the frequency and keys through the TX policy; PanCAT in Chrome draws the spectrum and tunes), Next.

## After

The coordinator merges `hamlib-check`, adds `make -C firmware hamlib` to the merge check, then the next item in `STATUS.md` § Pick up here.
