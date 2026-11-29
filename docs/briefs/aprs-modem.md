# aprs-modem: our own packet modem, AX.25, KISS and APRS, host-tested

Agent: pmr171-dev, Opus high. Call budget 45, hard, host only: about 12 for the modem, 8 for HDLC and AX.25, 4 for KISS, 8 for APRS, the last 13 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 21:55 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap item 60, `docs/coverage.md` rows "AX.25, KISS TNC", "APRS on air" and "IL2P, FX.25", `docs/reports/coverage-design.md` § Ten to build first (pick 5).

## Why

Three coverage rows run on the radio alone once it has a packet modem: APRS on air, a KISS TNC on USB, Bluetooth and the LAN, and later IL2P (and VHF Winlink rides on KISS). The stock's APRS is internet only. No outside library comes in until the owner answers the submodules question (`STATUS.md` § Waiting on me, 11), so this job writes our own, from the public specs, as a portable module the fork glue can call later.

## Read only

- `docs/coverage.md` rows above, `docs/roadmap.md` item 60, `docs/reports/coverage-checks.md` § 3 (facts only; read no code of vp-digi, pico_tnc or Direwolf).
- `firmware/oproto/` and `firmware/cat/` for the module, test and Makefile style; `firmware/Makefile`.
- Fork, branch `pmr171`, read only: where UHSDR's FM demodulator hands audio on and at what sample rate (`audio_driver.c`, open by function), so the modem's rate fits it.

## What to change

Worktree `~/Work/pmr171-wt/aprs-modem`, branch `aprs-modem` (the coordinator makes it and sets the commit identity). New folder `firmware/packet/`, portable C11, no allocation, fixed-point or float as the H743's FPU suits (say which and why). No fork changes.

1. The modem: Bell 202 AFSK at 1200 baud (1200 and 2200 Hz) and Bell 103 at 300 baud (the HF tone pair APRS uses; say which), demodulate and modulate, at a sample rate set at init (12 kHz and 48 kHz both tested), with clock recovery that holds through a 1% baud error and both de-emphasised and flat audio (tone twist of 6 dB either way).
2. HDLC: flags, bit stuffing, NRZI, the FCS (CRC-16 as AX.25 uses it), and AX.25 frames built and parsed: addresses with SSID, up to 8 digipeaters with the has-been-repeated bit, control, PID, info.
3. KISS: framing with FEND, FESC and the transpositions, data frames on port 0, the TX delay, persistence and slot time commands kept as settings.
4. APRS: position reports built and parsed (uncompressed and compressed, with the symbol), messages with their number and the ack and rej, a station list in a fixed table (call, position, symbol, last heard, path), the beacon interval as a setting. Say what the radio's screen and the web app each show.
5. `docs/roadmap.md` item 60 and the three coverage rows' notes point to the report; nothing else changes.

## Tests (host, `make -C firmware test`)

- Round trip: frames modulated, passed through white noise at stepped SNR, a frequency offset, the twists and a baud error, then demodulated: frames decoded out of 500 at each step, as a table in the report.
- Garbage and silence give no false frames in 10 minutes of noise (count any).
- HDLC, AX.25, KISS and APRS: each built and parsed both ways, a bad FCS refused, a stuffed flag pattern, the longest frame, a KISS escape at each end.
- `size` of the module on M7 -Os and its RAM per channel, and cycles per sample on the host as a rough guide.

## Leave alone

`firmware/` modules other than the new one and the Makefile; the fork and every build, no `tools/build-uhsdr.sh`; no device, no `openocd`. IL2P and FX.25 (a later job; note in the report what they would add). Copy no code or text from vp-digi, pico_tnc, Direwolf or any other project; nothing downloaded. Commit nothing from `vendor/` or `swd/`.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin aprs-modem` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/aprs-modem.md` at your first commit and keep it current (items done with their commits, a Next line). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/aprs-modem.md` (at most 50 lines): commits, each item with its tests, the decode table, code size, RAM and cycles, the sample rate UHSDR's FM path gives and how the glue should feed the modem, what a device run would confirm (a packet heard from a local digipeater, a beacon heard on aprs.fi), Next (the fork glue: audio in and out, KISS on the links, the screen).

## After

The coordinator merges `aprs-modem`, then writes the glue brief for the building lane after the coverage picks before it.
