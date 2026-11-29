# chan-trace: the stock channel record, field by field, and the channel mode

Brief: `docs/briefs/chan-trace.md`. Static reading of the V3.7.6 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small scripts in the job's analysis folder. No device, no build of the fork, no code changed but header comments. Written 29 Nov 2026 UTC.

## Status
Started. Next: trace the channel save `0x08050df0` and recall `0x080551f8` for the record's offsets.
