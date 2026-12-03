# arq-burst-4 (3 Dec 2026 UTC)
Branch `arq-burst-4` from arq-burst-3 52d59a9; fork and codec2 untouched.
## 1. DATAC4 bursts on MPP
- Trace (`DATAC_POST_TRACE=1 test_datac --post 6 15 --mpp`, before the fix): every burst's 4th frame decodes about 450 samples past its window's end, in the last block, so a block boundary a little later puts it in the next burst's window, matched against new payloads, counted lost. Tool fault confirmed; fix in progress.
## Next
- Recount --post on MPP 6 and 15 dB and AWGN with the fixed tool; then item 2.
