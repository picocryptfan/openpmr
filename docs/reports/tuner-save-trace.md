# Tuner match save: does it survive a power-off (tuner-save-trace)

Traced on master 1e030df4, 21 Dec 2026. Code reading only: no radio, no build, no tests run. Paths below are under `uhsdr/mchf-eclipse/` unless they start with `firmware/` or `tools/`.

## Result

A tuner match is in flash within one 10 ms tick of the tune's end, before the power key or a pulled supply can matter. Cases (a) and (b) keep the match; no fix is needed, so this job stops at docs (brief step 3 does not apply). One gap found: a failed flash write of the tuner record is not retried (finding 4).

## 1. The path from `ConfigStorage_WriteVariable` to flash

- Build: `firmware-pmr171` passes `-DPMR171_CAT -DPMR171_BOARD -DPMR171_TUNER_RELAYS` with `BUILDFOR=H7` (`tools/build-uhsdr.sh:75`, `:202`). `USE_CONFIGSTORAGE_FLASH` is defined for every board (`hardware/uhsdr_board_config.h:183`).
- Store chosen at start-up: `ConfigStorage_Init` sets `configstore_in_use` to FLASH when `Flash_Init` succeeds, else ERROR (`misc/config_storage.c:196`). On the PMR-171 there is no serial EEPROM detection (`:202`, type NONE). The RAM cache mode is entered only from I2C (`drivers/ui/ui_configuration.c:1695-1698`) or through `ConfigStorage_CopyFlash2Serial`, which is compiled out on the PMR-171 (`misc/config_storage.c:43-49`). So on this build the store is never a RAM copy waiting for a later flush.
- Write: `ConfigStorage_WriteVariable` (`misc/config_storage.c:146`) goes to `Flash_UpdateVariable` (`:159`; the I2C branch is compiled out, `:149`). That reads the current value and, only if it differs, calls `Flash_WriteVariable` (`misc/v_eprom/uhsdr_flash.c:1198-1211`), which programs one 32-byte flash word in the valid page at once (`pmr171_write_to_page`, `:968-979`; `Flash_Program`, `:606`, with a read-back of the word, `:655`). It returns only after the program and read-back are done. Its result is kept in `pmr171_store_state[1]` (`:1242`).
- Sectors: the store's two pages are sectors 10 and 11 at 0x08140000 (`misc/v_eprom/uhsdr_flash.h:40-48`). Every program and erase is checked against 0x08140000-0x081BFFFF, sectors 10-13 (`misc/v_eprom/pmr171_flash_guard.h:19-27`; `Flash_Program` `uhsdr_flash.c:614-619`, `Flash_Erase` `:265-271`). Sectors 0, 14 and 15 are refused by that check, and the serial EEPROM is never written on this path (`config_storage.c:149`, `:202`).
- When the tuner writes: a tune that ends matched (or bypass kept) sets `rec_dirty` (`drivers/pmr171/pmr171_tuner_glue.c:331-332`). `Pmr171Tuner_Tick` runs from the main loop at most every 10 ms (`drivers/ui/ui_driver.c:8333-8343`), and in its first RX pass that is not starting a tune it calls `save_record` (`pmr171_tuner_glue.c:492-493`), which defers itself while TX is still on (`:620-624`). `write_changed` writes only the ids whose stored value differs (`:607-615`).
- Size of a save: each match slot uses 3 ids (A, B at 571-618; C, the SWR and a 6-bit check, at 964-987; `drivers/ui/ui_configuration.h:685`, `:752`), so a save writes 3 flash words per changed slot.
- How long: not measured. Each id is one flash word program plus a read-back; no datasheet figure is in the repository (`docs/reports/channels-store.md:32` gives figures from memory, marked not checked). Once every 4094 slot writes (`uhsdr_flash.c:332`) the write that finds the page full also moves the store: the other sector is erased if needed, the new value goes in first, the live ids are copied, the old sector is erased (`:1223-1238`, `pmr171_finish_transfer` `:1067-1098`). A sector erase "takes seconds" per the code's own note (`:294`); not measured.
- Start-up when the copies disagree: there is no second copy of the store to disagree with. Reads come from a RAM table rebuilt from flash, marked stale by every program (`uhsdr_flash.c:611`, `:1187-1196`). An interrupted page move is finished at start-up (`Flash_InitA`, `:1125-1174`). The tuner reads its ids once (`pmr171_tuner_glue.c:258`, `:630-644`) and empties any slot whose check fails (`firmware/tuner/tuner.c:1181-1183`, check `:1003-1012`). The tuner core's RAM copy and flash can differ only if a write failed (finding 4).

