# tx-cal: the PA's DAC values from each radio's own calibration; PA9 on HF; the fill (8 Dec 2026)
Brief `docs/briefs/tx-cal.md`. Main `80673ed7`, fork `fe0c7ee2`. Static (stock image, listing outside the repository), no device.

## Inputs and where the stock loads them (descriptor table `0x080e6464`, 24-byte entries; ts `0x2405d3a0`)
- Range `ts+0x128`: id 12 (0-2). `ts+0x23`: no descriptor; the start-up (`0x080548fe`-`0x08054926`, after the store's load) copies `ts+0x24` (id 478, 0-30) with range 1, `ts+0x25` (id 479, 0-50) with range 0, nothing with range 2 (refused). The range change (`0x0804cb0e`, `0x0804cb8a`) swaps them; the setup screen edits it (`0x08042806`).
- Power table: range 0 `ts+0x16d+i` ids 131 then 115-130; range 1 `ts+0x17f+i` ids 113 then 97-112; each 0-220 (picked at `0x08045f9a`/`0x0804601a`). TX level: ids 547-562 (0-100, imported already). `ts+0x27` (VHF/UHF): id 59 (33-38), not loaded yet.
- g (`0x24017014+0x30`): 100 at every key-up: set at start-up (`0x080547e6`) and by `0x080483c0` outside TX (`0x080483ce`), whose one caller (`0x080468bc`) runs it in receive only. High.
- `0x2405e1ec`: byte 0 PI9 (DMR module, `0x080730c0`) or a DMR reply (`0x08081a46`); byte 1 only ever written 0 (`0x08046450`), .bss (`0x24001e48`-`0x2407b9e8`): +25 never. `0x2405d2d0`: read at `0x0804559a`, `0x0809531a`, no store found (.bss): 0, so HF ch1 is the TX level rule. Medium: stores searched through literal bases up to 4 KB below.
- Read only, every start-up, from the serial EEPROM, by model (PMR-171 row; others not known). `ts+0x44` (tx-hfpower) is none of these.

## Built
- `firmware/eepromcal/eepromcal.c:363` ids by model, `:370` `eepromcal_extract_txcal`. `firmware/txswitch/txswitch.c:273` `hf_cal`, `:288` `txsw_cal_refused`, `:293` `txsw_drive_cal` (HF from the calibration, VHF/UHF as before); `:134` PA9 with PB1 on HF (row field `hf_vu_pin`), only after every check; unkey and trips drop it as before.
- Fork: `pmr171_eepromcal_glue.c:33` `Pmr171EepromCal_LoadTx` (one read, buffer cleared), called at `uhsdr_main.c:414` (not in the receive-only image); `pmr171_txswitch_glue.c:49` refuses as not known without the inputs, `:74` drives from them.

## Local check (EEPROM reads of 30 Nov against the 8 Dec keyed HF reads; DOR = DHR8 << 4)
- Not exact. Channel 1 (TX level) matches at one band index. Channel 2 matches there only with the other range's power table than the range the 30 Nov read holds; none with the loaded one.
- The coordinator's live receive read (stock, 8 Dec 18:49 UTC) against the 30 Nov EEPROM read: `ts+0x23`-`+0x25`, `ts+0x27`, both power tables (17/17 each), the TX level (16/16) equal the ids above; g is 100; `0x2405d2d0` 0; `0x2405e1ec` not both set. Only the range `ts+0x128` differs from id 12. The formula on the live inputs gives both keyed HF channels exactly, at band index 3 (the only index that does). So the decode holds; whether the EEPROM's id 12 now equals the live range (changed since 30 Nov) is not known: a fresh EEPROM read settles it. Until then `PMR171_DAC_HF` stays not known (`txswitch.c:21`), the coordinator's call.

## The fill
- Skip flag filled (0 in both keyed reads). DAC roles filled: HF's pair, per band `dac_step_ch`; a VHF/UHF fill stops the build unless the roles are its own. HF values: computed, not known (above). VHF/UHF: not known (`txswitch.c:26`).
- Tuner source: no match (keyed exp 6 bits 0-3 and exp 5 bits 9/13 are not code 5; receive not code 4): not filled. Exp 1 bits 8-10: keyed and receive caches alike, not the 7 the row writes for the mic: unchanged, needs a decision.
- So every key-up is still refused as not known (tuner source, HF values).
- CAT: the stock sets PA9 on HF only in the PG10 press handler (`0x0809529c`; `0x08095174` reached only from the EXTI dispatch `0x080248b8`): its CAT HF key-up leaves PA9 low. Ours raises it on every HF key-up: a difference to decide. V3.7.7 dropped the press's PA9 (`0x08095d22`-`0x08095d2a`, stock-377 § PA9); ours now leaves PA9 low on every HF key-up (ptt-pa9).

## Tests (made-up values; each edit on a copy, failures counted)
- `test_txswitch`: PA9 out 8; channels swapped 2; gain not 100 4; TX level check out 1; loaded check out 1; range check out 0 (`txsw_stock_drive` refuses it too). `test_eepromcal`: power by range out 4; power range out 3; table by range out 2; range 2 taken 2; table range out 2; model row out 2. VHF/UHF pass-through: not run. HF key steps 3 to 4 for PA9 (`test_txswitch.c`, `test_txswitch_fill.c`). No test runs the glue's calls.

## Checks (main `80673ed7`, fork `fe0c7ee2`)
- `firmware-pmr171` rc 0, 36 warnings, layout ok, pins ok (PA9 seen), eeprom ok, bank 1 91,840 B free (floor 65,536); ELF `build/flash/tx-cal-fe0c7ee2.elf` (9,318,788 B, exists). Receive-only: rc=0 firmware-pmr171-rc=0 130s warnings=36 errors=0, layout ok, bank 1 155,084 B free, pins ok. Web: rc 0, tests 264  pass 264  fail 0 .
- Not run to the end (budget): `make check test` (stopped part way) and panelsim. Host: `test_txswitch`, `test_txswitch_fill`, `test_eepromcal` pass.

## Next
- The coordinator's change (not done, budget): VHF/UHF from the loaded inputs. Load id 59 into `eepromcal_txcal_t`/`txsw_cal_t`; in `txsw_drive_cal` compute ch1 by `txsw_stock_drive(TXSW_VU)` and ch2 = 2 x TX level, 200 with range 1, cap 250, behind one flag `PMR171_VU_CONFIRM 0` that refuses VHF/UHF while off; tests and edit counts; say how sure the decode is (only static: setup-trace-3 §1 agreed).
- The sitting: `ts+0x128`, `ts+0x23`-`+0x25` keyed on HF for the HF match; the tuner source and exp 1 questions.
