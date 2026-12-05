# fwprog-1: the serial update's writer program

Running record (job in progress, 5 Dec 2026).
- fw_handoff_t: `firmware/fwwriter/fw_handoff.h` (b722f92d, core_hz 49cb2335), block at 0x20000000 (DTCM base, 4 KB).
- Dispatch: `firmware/fwwriter/fwprog.[ch]` (e1d8a18a), host test `test_fwprog` 203 checks, 0 failed.
- Writer: fork `drivers/pmr171/fwprog/` + `pmr171_fwprog.c` (fork 885f10c7). Writer alone: 21,816 B ITCM, 9,788 B DTCM.
- Layout check 7 and the build's copy of the writer ELF (49cb2335).
- Next: tools/build-uhsdr.sh firmware-pmr171, then check 7's results, then this report.
