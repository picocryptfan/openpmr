# rx-sound report

Branch `rx-sound` in both repositories. Fork base pmr171 3bbdae57, main base master 56a4aed with origin/master merged to 6c9452b (the coordinator's thirds note; cdc4daf, the waterfall to the last row, not merged: no calls left for item 3).

## 1. Where the settings come from (fork 3856ec60, main b2e2b86)
- After a stock restore, sectors 10 and 11 hold no "P171 stor" marks, so `Flash_InitA` formats them (erase, then the receive and valid marks). If that works the store is empty: every read fails and each setting takes its own default, one entry at a time, with `load_default` false. Confidence high, from the code.
- That path explains the 300 Hz: `UiReadSettingEEPROM_Filter` set SSB to the 3.2k BPF only when `load_default` was true; otherwise the per-mode memory stays 0, the first path the mode allows, which is 300 Hz for SSB and CW (the stock does the same, `docs/stock-firmware.md` BW).
- It does not explain NR+NB: `ts.dsp.active` defaults to 0. If the format failed, `configstore_in_use` is `CONFIGSTORE_IN_USE_ERROR`, and UHSDR's `ConfigStorage_ReadVariable` returned 0 ("read") for it without writing the value, so each setting took stack leftovers, any byte 0-255 for `ts.dsp.active`. Confidence medium: the next `diag` read tells (store state below). A key press is the other way NR and NB come on.
- Our record check does not pass on the stock's data (no marks: no valid page).
- Fix: `LoadEepromValues` first checks for our record (`mv_cfg_has_record`: the flash store, `EEPROM_NUMBER_OF_ENTRIES` read and 1 to `EEPROM_FIRST_UNUSED`); without one it loads every default at once (`load_eeprom_defaults`). With no store, a read now returns "not read" on the PMR-171. Defaults: SSB 3.2k BPF (audio-ear), CW 500 Hz, AM 6 kHz, FM the first path; NR and NB off (`ts.dsp.active` 0, NB setting 0); AGC slow (UHSDR's 2: the stock's AGC default is not in `docs/stock-firmware.md`, not changed).
- `pmr171_diag` gains `rx_set` (mode, `ts.dsp.active`, AGC mode, NB setting) and `rx_store` (filter width, record found, loaded, store state), set at each strip redraw and at load. The `diag` row reads 18 words when the symbol is 72 bytes, 16 on older images, and decodes both words.
- Tests: `test_mainview` (record check cases), `test_run.py -k diag` 15 passed (new `test_diag_decodes_rx_settings`; it failed first on a shadowed word count, fixed). The loader itself is not host-built (it pulls in UHSDR's whole `ts`).

## 2. 1 MHz step (fork 3856ec60, main b2e2b86)
- `uk_steps` gains 1 MHz (`UK_STEPS` 7); the press cycles 1 kHz, 10 kHz, 100 kHz, 1 MHz, 1 Hz. The underline uses `mv_step_char` (1 MHz is 8, already there). The label comes from `mv_fmt_step` ("1 MHz"). Tests: `test_uikeys` 636 checks, `test_mainview` 0 failed.
- Note: up and down tune 10 steps, so 10 MHz a press at 1 MHz.

## 3-5. Not done (calls)
The spectrum as `drawSpec` with the thirds split and the waterfall to the last row, the screen faults in the photo, and mode by band are left.

## 6. Plan
`docs/device-runs.md`, "Plan: settings at the first start and the 1 MHz step (rx-sound)".

## Checks
`tools/job-checks.sh .` started 15:12 UTC on 31e8839 (fork 3856ec60), pid 2581079, still queued after three waits (only its start line in `build/job-checks.txt`): handed to the coordinator. Not counted as passed. Host: `test_mainview` 0 failed, `test_uikeys` 636 checks 0 failed, `test_run.py -k diag` 15 passed; the full `test_run.py` was not run on its own (over 200 s).

## Next
Merge origin/master (now past b228cda and 89b9354) into `rx-sound`, then in a fresh job: item 3 with the owner's new layout (top rows 0-59, spectrum 60-119, waterfall 120-239 under the key line; frequency baseline 41, meter y 22, VFO line baseline 56), item 4 (panelsim scene first), item 5 (mode by band), item 5a (waterfall measurements, then the cheap fixes). The commit after this one leaves this report's text to the next job.
