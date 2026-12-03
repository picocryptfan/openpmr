# arq-design: data with our own ARQ, the design (coverage rows FreeDATA, file and email transfer over HF; roadmap 61)

Agent: pmr171-dev, Opus xhigh (a design the next code jobs follow). Call budget 26, hard: about 12 for reading, 10 for the design, the last 4 for the report. Written 3 Dec 2026 08:56 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-design`, branch `arq-design` in main (from master, 44256f6). The fork is read only. The owner's goal: every ham need met by the radio and a phone or laptop with no other software; next-jobs item 5 calls this "the free data goal". `docs/coverage.md` rows "FreeDATA", "file and email transfer over HF", "Winlink" and the compatibility row with Pat, ardopcf and FreeDATA say what's wanted. Search, don't read whole files: what modems the image has today (`firmware/packet/`, `firmware/fsk/`, `firmware/js8/`, `firmware/crypt*`, the FreeDV 700D OFDM code in the fork, `firmware/arena/` for RAM), how the web app and the radio exchange bulk data (`docs/protocol.md`: the text queue, SSTV_PUT's paced rows), the link's rates (`docs/link-plan.md`), `docs/hop-crypt-design.md` for how a design doc here is laid out, and `docs/reports/aprs-modem.md` (IL2P and FX.25).

## What to do

Write `docs/arq-design.md`, at most 120 lines, our own words and our own design:

1. **The modems:** which waveforms carry the data, where each runs (the radio's DSP or the browser, fed by USB audio), with rates, bandwidth and SNR floor for each, from published figures: codec2's OFDM data modes against our own FSK or PSK, and the CPU and RAM each needs on the H743 beside the arena's other modes. On-air compatibility with FreeDATA (its published protocol docs, no code read or copied): what it would take and whether it is worth it; same for ARDOP through Pat.
2. **The ARQ:** frames (header, sequence, CRC, FEC), acknowledgements, retries, speed steps up and down with SNR, the session's open and close, a station's ID on air at the times the rules ask, a channel-busy check before sending; how Crypt applies (a data frame encrypted as Crypt data is today, or refused) and how Hop applies.
3. **The apps:** chat, files and email in the web app (a mailbox in the browser; mail to the internet only through a station that gates it, so name what that needs), and the radio alone (chat on the screen with the keyboard, if the screen can take it).
4. **The work:** the code jobs in order, each with its size, what it needs from the owner (a TX test, a second station), and the protocol messages it adds.

## Leave alone

Everything but `docs/arq-design.md` and the report. No code, no device, no network call. Don't touch `STATUS.md` or `docs/status-archive.md`. No legal commentary. Scratch files under `$CLAUDE_JOB_DIR/tmp/aq-*`.

## Report

`docs/reports/arq-design.md`, at most 12 lines: the design's choices in a line each, the job list's first three, the questions for the owner (one a line, with a recommendation). Commit and push (`git push -q -u origin arq-design`). Hand back at most 4 lines.
