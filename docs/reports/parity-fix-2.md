# parity-fix-2: saves on change, erase without the freeze, knob speed-up, CAT replies

Job parity-fix-2, 3 Dec 2026. Main `parity-fix-2` from 50333c6e, fork `parity-fix-2` from 8cb84b0c. No device. Line refs: fork `mchf-eclipse/`.

## Items

1. **Settings saved on change (parity-ui 6), fixed.** `UiDriver_AutoSave` (ui_driver.c) hashes, every 500 ms, the RAM a save writes (`UiConfiguration_SettingsHash`: the config table's values, VFO band memories, frequency, band, mode, transverter offsets, filter memories; FNV-1a, about 600 short reads). Once the hash has stood 10 s unchanged and differs from the last saved, it runs `UiConfiguration_SaveEepromValues` in RX only (not with PTT asked, powering down, a CAT band sandbox up, or a channel erase busy); a failed save retries after 60 s. Timer logic `uitime_save_due` in `firmware/uitime/uitime.h`, test `test_uitime`. Word `pmr171_autosave` [saves, failures].
   Wear (heavy guess): 300 saves a day × about 4 changed values (frequency high/low, mode, one more) = 1200 flash words (32 bytes each) a day. The store's page (sector 10 or 11, 128 KB) holds 4094 words; after a transfer about 700 are live, so a transfer and one sector erase every ~2.8 days, each sector every ~5.6 days, ~65 erases a year against the STM32H7's 10 000 (datasheet figure, from memory): over 150 years. One save: only changed values are written (`Flash_UpdateVariable`), one 32-byte program each; the cost is the ~670 look-ups, each a backward scan of the page, tens of ms (guess, not measured). Every ~3 days that save also holds the page transfer's 128 KB erase (seconds), at a quiet moment; before, it fell at power-off.

## Next

- Items 2-5.
