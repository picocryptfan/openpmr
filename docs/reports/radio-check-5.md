# radio-check-5 report (10 Dec 2026, 19:13-19:17 UTC, receive only)

Brief `docs/briefs/radio-check-5.md`. ELF merge16-5f3048bc (master 1cd9a96b, fork 5f3048bc). Scripts `rc5.py`, `rc5lib.py` (from rc4.py), evidence `r1.json`-`r7.json` in `$CLAUDE_JOB_DIR/tmp/rc5/` (not committed). No PTT, TUNE, key-up or keys pressed; CAT sent: 0x42, 0x49, 0x25, 0x0A, 0x0B, 0x2D. One flash write: the install. Audio settings not touched (mute not read).

1. Install: PASS. `flash-boot-test --write` rc 0, sectors 1-9 read back ok, core running; `pmr171_calib_imported` 1; `diag` "problems: none"; link back.
2. 0x42: PASS. From VFO: 1 echoed, chanui 1 (CUI_CHAN, no list), RX frequency changed; 0 echoed, chanui 0, RX back to the VFO's; 2 echoed, chanui 0, nothing changed.
3. CHAN_READ 0-999 at once: PASS. 1000 CHAN frames, indexes 0-999 in order, one CHAN_END, last; 0 ERRORs; 0.33 s.
4. Import channels: PASS. Step 1 answered SETTING flags 4 (bit 2), "Replaces every channel stored"; step 2: "Done". Ours before: 192 in use, 192 RX in range, 192 valid mode, 158 named. After: 34/34/34/33. Sector 14 (save-store, read only): 34/34/34/33, all-valid 33 both: match. Copy deleted (`s14_deleted` true).
5. 0x49 with a made-up key: PASS. Key slot setting (620) 1; KEY_LIST before: no slot present. KEY_SET slot 1 (32 random bytes, made-up net name; the raw log holds 0 bytes of KEY_SET): slot 1 present. 0x49 on: echoed, `pmr171_hop_on` 1, HOP_STATE on 1, Hop 1. 0x49 off: echoed, 0, 0, 0. KEY_CLEAR slot 1, then KEY_LIST again: no slot present.
6. CAT 0x25: PASS. Layout before 1 (2/5). 0: echoed, 1 (2/5, kept); 1: echoed, 4 (spectrum only); 2: echoed, 3 (waterfall only); 3: echoed, 3 (unchanged). Put back to 1 by SET_STEP on row 561; read back 1.
7. Receive and end state: PASS except the store, not known. 40 m USB: CAT 0x2D S byte 7 x4, 0x0B reply's frequency on 40 m, `diag` "problems: none". End: 3.503 MHz, STATE mode 0 (LSB), split flag 0, TX Hz = RX Hz, Hop off (setting 0, HOP_STATE 0), chanui 0 (VFO), "USB control" 1 (Allow), final `diag` "problems: none". RIT and XIT: not read (STATE carries no offset field): not known.
   - STATE flag bit 3 (TX lock on) was set at row 6's start and at the end; this run did not change it. Whether it is meant to be on is not known.
   - Store: `verify-store` compares with the 27 Nov backup: sectors 11 and 15 match; 10, 12, 13 (ours) and 14 differ. That is no verdict on ours' store: its validity is not known. Sector 14's hash was 5bdda706 at radio-check-4b's save-store (17:20) and at this run's (19:15, after the import), so the import did not write it. It was ee3f8e56 on 7 Dec 23:58 and 9ab053f7 on 5 Dec: what wrote it in between is not known (the records hold no writer).

## Flash error flags (`flash-state`, read only, never cleared)
Before the install: SR1 RDPERR RDSERR, SR2 RDPERR (left from earlier). After the boot, after row 3, before and after the SWD sector 14 read, and at the end: SR1 and SR2 clear. No step of this run set them; row 67 of `docs/hardware-unknowns.md` has the line.

## Finding (code, not a failure on the radio)
- Key slot numbering: setting 620 runs 1-4 (`firmware/settings/settings.c:427`) and goes straight to `pmr171_crypt_slot` (fork `pmr171_uiapps_glue.c:628`), which hop uses as the slot index (fork `pmr171_hop_glue.c:91`); key slots are 0-3 (`firmware/keyslot/keyslot.c:21,45,89`, KEYSLOT_COUNT 4). So setting 1 is KEY_SET slot 1 (the second), slot 0 is never used by hop, and setting 4 can't find a key. Setting 4 was not tried on the radio: its effect there is not known.
- The script's first row-5 try stopped before any link or key (a SWD symbol read refused the unaligned byte `pmr171_crypt_slot`); the second used the setting instead.

## Next
Coordinator: decide on the key slot numbering; a row for ours' store validity needs a command that judges it.
