# fwint: the serial update joined up

- **Join**: `Pmr171Update_SerialGo` (fork `pmr171_fwupdate_glue.c`, weak stub gone) fills a static `fw_handoff_t` through the new portable `su_handoff_fill` (`firmware/fwupdate/serupd.c`) and calls `Pmr171Update_Handoff`; port 0 is USB, 1 Bluetooth; variant 0 and `pmr171_rfpath_model` as BEGIN's checks use; floor `SU_FLOOR_MV`; takeover_links 0; battery capped at 65,535 mV. Returns `FW_R_NONE` only when the image has no writer. Test: `test_serupd` t_handoff, field by field over a block of 0xEE.
- **Kicks**: `hash_image` kicked only when the offset landed on a 4 KB line, so with a held first chunk of 992 or 32 bytes the first pass never kicked (1,180,736 bytes read unkicked: `test_fwwriter` test_end_kicks failed before the fix). Now a kick at each pass's start and every 64 KB.
- **Bit 28**: untouched, unset.
- **Commits**: fork 48c7172d (the join), main dd0ed16e (su_handoff_fill, the kicks).
- **Tests** (main dd0ed16e, fork 48c7172d), through capped.sh: test_fwwriter 583 checks 0 failed; test_fwprog 203/0; test_serupd pass; test_oproto 0 failed; test_fwupdate 0 failed.
- **firmware-pmr171**: rc 0, warnings 37, errors 0; flash guard 59 checks 0 failed; layout ok (4 sections, reset 0x080202f9, store and guard in place), writer ITCM 21,836 B, DTCM 9,788 B, blob at 0x08100000, sectors 8-9 239,572 B free; eeprom, pins, SAI checks ok; bool order 166 files, 0 failing.
- **panelsim** check.py: rc 0, 64/64 scenes, sulink, sulinkref, sulinkout ok.
- **firmware-pmr171-boot**: NOT checked. The detached run (pid 107856) ended with an empty log; no result to report.
- **Device runs, in order** (fwprog's report; each needs the ST-Link restore from the stock backup tested and ready, the owner's OK for each flash write, no key-up): 1. flash the pmr171 image over SWD; 2. a serial update over USB of the same image, confirm on the radio, watch the writer take over and boot back; 3. the same over Bluetooth; 4. a link drop mid-write and a resume; then the coordinator sets HELLO_ACK bit 28.
- **Next**: rerun `tools/build-uhsdr.sh firmware-pmr171-boot > LOG 2>&1` on fork 48c7172d and read its rc, warnings (expect 4), layout check 7's no-writer line and bool order; find why pid 107856 wrote nothing (a lock wait cut off is a guess).
