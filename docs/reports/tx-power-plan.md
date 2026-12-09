# tx-power-plan: report (9 Dec 2026)
- Wrote `docs/tx-power-plan.md` (98 lines, commit 71fdde97): the readings so far, the HF and V/UHF chains stage by stage, 18 avenues ranked by cost with their tests and outcomes, 7 tools, the phases and jobs, 7 items for the owner.
- New, from the coordinator's local logs (my decode, not in the repository): at a quarter of FULL's drive the stock's raw forward rise (4-8 counts over receive, setting 5) matches ours (4-9); at setting 10 the stock's one keyed read per try was about 120 and 20 counts over receive before SWD failed; SWD also failed at ours' FULL key-up (`tmp/txself/swd-full1.log` line 239).
- Ranked first: (1) decode ours' raw counts at half and FULL from the 9 Dec logs against the stock's; (2) the digital level from the factor to the SAI DMA buffer, static then read keyed at a quarter on both; (3) one outside meter for both firmwares, FM carrier and USB, with the owner (no like-for-like reading exists yet).
- Checks: every cited file exists (ls; rf-pa and stock-sit by git show). `power-trace.md` holds nothing on TX power. Tool prices: not known (a store page fetched gave none).
- No code, build, device, SWD or serial port. Scratch deleted.
- Next: the coordinator reads §5 to the owner and starts jobs A and B (§4).
