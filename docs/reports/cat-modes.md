# cat-modes: every mode by CAT and the link; the TX refusal chain's host test

Agent, 9 Dec 2026 UTC. Branch `cat-modes` in both repositories. Item 1: fork aa3efe1f, main 6dbb416a. Item 2: fork 44222bc8, main e44ffcf8.

## Bugs fixed
1. **CAT 0x0A and the link's STATE_SET dropped AM** (UHSDR's AM enable is off by default). Cause: `cat_mode_applies` held AM to the enable; the link held every mode to `RadioManagement_IsApplicableDemodMode`. Fix: AM always applies, as the Mode key sets it with no enable check (`firmware/cat/cat_dispatch.c:93`). `test_cat.c:734` changed with it: it asserted the old rule (AM dropped with the enable off); its CW half is kept.
2. **The link dropped NFM without "FM on Mode", and USB or LSB against the LSB/USB auto side**; CAT applied them. Fix: one rule for both routes, `cat_rsel_*` (`cat_dispatch.c:100-152`), applied by `Pmr171Cat_ModeApply` (`pmr171_cat_glue.c:205`) for CAT and the link's SET (`pmr171_oproto_glue.c:383`).
3. **The link read DIGI-L back as 7 (DIGI-U), and 6 from 7 changed nothing**: `mode_out` and the SET ignored `ts.digi_lsb`. Fix: 6 and 7 set it; STATE and TX_STATE read it (`pmr171_oproto_glue.c:280`).
4. **The refusal chain's reason**: with UHSDR's frequency check or TX disable refusing, any check after the policy's (unkey fault, 56-59, the switch, Hop, Crypt) replaced the reason on the screen and the links. Nothing keyed either way. Fix: the first reason stands, except the policy's and protection's, as the chain's comment says for TX lock (`radio_management.c:1412-1413`, :1420, :1495-1497).
- FM back by CAT (tx-selftest-9dec line 32): at this code, 0x0A with 6 (NFM) from USB applies wherever UHSDR's I/Q shift is on (default -12 kHz, `audio_driver.h:530`); test_catmode covers it. 0x0A with 5 is WFM, which has no radio mode and is dropped. Whether tx-vu-2's build fixed it on the radio is not known: no device row since; the frames below settle it.
- Defaults chosen: CW and DIGI still follow UHSDR's enables (both on by default); SAM reads as AM, and an AM set leaves SAM as it is; CAT's DIGI names no side, so it keeps UHSDR's auto side as before; WFM, PKT and DMR (CAT 5, 8, 9) have no UHSDR mode and are echoed and dropped.

## Tests (each fails with its fix out)
- `test_catmode` (new): 1,680 (state, mode, setting) cases on both routes, each read back by both: 64,751 checks. With AM's fix out 385 fail; with the DIGI-L read-back out 85. The glue's demod mapping (`Pmr171Cat_ModeNow`, `_ModeDemod`) has no host model.
- `test_txchain` (new): the chain cut from `radio_management.c`'s own text (`firmware/tools/txchain_cut.awk`) over stubs: 14 checks alone, 88 pairs, the PTT drops, CW under TX disable, Crypt in DIGI only. On the fork before fix 4: 16 fail (those pairs). With the 59 call taken out: 6 fail (and -Werror stops the build).

## Frames for the radio check (receive only; VFO A, B set to USB)
CAT `A5 A5 A5 A5 05 0A 0m 00` and its CRC, then 0x0B `A5 A5 A5 A5 03 0B F9 37`: the reply's data byte 1 must be m for m = 0-4, 6, 7, each from every other; after 5, 8 or 9 it stays as it was. CRC by m: 0 `FF 44`, 1 `CC 75`, 2 `99 26`, 3 `AA 17`, 4 `33 80`, 5 `00 B1`, 6 `55 E2`, 7 `66 D3`, 8 `76 ED`, 9 `45 DC`.
Link, control granted at the radio: STATE_SET (0x22) payload `04 m`, m = 0-7, each answered by STATE with mode m; 6, 7, 6 must read 6, 7, 6. STATE after a CAT set and CAT 0x0B after a link set must agree (CAT 7 is link 6 or 7 by DIGI's side).

## Checks (fork 44222bc8, main e44ffcf8; code unchanged since)
- `tools/build-uhsdr.sh firmware-pmr171`: rc 0, 36 warnings, 0 errors; layout, pins (57), legacy, EEPROM, NOR, saicheck ok; bank 1 80,700 B free (floor 65,536). ELF `/home/user/Work/pmr171-open-source/build/flash/cat-modes-44222bc8.elf`.
- `firmware-pmr171-rx`: rc 0, 36 warnings, 0 errors; layout, pins --rx (53), legacy ok; bank 1 152,964 B free.
- panelsim: rc 0, 126/126 scenes, 0 new warnings. `node --test web/test/`: 273 pass, 0 fail.
- `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0; 86 suite summaries, none failing; test_catmode 64,751 checks, test_txchain 14 + 88 pairs, 0 failed.

## Docs made out of date
None found: `docs/protocol.md` already names 6 and 7 DIGI-L and DIGI-U. tx-review-7 items 4 and 5 are closed by this.
