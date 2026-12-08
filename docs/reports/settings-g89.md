# settings-g89: groups 8 (Links) and 9 (Radio) into the table

Branch `settings-g89` in both repositories (base main ce7f6d67, fork 52334aa3, `integ-8`).

## Rows moved

- Group 8 (main and fork, see commits below): USB to the PC 436, RS-232 CAT 438, PTT by USB RTS 409 (`EEPROM_ENABLE_PTT_RTS`, TX flag, as the link's `tx_ids` had it). Setters set the value alone, as UHSDR's cases did; each is read where it is used.

## Next

- Group 9 rows, then the checks.
