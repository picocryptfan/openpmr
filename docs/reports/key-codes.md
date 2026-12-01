# key-codes report

Branch `key-codes` in both repositories, from master `ca206a6` and fork `08f63704`. Brief `docs/briefs/key-codes.md`. No device calls; the fork change is not built (the coordinator builds).

1. No global in image G held the last key code: the debounce state `km_state` is static and keeps only the keys down now, `km_phys` the last scan's bits. So, fork `6e570c82`: `volatile pmr171_keylog_t pmr171_keylog` in `pmr171_keys_glue.c` (type in its header), 4 words: magic `0x4B455953`, the last key event (code, short or long, panel or link), an event count, a bit per code seen. `Pmr171Keys_Scan` writes it on each debounced event, before the channel screen or the key map take it, so unnamed codes are logged too. Nothing else reads or writes it.
2. Runner row (main `5a38cb3`): the brief's name `keys` is taken (the stock firmware's key watch row), so the row is `key-code ELF`. It finds `pmr171_keylog` with `arm-none-eabi-nm` (as `diag`), reads the 4 words once with `mdw` (no halt, no write), and prints the last code, its kind and source, and every code seen, each with its name from `firmware/keys/keys_map.c` (matrix and direct tables) or "unnamed". No magic: exit 3. Host tests: 3 new (`test_key_code_*`); the two tests that check the "only ... take a file" refusal now include `key-code` in the expected message.
3. Plan (docs `68a98fc`): `docs/device-runs.md` gains the row in its table and step 8 in "Plan: the keys on the main screen": the owner taps SPLIT, R/X, A/B, DSP, `.` and Power one at a time, the row after each; then the coordinator names them in `keys_map.c` and gives them jobs in `firmware/uikeys/`.

Needs the coordinator: image G as built from fork `08f63704` has no `pmr171_keylog`, so the row refuses it. Naming the keys in image G's session needs image G rebuilt from the fork with `key-codes` merged.

Notes: seven codes (2, 5, 9, 12, 16, 29, 30) for six keys, so one may never fire. The block sits in `.data` (AXI SRAM, cached): a fresh press can lag in a debug read, so the step says to read again if the count hasn't moved. Power is code 16 (PC8) only as a candidate; the step asks for a short tap only.

Tests on main `5a38cb3` (code), `~/Work/.venv/bin/python -m pytest -q tools/swd`: 172 passed. `firmware/` unchanged, so no `make -C firmware check test`.
