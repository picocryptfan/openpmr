# ft8-fixes: no decode work during TX, the candidate search in slices, a clean fork build, the Python codec

Brief `docs/briefs/ft8-fixes.md`. Main repo `ft8-fixes`: f839663 (engine), 1d18f9e (FT8_STATE, Python codec, vectors), 803c910 (protocol.md); fork `ft8-fixes`: 41ef75fa.

## Items
1. No decode work during TX: the glue treats TX on, `ts.ptt_req`, `ts.tx_stop_req`, `ts.tune` or a CAT PTT as TX: the ring is drained and dropped, no `fx_feed`, no slice, and `fx_cut` drops the slot being filled and the rest of the slot it falls in (a slot already complete and waiting still decodes after). Test `test_ft8` `test_cut` (a slot cut a third in gives no decode, the next slot decodes, `cut_slots` 1).
   Where the protections run: the SWR trip, the TOT and the other TX protection (`Pmr171TxProtect_Tick`), the PTT on/off handler (`RadioManagement_HandlePttOnOff`) and the SWR reading (`RadioManagement_UpdatePowerAndVSWR`) all run in the main loop (`UiDriver_TaskHandler_MainTasks`), gated on SysTick every 10 ms, not in an interrupt (the comment there says "on SysTick", but it is the main loop timed by SysTick). So a long pass delays every one of them: this is why the slice bound matters.
2. Search split: `fx_search_step` (`firmware/ft8/fx_search.h`, code in `fx_engine.c`): ft8_lib's search with the same sync scores, heap and order, `cfg.search_rows` rows a slice (`FX_SEARCH_ROWS` 4: 30 slices of the 120 rows; a row is one time_sub, freq_sub, time_offset with all ~448 bins). Test `test_search`: equal to `ftx_find_candidates` exactly (FT8 and FT4, min score 0 and 10, rows 1, 4, 7, 1000); `test_sliced` lists still match. Decode slices after the search: 1 candidate a pass (`FT8_SLICE`, was 4).
   Host (loaded machine, another job's build running): the search 32.7 ms whole, the longest 4-row slice 1.23 ms; a 4-candidate slice up to 5.6 ms, so about 1.4 ms for one. Factor stated: 15x for the M7 at 480 MHz, so about 18-21 ms a slice, near the 20 ms aim; the device count settles it. FT8_STATE gains u32 `slice_cycles`, the longest slice in DWT cycles since FT8/FT4 was turned on (`docs/protocol.md`; decoders accept the 6-byte form of an older radio, as ft8-web's brief says; C and Python tests).
3. Warnings: ft8_lib's sources build with `-w` from a pattern rule in the fork `Makefile`; the submodule untouched. Count: see Checks.
4. Build files: ft8_lib's objects and .d files go to `mchf-eclipse/build-ftl/` (gitignored by `build-*/`).
5. Python codec (`pmr171/pmr171/oproto.py`): 0x90-0x93, `CAP_FT8`, FT8_LIST lines; 5 good and 7 bad vectors in `vectors.json`, checked by the C test (56 good, 29 bad) and pytest (33 passed). Protocol row 0x90 had a "u16 len" the code never wrote: fixed to the code.

## Notes
- `firmware/Makefile`: `build/test_ft8` doesn't depend on `ft8/fx.h`, so a header change needs the binary deleted first (seen here; not changed).
- web tests on this branch: the 2 vector tests fail until `ft8-web` adds 0x90-0x93 to `web/oproto.js`; the vectors' field names are now `mode clock utc_ms slice_cycles`, `slot mode flags lines[snr dt_cs hz kind text]`: ft8-web's codec must use them.
- The audio feed (up to 2048 samples, FIR and FFTs) is the other long part of a pass; not measured.

## A device run would confirm
1. FT8_STATE `slice_cycles` after a few slots on 14.074 MHz: under 9.6 M cycles (20 ms).
2. A key-up mid-slot: no decode of that slot, `cut_slots` counts it, PTT release and SWR trip timing unchanged.

## Checks (runner log, verbatim summary lines)
    == fork commit
    41ef75fa FT8 glue: no feed or slice during TX or a pending key-up, DWT slice count; ft8_lib objects in build-ftl, warnings off
    8601023 Report: ft8-fixes, running record
    == host checks
    check test rc=0
    calib: ok (0 failed)
    test_expander: all pass
    test_rfpath: all passed
    bk4819: all passed
    exp4: all passed
    27
    oproto vectors: 56 good, 29 bad
    tx cut: 1 slot cut, 2 decoded
    sliced decode: 6 decodes, 38 slices of up to 4 of 140 candidates; host: whole 31.7 ms, the search 17.3 ms in 30 slices of 4 rows, the longest 0.67 ms; the longest slice after it 3.06 ms
    hamlib rc=0
    make: Leaving directory '/home/user/Work/pmr171-wt/ft8-fixes/firmware'
    33 passed in 0.20s
    panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 5/5 scenes pass
    web rc=1
    ✖ every bad channel payload is refused with its error (2.653218ms)
    ✖ every good vector both ways (9.21566ms)
    ✖ failing tests:

## Next
- If the runner was still going at hand-back: its log `run.log` in the job's log folder holds the builds' rc, warnings and the ft8_lib tree count.
- Coordinator's addition 2 (not done, budget): send FT8_STATE when a link takes control or says HELLO with the FT8 cap, and when the menu changes the mode; host test in `test_opports` or the oproto glue's test.
