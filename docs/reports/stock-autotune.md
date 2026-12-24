# stock-autotune: what starts the stock firmware's tune

**Correction (21 Dec 2026):** the stock does tune on its own. The owner, from using it: a short TUNE press switches the tuner on and it tunes when the SWR goes over the VSWR-TUNER setting; a long press tunes at once. Finding 1 below is wrong: this read missed the path that does it.

Brief `~/.local/state/openpmr/briefs/stock-autotune.md` (local). Docs only, static, 21 Dec 2026 (UTC). No radio, no builds, no tests (no code changed).

## Source and method
- `tools/stock-ana.sh` on the SWD backup's app (linked at `0x08020000`; its version string reads V3.7.2), with the shared cache copied into this job's scratch folder, and a full linear listing there (`stock-ana.sh listing`), searched for every `bl`/`b` to the routines below. Both deleted at the end.
- `ts` = `0x2405d3a0`, config struct `0x24017014`, as in `tuner-stock-read.md`.
- Searched: call sites of the tune step `0x0805d7f0`, the search `0x0805d5f4`, the keyer `0x08050d6c`, the key helper `0x08057234`, the TUNE wrapper `0x08057618`, the store `0x0805cef0` and recall `0x0805cf4c`; data words and `movw`/`movt` immediates holding those addresses; every reader of the tuner state `ts+0x143` and of VSWR-TUNER (`+0x262`); every call into the tuner's address range from outside it; the SWR routine's high-SWR branch.

## The observation
- the owner, asked on 21 Dec 2026 (about 13:10 UTC) whether stock tuned on its own right at a key-up with a high SWR, answered "Yes". That is their observation of the radio, not something found in the code. Which stock version the radio ran then is not known.

