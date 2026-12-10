# cat-fill: the CAT replies and controls that were empty or did nothing

Brief `docs/briefs/cat-fill.md`, 10 Dec 2026 UTC. Stock: V3.7.6 from the SWD backup (`tools/stock-ana.sh`).

## Done
- Item 1 (main): `cat_status_live` fills 0x0B d14-d23 as the stock's builder `0x08052fb8` does (sources in `cat_status.h`); 0x2D replies 0x0B's d22, d23 as before. Test `t_cat_fill`.
- Item 2 (main): `cat_ctl_map`, 0x1B d0 2 (`vfo_copy`), 0x52 (`set_clock`, the stock's clamps from `0x08058880`); 0x18's clamp 1-87 (stock 0-87). Each mapping line, the A=B call, the clock call and the clamp fail `test_cat` when taken out (mutation run).

## Next
Fork glue: fill_status from live values, set_level's controls, vfo_copy, set_clock, XIT setter; builds; device rows.
