# ptt-pa9: no PA9 on an HF key-up (stock V3.7.7)

Branch `ptt-pa9`, based on `stock-377`. Brief `docs/briefs/ptt-pa9.md`. No device, no key-up.

- Change (6a6dfd75): `firmware/txswitch/txswitch.c:59-60`, the PMR-171 row's `hf_vu_pin` 1 to 0, with V3.7.7's source in the comment (`0x08095d22`-`0x08095d2a`; PA9 only in the band switch's V/UHF branch `0x0806e290`; stock-377 § PA9). The code path at `txswitch.c:165` stays for a row that sets it; comments in `txswitch.h:41-44,85` updated. The table has one row (PMR-171, any variant), so no other row's value to mark. The field now has no use on any row; kept, not removed.
- PB1, exp 2 bit 3, exp 1, the DACs and the BK4819 words on an HF key-up: unchanged.
- Fork: no change (`pmr171_txswitch_glue.c:95-96` reads the row).
- Host tests (6a6dfd75): `test_txswitch.c` 105-114 (row's field 0; HF mic key-up 5 steps, PB1, exp 2 bit 3, exp 1 = 7, no PA9 op), 286 (mic PTT: PB1, no PA9), 119-124 (a made-up row with the field 1 still gives PA9 with PB1 on a line key-up, PB1 alone from CAT); `test_txswitch_fill.c` 36-40 (PB1, no PA9). V/UHF key-up PA9 high (`test_txswitch.c:126`, `test_txswitch_fill.c:44`) and the unkey's PA9 low (`test_txswitch.c:68`, `test_txswitch_fill.c:52`) already asserted, kept; they pass with or without the change, since it doesn't touch those paths.
- With the row set back to 1: 6 FAILs in test_txswitch (105, 107, 111, 112, 114, 286), 2 in test_txswitch_fill (37, 40). The old assertions of PA9 high on an HF line key-up were changed to the new rule, as the brief asks.
- Docs (one line each): `hardware-reference.md:515`, `hardware-unknowns.md` row 1, `reports/tx-static.md:6`, `reports/tx-cal.md:23`.

- Build on 16a35fa3 (code as 6a6dfd75): `tools/build-uhsdr.sh firmware-pmr171` rc=0, 197 s, warnings 36, errors 0; flash guard 59 checks 0 failed; layout, legacy (156 symbols), eeprom, nor, pins, saicheck (15/15) ok, every negative test ok; bool order 194 files 0 failing. ELF: `/home/user/Work/pmr171-wt/ptt-pa9/build/uhsdr/fw-i40h7-pmr171.elf` (kept for the coordinator).
- Host on 16a35fa3: `make -s -C firmware check test FLASH_SRC=/nonexistent` rc 0, no FAIL line; 21 suites print "all passed"; the suites that print "N checks, M failed" sum to 6670390 checks, 0 failed.
- Not done: no device, no key-up, so the 0 W / 2.6 A symptom is not yet shown fixed on the radio.