## Findings
1. **No automatic tune in this image's code (high for direct calls and stored pointers).** The search `0x0805d5f4` has one call site, `0x0805d92a` in the tune step. The tune step has one, `0x08050db6` in the keyer. No data word or immediate load in the image holds the address of the keyer, the tune step or the key helper. A call through a computed address is not excluded, but nothing found builds one.
2. **The keyer runs the tune step only with a non-zero argument (read in code, `0x08050d6c`-`0x08050de4`).** It returns at once when `ts+0x5d` is set and `ts+0x64` is not 0x80. Otherwise it toggles the key through `0x08047784`, draws the T icon, and only when it has just keyed, `0x0804ee70` returns 0 and the argument is non-zero, calls the tune step, then unkeys, redraws and clears the sweep flag `ts+0x5b0`.
3. **Every call into the keyer but one passes 0 (read in code).** The two sweep routines (`0x08057650`, `0x080577bc`, run from `0x08046618` inside the SWR routine when config byte `+1` or `+2` is set) call it with 0 after waits of 200 ms to 1 s: they unkey. The key helper `0x08057234` passes its own argument on; its callers at `0x0805743e`, `0x08057460` and `0x080575fa` load 0 (the last one through the sweep toggle). The one non-zero call is `0x08057640` in the TUNE wrapper `0x08057618`.
4. **The TUNE wrapper is the long press of the TUNE key (high for the table, inferred for the key's name).** The image holds a key table of 12-byte rows (key id, short handler, long handler); the row for id 0x0e at `0x080e89a4` has the TUNE handler `0x0805d29c` as its short press and `0x08057618` as its long press. Its one direct call, `0x08058204`, is in a switch that takes it when `ts+0x51a` is above 1, and the TUNE handler when it is not (`0x0805820e`); what reaches that switch (`0x08057b28`, from `0x08059b20` and `0x0805a100`) was not identified. The wrapper itself: nothing when `ts+0x5d` is set; when config byte `+0` is set, it calls the keyer with 0 (an unkey) instead of tuning; else, when `0x0804ee70` returns 0, it sets the sweep flag and runs the helper with 1.
5. **What the key-up path does with a high SWR (read in code, `0x08046868`-`0x08046a16`).** In TX, with the SWR protection byte `ts+0x455` above 1 and no tune carrier (`ts+0x142` 0), each SWR result over `ts+0x455` adds one to a counter at `0x24016f82`, and any result at or under it clears it. On the 25th in a row it calls `0x08045578`, `0x08045582`, `0x0806d1a0(0)`, sets the high-SWR flag (`0x24016fc0+0x3d`) and redraws: the known SWR trip (`adc-meters.md`, protect-trace-3, about 1.5 s). No tuner routine is called on that path. With the tuner in state 1 in TX the same routine applies the band's SWR trim first (`0x08046912`-`0x08046946`).
6. **Other readers of the tuner state start no tune (read in code).** `0x08051cd4` (sets `ts+0xa9`) and `0x08056d80` (sets config `+0x258` when `ts+0x64` is 0x80) bypass the tuner when its state is 1; `0x08051942`'s path (inside a larger routine, not identified) bypasses it and calls `0x08045582`/`0x08045578` when its argument and the state are both 0; `0x0805310e` copies state 1 into a status bit; `0x08050d40` picks the T icon's colour.
7. **Calls into the tuner's range from outside it** are the keyer, the TUNE handler, the T icon's stored-match check (`0x08050d38`), `0x0805ccc4` (an expander write switched on its argument, called from the TX switch at `0x08047608` and `0x08047684` and three other places), `0x0805d570` (a sub-command 0x14-0x17 dispatcher, from `0x08057038`) and `0x0805d9d8` (a clock enable, from `0x0802fd20`). None reaches the search (read in code for the first lines of each; `0x0805ccc4` and `0x0805d570` not read to the end).
8. **VSWR-TUNER readers**: stores at `0x08049604` and `0x0805480e`, a load at `0x0804d0a0` (not re-read here; called its menu row in earlier reports) and the tune step and search. Nothing compares the SWR with it outside a tune.

## Leads checked
- Aram's lead (group message, 21 Dec 2026 13:09 UTC, from an older V3.7.2 read): a tuner command state machine at `0x080892e8` (the 0x21 off, on, tune path, with a fixed 2 s wait) and a second, PTT-gated handler at `0x0808af10`. In this image both are cases of the digital-voice dispatcher at `0x08082ac0`: it calls `0x080892e8` when `0x24000f79` is 2 (DMR) and `0x0808af10` when it is 1 (dPMR) (read in code). `docs/dmr-design.md` lists `0x080892e8` as the DMR unkey case (CALL_STOP 0x21, then a 0x7d0 = 2000 ms timer). So the 0x21 there is the DMR module's call-stop command and the 2 s is its timer, not a tuner; `0x0808af10` is the dPMR counterpart (same structure, inferred). Neither touches the HF tuner.
- `stock-ana.sh callers` lists `0x0803a790` as a caller of the tune step; the full listing has no branch to it outside `0x08050db6`, so that entry is taken as a fault of the graph's function bounds (checked in the listing).

## So what was seen
- Not known. Nothing in this image's code tunes at a key-up. What would settle it: the version the radio ran when it happened, and, on the radio, a receive-only check under SWD: break on `0x0805d7f0` and `0x0805d5f4` and key into a known high SWR at the lowest power (a key-up: needs the owner's OK). Also not ruled out: an external tuner's own automatic mode, or the relays heard at the SWR trip's PA changes (both unverified).

## Compared with #168 (`autotune-run.md`, `tun_auto_want` on `origin/autotune-run`)
1. Stock (this image): no automatic tune found; a tune starts only from long TUNE (and the unidentified caller of its switch). #168: a tune starts during TX on its own.
2. #168 waits for 4 results in a row (about 200 ms) over the auto setting; the only stock count on a high SWR is the trip's 25 results (about 1.5 s) over `ts+0x455`, which ends in the trip, not a tune.
3. #168 has a 0.25 W forward floor; stock's trip has none, and stock's tune keys its own CW carrier at the sweep's power level.
4. #168 tunes once per band part until the radio leaves it; stock does nothing again until the next long TUNE.
5. If the observation is confirmed on a newer stock, #168's 4-result wait and floor should be checked against what that stock does; this read gives no stock figure to copy.

## Docs made out of date
- `docs/stock-firmware.md` tuner bullet: its "no tune starts on its own" sentence now names this read and the owner's observation (this commit).

## Next
- Done. Open: which stock version the owner saw the tune on, and the SWD break test above if wanted.
