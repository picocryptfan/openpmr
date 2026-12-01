# rx-keys: the DSP key, the store's 0x05, and the key timing

Branch `rx-keys` here and in the fork. Written 1 Dec 2026 by the job.

## Done
1. **Keys** (main 10096d2): code 2 DSP, 9 SPLIT, 5 R/X, 12 A/B, 29 `.` named (likely) in `keys_map.c` and routed in `uk_key_of_code` to UK_DSP, UK_SPLIT, UK_RX, UK_AB (swap A/B, long copy, already in the map), UK_DOT. `test_uikeys`: the codes, and DSP routed on the main screen opening the DSP panel (failed before: code 2 gave UK_KEYS). uikeys 7070 checks, 0 failed.
2. **Short then long**: `keys_step` gives a long only when the key's bit is stable again for 1.5 s after the short's release, so either a second press or a line reading held after the release (stuck or ghost); the code allows both. `test_keys` `test_tap_once`: a 200 ms tap gives one short and no long; a re-read 40 ms after the release gives the long. Fork 97bb3c58: `pmr171_keylog` gains a `timing` word (held ms, ms since the event before); `key-code` prints it when the image has it.
3. **Store 0x05**: set at `ConfigStorage_Init` (`misc/config_storage.c`) when `Flash_Init` fails; no EEPROM check is involved on the PMR-171 (detection is compiled out, a guard doing its job is not the cause). Likely cause (by reading, not seen on the radio): the fork's HAL is V1.2.0, whose `HAL_FLASH_Unlock` writes the keys only when both banks are locked; with bank 1 left unlocked by what ran before (guess), bank 2 stays locked and every erase and program of sectors 10-11 fails. The host stub always said OK, so `store-h7`'s harness could not see it. Fix (fork 97bb3c58): the store's four unlock sites unlock bank 2 on its own (`HAL_FLASHEx_Unlock_Bank2`); no new write path, same sectors, same guard. Test: `case_one_bank_unlocked` (stub models the locks): flash store 18/18 cases.
4. **diag**: `pmr171_store_state` (Flash_Init's result, the lock bits before and after the unlock, the last save's result and the save count), read by `diag` as `store state` when the image has it.
5. **Plan** in `docs/device-runs.md` (rx-keys).

## Warnings
- The unlock cause is a guess until the `store state` line is read on the radio; if it reads `ok` and the store still is 0x05, the cause is elsewhere (an erase or program error: the next step is to keep `pFlash.ErrorCode` in the same word).
- Not run: the before-fix flash case (it fails by construction: the old unlock leaves bank 2 locked).

## Checks
See the last line below (job-checks on the final commits).

## Next
- Power key: PC8 (direct input 0) is not set up (`km_direct` reads it as released) and the stock's path to PC13 is untraced (`hardware-reference.md`); making its short press reach UK_PWR needs PC8 read on the radio first (diag's `power key` line has polls 0). Left out: risky without that read.
- Item 3, mode by band: not done (calls). The band list's `UK_A_SET_BAND` path in `pmr171_uikeys_glue.c` is the place; LSB below 10 MHz, USB above, FM on 2 m and 70 cm, with a host test in `test_uikeys.c`.
- Codes 30, 11, 14 and 16 on the panel stay unnamed.
