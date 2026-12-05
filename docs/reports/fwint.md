# fwint: the serial update joined up

- **Join**: `Pmr171Update_SerialGo` (fork `pmr171_fwupdate_glue.c`, weak stub gone) fills a static `fw_handoff_t` through the new portable `su_handoff_fill` (`firmware/fwupdate/serupd.c`) and calls `Pmr171Update_Handoff`; port 0 is USB, 1 Bluetooth; variant 0 and `pmr171_rfpath_model` as BEGIN's checks use; floor `SU_FLOOR_MV`; takeover_links 0; battery capped at 65,535 mV. Returns `FW_R_NONE` only when the image has no writer. Test: `test_serupd` t_handoff, field by field over a block of 0xEE.
- **Kicks**: `hash_image` kicked only when the offset landed on a 4 KB line, so with a held first chunk of 992 or 32 bytes the first pass never kicked (1,180,736 bytes read unkicked: `test_fwwriter` test_end_kicks failed before the fix). Now a kick at each pass's start and every 64 KB.
- **Bit 28**: untouched, unset.
- Next: commit, then the checks.
