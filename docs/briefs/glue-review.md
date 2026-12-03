# glue-review: the crypt glue, the hop glue and the tuner relay hold, before they reach the radio

Agent: pmr171-dev, Opus xhigh (review: key handling, what goes on air, retuning beside the TX path). Call budget 36, hard: about 26 for reading and checking, the last 10 for the report. Review only: no code changes. Written 3 Dec 2026 06:26 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/glue-review`, branch `glue-review` in main (de2fc28) and the fork (`uhsdr/`, ccaeba41), both from `hop-glue`. Under review, never reviewed before: the fork's changes from 6f16010c to ccaeba41 in `drivers/` and `basesw/` (`git -C uhsdr diff 6f16010c ccaeba41 -- mchf-eclipse/drivers mchf-eclipse/basesw`, 25 files: the crypt glue, the hop glue, the tuner glue's relay hold, the menu rows, the status strip, the interrupt file), and in main `firmware/cryptlink/`, `firmware/hop/hoprun.*` and `web/link.js`, `web/oproto.js` (`git diff 4387a12 de2fc28 -- firmware/cryptlink firmware/hop web/link.js web/oproto.js`). Read the reports first: `docs/reports/crypt-glue.md`, `docs/reports/hop-glue.md`, `docs/reports/tuner.md`; the design's rules in `docs/hop-crypt-design.md` §2 (Nonces, Formats) and §3 (The time base) by section. Read the diff in parts, by file.

## What to look for

Correctness bugs that would show on the radio or on air, ranked:

1. **Never in clear by mistake:** every path where Crypt is on and a frame could leave unsealed (no key, an RNG fault, a seal error, a frame from KISS, chat, APRS, a retry), and every path where a refused send could still key the radio.
2. **Keys and secrets:** a key or session left in RAM after KEY_CLEAR, a key reaching a push, a log or the status bar beyond its id, a nonce or session that could repeat (power-off and on, the RNG, the time base going back).
3. **Where each function runs and what it shares:** for each function the 1 ms tick, an interrupt or the main loop calls, what it reads and writes that another context also touches (the PLL's SPI, the audio mute, the clock, the hop state, the menu's settings), and what happens when one preempts the other mid-way.
4. **Hop off and Crypt off:** with both off (the defaults), does any write, timing or behaviour differ from master 4387a12? With the tuner off (the default), is anything written to expanders 5 or 6 after start-up?
5. **Time:** TIME_SET from the app, the RTC and GPS in the order the design gives; a clock step back or forward; the window and the replay check across it.
6. **Settings:** the ids 619-623 and 624-636 kept after power-off, their ranges and defaults as the design's table, an out-of-range stored value on first boot after an update.
7. **The app side:** TIME_SET only with control and cap bit 20; HOP_STATE and CRYPT_STATE decoded to the protocol's layout.

For each finding: file and line, the failure in one sentence with the inputs that cause it, how sure (checked in the code, or a guess), and the smallest fix. Then a short list of what you checked and found sound, so the fix job doesn't recheck it.

## Leave alone

Every file but this job's report. No builds, no device, no USB serial port. Host tests by name are allowed when a finding needs one to confirm (`make -s -C firmware run-cryptdata run-hopsync`, `test_cryptlink`, `test_hoprun`, `test_oproto`; `node --test web/test/`). Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/gr-*`.

## Report

`docs/reports/glue-review.md`, at most 60 lines: the findings ranked most severe first, numbered, in the form above; what's sound; Next (the fix job's list in order). Commit and push (`git push -q -u origin glue-review` in main only; the fork has no change). Hand back at most 4 lines.
