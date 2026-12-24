# bt-modes: the stock's two Bluetooth module families and their entries

Trace lane, read only, on the stock image (V3.7.2 analysis in `~/Work/pmr171-ana-save-trigger`), 29 Nov 2026 (corrected 23 Dec 2026: the backup is V3.7.2). No device calls. Marks: high (read in the code), medium (code plus one inference), guess. `S` = `0x2405D3A0`.

Brief and code differ on one point: the stock keeps no RAM flag for the family. The choice lives in a register during set-up only; the one byte it leaves is `S`+0x45A ("module set up", both families). The family can still be told on the device from the module's replies (check 2).

## 1. The probe at 0x0805DF88 (high unless marked)
- USART1 is set to 115200 (`0x08093D44` sets the baud), then `AT+QV` is sent, and the reply must contain `QV`. If it does, that's family A. If not, `AT+BAUD` is sent, and a reply containing `BAUD` means family B (`0x0805E2B8`). With neither, the port drops to 9600 and sends `AT+BAUD8`; an `OK` sets `S`+0x45A and ends set-up for this boot with no names sent, so the module comes up at 115200 next boot (medium). Otherwise it goes back to 115200 and tries again, 3 times at most.
- The name comes from the model index `S`+0x5A2 (0 to 7: Q900, AILUNCE, QR20, TBR-119, PMR-119, SJR-188, PMR-171, MX-1000; the order is the string table's, medium). Each name is checked with a query first and written only when the module doesn't already report it.
- Family A: `AT+TD` and `AT+TM` read the two names, and `AT+BD`/`AT+BM` write them. Then `AT+CA30`, `AT+BG0`, and the BLE service FFF0 with characteristics FFF1 and FFF2: `AT+T6`/`T7`/`T8` read them, `AT+UU`/`U1`/`U2` write them. No reset, no PIN.
- Family B: `AT+NAMA` reads the name, and `AT+NAME`/`AT+NAMA` write it. Then `AT+CALEN1`, `AT+VOLUME5`, `AT+SING`, `AT+MICVL5`, `AT+RST`. No UUID commands, no PIN.
- At the end, `0x0805479C(1, !S+0x45A, "The BT module was not detected")` reports the result. `S`+0x45A drives the status bar's Bluetooth icon (x 0x11C, drawn by `0x08059DB0`, which compares it with a copy at `0x24033DEB`) and is read at `0x0803ACFA`, `0x080530E4`, `0x0805472E` and `0x080566B6`. One write at `0x080947E8` sets it when `S`+0x454 is set; what 0x454 means is not settled (it is also set in a shutdown-like path at `0x0809566A`).
- FFE0: family A writes FFF0 at every boot, and family B sends no UUID commands, so its BLE service keeps the module's default. FFE0 with FFE1 is the usual default of cheap BLE modules (guess), so the PC scan's FFE0 points to family B on this unit (medium-guess). It could also mean family A's UUID write didn't take (guess).
- Which chips: family A's set (`QV`, `TD`/`TM`, `BD`/`BM`, `CA` volume 0-30) matches the public command sets of the KT1025A/BT201 class of dual-mode audio modules. Family B's `BAUD8` = 115200 and `NAME` match the JDY class (guess for both).

## 2. The entries (two names, the same for both, from one dual-mode module)
- The headset-style entry is the module's classic audio side: hands-free (`CALEN1` likely enables calls on family B; `MICVL5` sets mic level 5) and/or A2DP for MUSIC (medium-guess). It carries analog audio only, nothing to the processor.
- The entry that asks for a code is either classic SPP or a BLE bond request. The serial stream reaches USART1 either way: the stock's own A5 parser on USART1 (cat-trace), the 5-byte FT-817 commands, and the Bluetooth mic's `04 00 00`/`04 00 01` (PTT on at `0x08094308`, which returns early if `S`+0x1E1 bit 3 is set; PTT off at `0x08094370`). Uses: the QRadioBLE app (BLE, FFF0 on family A), HAM-BOX, FT8CN's control (medium).
- Why a code fails: neither family's set-up sends a PIN command, so the module keeps its factory PIN. The code doesn't show it; such modules usually ship with 0000 or 1234 (guess). If both fail, the entry may need a module command we don't send (guess). The PC's BLE link needed no code (owner's scan).

## 3. Audio path (medium unless marked)
- The MUSIC app's toggle `0x08058D28` (called from the app dispatcher at `0x080593BE` and `0x08059522`) uses `S`+0x64 bit 6 as "Bluetooth audio on". On open, it calls `0x0805DF1C(1)` (`AT+VOLUME` until it reads 15, else `AT+VOLUME15` and `AT+RST`), clears switch 0 (expander 0 bit 14, receiver audio, per radio-trace), and sets switch 1 (expander 0 bit 8, Bluetooth audio, guess). Setting switch 1 writes expander 2 bits 11-13 to 0,0,0, against 1,1,0 for switch 0 (`0x0806D418`, expander cache `0x24000B20`). On close, it does the reverse, with volume back to 5. `0x08058DE4` also sets switch 1 (not traced).
- Family A takes `AT+CA` for volume, not `AT+VOLUME`, so MUSIC's volume commands likely do nothing on it (guess).
- RX audio to the phone and the phone's mic to TX: the changelog's FT8 use (June 2022) and the Bluetooth mic (Nov 2024) need both. The code read here shows only the switches above. No path from the module's audio output to the modulator was found in PTT-on, which keys without switching audio (guess: the module's output feeds the mic line in hardware). In our firmware, every key from Bluetooth (mic frames, A5 or FT-817 PTT, our protocol's PTT) goes through `firmware/txpolicy` as a front-panel PTT does.

## 4. Menu settings
- No menu row names Bluetooth (`docs/stock-firmware.md`): no on/off, no volume, no mic level. Volume (`CA30` on A, `VOLUME5`/`15` on B) and mic level (`MICVL5`) are fixed in code. The MUSIC app is the only control, plus the main screen's Bluetooth icon. AF › MIC is the radio's own mic gain; whether it scales the Bluetooth mic is not known (guess).

## 5. For our firmware, and the checks that would confirm it
1. Boot: run the same probe (A by `QV`, B by `BAUD`, the `BAUD8` recovery at 9600, 3 tries, a "not detected" state). Keep the family in a byte of our own, readable over our protocol. The names come from the per-model table (high).
2. Family A: the TD/TM query then BD/BM write, `CA30`, `BG0`, FFF0/FFF1/FFF2. Family B: NAMA, NAME/NAMA, `CALEN1`, `VOLUME5`, `SING`, `MICVL5`, `RST`. Add settings for volume and mic level, written with the family's own command.
3. Serial entry (SPP or BLE): our protocol and A5 CAT, split by sync byte, replies on USART1. Web Bluetooth reaches only the BLE side (FFF1/FFF2 on A, FFE1 likely on B), so the web app's Bluetooth link must use GATT, not SPP (medium).
4. Mic frames `04 00 00`/`04 00 01` go to the txpolicy PTT path, with one addition the stock lacks: unkey when the link drops or no release comes within a time limit.
5. Audio route: a "Bluetooth audio" route in the per-model table (expander 0 bits 8/14, expander 2 bits 11-13), off at boot, switched by a setting or our MUSIC screen.
6. A PIN setting only after the family's PIN command is known (a later trace or the module's datasheet).

Device checks (read-only runner reads, no TX, no serial port opened, owner's phone):
1. About 10 s after boot, read `S`+0x45A (`0x2405D7FA`). 1 means set up, and the icon shows.
2. Right after power-up, read the USART1 buffer at `0x30007420` (64 bytes). `QV` means family A; `BAUD`, `NAMA` or `MICVL` means family B.
3. While the owner pairs the headset entry, then the code entry, then connects QRadioBLE or a BLE scanner, read `0x30007420` and `S`+0x45A after each step, along with any status lines the module sends.
4. With MUSIC open and then closed, read `0x24000B20` (word 0, bits 8 and 14), `0x24000B28` (bits 11-13) and `S`+0x64 bit 6.
5. Read `S`+0x5A2 (expect 6 for PMR-171, medium).

## Device checks, 30 Nov 2026 (`watch --set bt`, record `20261130T050458Z-watch-bt`)
1. The set-up byte read 1 for the whole run: the module is set up (high).
2. Not run. Our firmware's own probe names the family and reports it (list item 1), so the stock's boot buffer isn't needed.
3. About 30 s in, as the owner tapped the headset entry, the module sent a `CONNECTED` line. Two `BLE` lines followed during the code entry and scanner steps, and the filter withheld two more words. The code entry refused both 1234 and 0000 (the owner).
4. MUSIC makes the radio an A2DP speaker for the phone (the owner). Opening it set `S`+0x64 bit 6 and changed four expander bits. Word `0x24000B20`: bit 24 set, bit 30 cleared. Word `0x24000B28`: bits 27 and 28 cleared. These are the predicted bits 8, 14, 11 and 12, plus 16, so the prediction named the right bits in the other half of each word (medium). They hadn't changed back 5 minutes later. The owner: closing MUSIC stopped the music and the speaker worked normally again, but the phone still showed the radio connected and playing until they disconnected it on the phone. So the stock leaves the module's audio link up (medium).
5. The model index read as the PMR-171's (high).

## Next
- When MUSIC closes, our firmware sends the family's pause or disconnect command, so the phone stops too (an improvement on the stock).
- For the code entry: the PIN command of this unit's family, or our app on the code-less BLE link.
- Our firmware's set-up per the list above, with MUSIC's switch from check 4.
- Then trace `S`+0x454 and `0x08058DE4`.