## 2. What the next start-up recalls

- (a) Power key: the match was written at the tune's end. The power key's path (`UiDriver_PowerDownCleanup`, `ui_driver.c:5410-5440`) saves the menu settings through the same store; no settings table entry uses the tuner ids (only `pmr171_tuner_glue.c` references them). The match is recalled. The only exposure is a power key pressed between the tune's end and the next RX tick (about 10 ms): the power-off path does not flush `rec_dirty`.
- (b) Power pulled a few seconds after the unkey: the write ended a few ms after the unkey, so the match is recalled. Exception: the one save in about 4094 that moves the page takes as long as the erases; a cut then is case (c).
- (c) Power pulled during the write: a torn flash word fails its complement check and is skipped, so that id reads its previous value (`uhsdr_flash.c:870-890`). `write_changed` writes all C ids before the A and B ids (`pmr171_tuner_glue.c:609`), so a cut between them leaves a slot with a new C and an old A or B: its check fails and the slot comes back empty, the old match lost with it, rather than a wrong match. The check is 6 bits (`tuner.c:1003-1012`): whether some torn mixes can still pass it is not checked here. A cut during a page move: the new value is already in the new page, and `Flash_InitA` finishes the move at start-up (`uhsdr_flash.c:1139-1170`).

## 3. Fix

Not needed for (a) or (b). Not built.

## 4. Findings for a later job (not changed here)

1. A failed write is lost silently: `write_changed` ignores `ConfigStorage_WriteVariable`'s result (`pmr171_tuner_glue.c:613`) and `save_record` has already cleared `rec_dirty` (`:619`). The tuner then uses a match flash does not hold until the next power cycle. Only `pmr171_store_state` records the failure. High confidence from the code; how often a write fails on this radio is not known.
2. A power key in the ~10 ms between a tune's end and the next RX tick skips the save (see 2a). Low impact.

## 5. Receive-only radio check (a row for the coordinator; not run)

No TX, no TUNE. It needs at least one stored match on the radio (from an earlier tune); whether the test radio holds one now is not known. Link tuner memory commands exist only on `origin/tuner-link-mem` (PR #115, open): `TUNER_MEM` 0xA7 lists the 24 slots, `TUNER_MEM_CLEAR` 0xAF clears one or all (`pmr171/pmr171/oproto.py` on that branch, lines 75, 183, 191). On master the only path is the app page's clear-all (`drivers/pmr171/pmr171_uiapps_glue.c:2751`).

1. Flash a build with #115. RX, tuner idle. Read `TUNER_MEM` over the link and save it to the row's own file. Read the store over SWD read only: `pmr171_store_state` (`tools/swd/run.py:1270`) and a dump of 0x08140000, length 0x40000 (sectors 10-11); decode ids 571-618, 879 and 964-987 (virtual address = `VAR_ADDR_START` + id, `uhsdr_flash.c:309-311`). Expect the link list and the dump to agree.
2. Case (a): `TUNER_MEM_CLEAR` one stored slot; read `TUNER_MEM` (slot empty) and `pmr171_store_state[1]` (low half 0, count up by 3 or fewer per changed slot). Power off over CAT (`0x0C`, `pmr171_cat_glue.c:546-552`), power on (the power key: who presses it, not known). Read `TUNER_MEM`: expect the slot still empty and the others as in step 1.
3. Case (b): clear a second stored slot; within 2 s cut the power. On the battery this needs the owner (pull the battery) or an SWD reset as a stand-in for the MCU; whether an SWD reset keeps the radio's power latch on is not known. Power on; expect the slot empty.
4. Pass: each row's file holds the before and after lists and store state; any slot that comes back holding its old match fails the row.

## Since then (22 Dec 2026)
Checked in batch 4 (b91f7189c), 22 Dec. This report is as written on 21 Dec.
- Finding 4.1 (a failed write is lost) is fixed by #231 (tuner-write-retry, merged; commit 3ff1ba3f4): `pmr171_tuner_glue.c` `write_changed` counts failed writes and `save_after` retries them in receive, 4 tries 5 s apart, then shows one note.
- #115 (tuner memory commands, "open" in section 5) merged on 21 Dec, so step 1 no longer needs the `origin/tuner-link-mem` branch.
