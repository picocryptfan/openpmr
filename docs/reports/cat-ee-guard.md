# cat-ee-guard: the FT-817 CAT "EEPROM write" and the calibration copies (22 Dec 2026)

From tx-integration-2, item 1. Branch `cat-ee-guard`, base master `9dbee000e`.

## Reachable: yes, on USB and on the RS-232 jack (master `9dbee000e`)
1. USB CDC OUT packet: `uhsdr/mchf-eclipse/drivers/usb/app/usbd_cdc_if.c:320` calls `Pmr171Cat_UsbReceive` under `PMR171_CAT`.
2. `drivers/pmr171/pmr171_cat_glue.c:122-140`: the open protocol (C3 5A) takes its packets first (`:129`), PMR-171 CAT takes packets that start A5 A5 (`:132`), and every other packet goes byte by byte to `ft817_put` (`:138`, defined `:95-99`), then to `Ft817Cat_AddDataOn` (`pmr171_ft817.c:41`), the FT-817 driver's ring.
3. RS-232 (UART7): bytes outside an A5 A5 frame go to `ft817_put` too (`pmr171_cat_glue.c:973,978,997`).
4. The main loop runs the driver: `CatDriver_HandleProtocol` (`pmr171_cat_glue.c:1044`) calls `ft817_service` (`:1070`), which calls `Ft817Cat_HandleProtocol` (`:1039`).
5. The build: `uhsdr/mchf-eclipse/Makefile:224-228` drops `cat_driver.c` from the source list under `-DPMR171_CAT` but adds `pmr171_ft817.c`, which `#include`s it whole (`pmr171_ft817.c:32` on master). `tools/build-uhsdr.sh:202` builds the PMR-171 image with `-DPMR171_CAT -DPMR171_BOARD`.
6. So a 5-byte command `hi lo d0 d1 BC` with `hi` at 0x80 or above reaches `cat_driver.c:1267-1271` (the brief named `:1276-1281`; these are the lines on master `9dbee000e`), which writes config id `addr & 0x7FFF` to the flash store. That is the store's only write in the driver (`:1270`).

## Fix (commit `62eed915f`)
- `pmr171_ft817.c`, under `PMR171_BOARD` only: the driver's call is renamed to `Ft817Cat_ConfigWrite`, which writes nothing and returns `HAL_ERROR`. `cat_driver.c` is not changed, as the file's own rule asks.
- Allow-list, and it is empty. Why an allow-list: a deny-list misses any id added later. Why empty: addresses above 0x7FFF are UHSDR's own addition, not the FT-817's (the driver's FT-817 image ends at 0x1925), so no FT-817 program needs them, and the PMR-171's settings are set from its own menu. Whether any host program uses UHSDR's addition with this radio is not known; none in this repository does (`tools/`, `firmware/` searched for 0xBC writes; `firmware/packet/kissport.c:55` only spots CAT-shaped frames).
- A refused write answers as the driver does for an address it has nothing at (0x1925-0x7FFF): one 0x00 byte. What a real FT-817 answers is not known; the driver answers 0x00 for every write.
- Unchanged: the "EEPROM read" above 0x7FFF (it still reads any id), the FT-817 image below 0x1925 (WSJT-X's 0x7A), and builds without `PMR171_BOARD`.

## Tests
- New `firmware/test/test_catee_glue.c` (`make build/test_catee_glue`, in `make test`): the driver's `FT817_EEPROM_WRITE` case and the guard are cut from the sources by the Makefile. Writes to id 435, TX power ids 97 and 131, SWR coupling 91, PA bias 7, the tuning step (id 4) and every id 0-0x7FFF reach no store write; the driver answers every write with one 0x00 byte, and a refused write gets the same; a write to 0x7A still reaches the image.
- Before the fix (guard empty): 6 failed. After, on `62eed915f`: catee glue ok (0 failed); test_cat all passed; catptt glue ok (0 failed); catfreq glue ok.
- Firmware build: queued to the coordinator's build queue, not run by this job.

## Not covered
- The open protocol (C3 5A) and PMR-171 CAT (A5 A5) were not checked for config writes; only the FT-817 path was in scope.

## Review fixes (fix-321, commit `f7203e2db`)
- The review found that test_catee_glue still passes with the guard moved under a flag no build sets. Now `tools/build-uhsdr.sh` (firmware-pmr171 and firmware-pmr171-rx, before the clean) runs `arm-none-eabi-nm -u` on `drivers/pmr171/pmr171_ft817.o`: it fails unless nm names `ConfigStorage_ReadVariable` (so nm sees the driver's store calls) and fails if it names `ConfigStorage_WriteVariable`. The object is an LTO object (`-flto -O2`); nm lists its references.
- Shown failing: the object compiled with the firmware build's own command (from `make -n firmware`, PMR-171 flags), into a job folder. As is: ok. A copy with the guard's two `#ifdef PMR171_BOARD` lines (32, 46) changed to an unset flag: nm names `ConfigStorage_WriteVariable`, and the check fails (rc 1). The tracked file was never changed. A file that isn't an object fails too.
- Tests at `f7203e2db`: test_catee_glue ok (0 failed), test_cat passed. Firmware build with the new check: queued to the coordinator's build queue, not run by this job.
- Not done here (review nits): `#error` on PMR171_CAT without PMR171_BOARD (nit 3); the "bad-address answer" wording in the comments of `pmr171_ft817.c` and `test_catee_glue.c` (nit 4); the 0xBB read id clamp (nit 5, a later job).
