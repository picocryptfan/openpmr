# start-trace: start state, the 0x55-0x64 save, MESSAGE, RADIO's bus, 0x44's fields

Brief: `docs/briefs/start-trace.md`. Static reading of the V3.7.6 app (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small scripts in the job's analysis folder; UHSDR read in the fork, unchanged. No device, no build, no code changed. Written 29 Nov 2026 UTC. `ts` = `0x2405d3a0`.

## Commits
See the end of this file.

## 1. Start state (high unless marked)
- The stock keeps UHSDR's settings loader (`0x0804a250`, UHSDR's `UiConfiguration_LoadEepromValues`): band/mode read as one split value (mode `ts+0xb3`, default 1 = LSB, range 0-8; band index `ts+0xa9`, default 1, range 0-16), then the frequency (default 0, so the band's default through the limit check). With defaults requested (the settings reset) the mode is forced to LSB, as in UHSDR. UHSDR's band default is 0 (80 m); the stock's is index 1 (which band that is in the stock's band table: not read).
- The filter path is never saved or loaded. The only stores to `ts.filter_path` (`ts+0x10e`) are the RX setup (`0x08033728`, UHSDR's `AudioDriver_SetRxAudioProcessing`, query `PATH_LAST_USED_IN_MODE`) and the set-path routine `0x0805143c` (CAT and menu, path clamped 0-87). The only stores to `filter_path_mem` (`ts+0xdc`) are `NextApplicableFilterPath` (slot 0) and UHSDR's `AudioFilter_SetDefaultMemories` (`0x080346b0`, FM slots 1-3 = paths 1-3). No code or data word holds either address.
- So every power-up, not only a reset, starts with path 0 and empty memories: the first RX setup takes the first path above 0 whose mode mask has the filter mode (computed from the path table): CW and SSB path 4, AM (and SAM) 66, FM 1. The path then sticks per mode until power-off. This settles bw-cat-trace's inference (now high; "ts starts zeroed" is medium: the startup copy was not read).
- UHSDR is the same apart from the band: it saves `filter_path_mem` in its config store (`UiReadSettingEEPROM_Filter`), the stock dropped that, so the stock forgets the chosen bandwidth at power-off.

## Next
Item 2: the 0x55-0x64 save.
