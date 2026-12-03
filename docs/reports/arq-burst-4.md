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
