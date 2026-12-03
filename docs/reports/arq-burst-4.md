# arq-burst-4 (3 Dec 2026 UTC)
Branch `arq-burst-4` from arq-burst-3 52d59a9; fork, codec2 and datac.c untouched. Item 1 done (the tool), item 2 not done (Next).
## 1. DATAC4 bursts on MPP: the tool, not the receiver
- Cause: `--post` ended each burst's window at `pos + tot`, so every window ran up to a block long and the drift added up over the run; once past the gap, a window fed the last burst's preamble over the next burst's samples (with a fresh fade on MPP, a jump mid-frame). Seen with `DATAC_POST_TRACE=1` (d9c7f7c): from about burst 15 a burst synced on the replayed preamble in the previous window and its frames were decoded in the wrong window. Second fault: the last frame decodes about 450 samples past the burst's end, so it could land in the next window and be matched against new payloads.
- Fixes: d9c7f7c (a frame counts for the burst whose payload it carries; the last burst's tail is noise, not a replay; the trace), f842bea (window ends fixed at (b+1) x tot). The receiver and the postamble match (3 in 4) unchanged.
- Before f842bea (on d9c7f7c), MPP 15 dB: 155 of the first 303 bursts lost a frame; 40 bursts: 8 lost, 6 CRC bad. After: 40 bursts 160 of 160.
- True counts on f842bea's --post (binary with item 2's draft, which --post doesn't use), 400 bursts started, stopped at 12.5 min (machine loaded): MPP 15 dB, first 383 bursts: 1528 of 1532 heard, 0 CRC bad, 1 burst short. MPP 6 dB, first 369: 1456 of 1476 heard, 1 CRC bad, 8 bursts short (2 none heard, 4 one, 1 two, 1 three: deep fades). AWGN 10 dB, 400 bursts: 1600 of 1600, 0 CRC bad.
- test_arqmodem's MPP path not rerun: not needed once the trace showed the tool.
## 2. The reading check by mode: not done
- A draft (not committed; `/home/user/.claude/jobs/8d7d82b5/tmp/b4-item2.patch`): per-mode tables `plain_bursts[]`, `plain_db[]` for the plain run (snr_reading(0, ...)), and each mode's noise from its own seed (base xs + 0x9e3779b9 x (m+1)), so one mode's burst count no longer moves another's noise (arq-burst-3's DATAC13 failure). No spread run made on it.
## Checks
- `make -s check` on f842bea: passed (cores compile clean), 8 s. test_datac's plain run not rerun (its path unchanged since 3ccef8e: 149 checks, 0 failed). datac.c unchanged, so no arqmodem runs; test_busy, run-arq* not run (nothing they build changed).
## Next
- Item 2: apply the draft, run `test_datac --spread 24 F` for F 3, 6, 8 (each mode independent with the reseed), pick each mode's bursts and bound from the max error with DATAC13's single-burst tail, run the plain test_datac, commit.
- Optional: full 400-burst MPP counts at 6 and 15 dB (about 20 min each on a loaded PC).
## arq-burst-5 (3 Dec 2026 UTC)
- Change (de395b50): item 2's draft (bursts and bound by mode, each mode's noise from its own seed) plus `DATAC_SPREAD_MODES=mask` to run `--spread` by mode. Spread, 24 seeds, worst |corrected mean - true| (rows over 1 dB): DATAC0 3 bursts 1.79 (14 of 72), 6 bursts 1.77 (10 of 72); DATAC13 1 burst 1.78 (17 of 96), 3 bursts 1.55 (2 of 96), 6 bursts 0.87 (0); DATAC1 3 bursts 0.31, DATAC3 0.81, DATAC4 0.61 (0 each). Every burst heard in every run.
- DATAC0: 3 bursts within 2.0 dB. More bursts don't shrink its worst error (an offset by level, e.g. 4 dB read 5.8, not noise); "sensible" was at most 2 dB, as DATAC0 is signalling only and no step reads it. Margin 0.21 dB.
- DATAC13: 6 bursts within 1.5 dB: worst 0.87 plus one burst of arq-burst-3's 2.63 dB tail over 6 (0.44) is 1.31. DATAC1, 3, 4: 3 bursts within 1.0 dB, unchanged.
- Plain run on de395b50: test_datac 149 checks, 0 failed (the 9-of-24 DATAC0 seeds and the DATAC13 8-burst failure no longer apply: per-mode noise). test_busy 0 of 1055 failed. `make -s check` passed, 6 s.
- PC time (load about 24): DATAC0+13 at 3 250 s, at 6 436 s; DATAC13 at 1 85 s; DATAC1/3/4 at 3 442 s. 8 bursts not run (6 already covered both modes).
- Next: DATAC0's reading offset by level is the receiver's correction (firmware/datac/, not touched here); a datac job could fit it, then DATAC0's bound could come back to 1 dB.
