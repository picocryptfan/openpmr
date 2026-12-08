# hw-dump-design: report

Design: `docs/hw-dump-design.md`. Design only; no code, device or openocd run.

Choices:
- Reads only, with the core running: no halt, no code on the MCU, no register write of our own. openocd's own DBGMCU writes on connect stay, as in every `tools/swd/` row.
- The serial EEPROM and the I2C and SPI chip probes are left out (they need code on the MCU, or racing the stock on the expander bus). A known build gives the same facts from the stock's RAM; our own image's diag record is phase 2.
- Refused before any area is read: unknown CPUID, DEV_ID, REV_ID, flash size, voltage. RDP level 1: guards only.
- Unique id out of the summary; a tag from HMAC-SHA256 with a key kept on the tester's computer. Sectors 10-15: erased or used, no hash.
- Private folder never inside a git work tree, mode 0700, with a `.gitignore` of `*`.

Not known: whether connecting to a level 1 chip stops the stock's code fetches until a power-on reset; other units' RDP level; the TBR-119 and Q900 headers; which of P6 pins 1 and 2 is 3V3; what clone ST-Links report as target voltage; how long a run takes; the install steps on macOS and Windows; ITCM's end, and AP reads of ITCM and backup SRAM while running (no row has read them yet).

Questions for the owner:
1. Testers can't learn the RDP level before connecting, and on level 1 the first connection may stop the stock until power-off. Ship with the checklist and warning? Recommended: yes; with no answer, the code job writes it that way.
2. On your radio, which P6 pin (1 or 2) holds the probe's sense wire? A look at the wire settles it; until then the guide says the order isn't written down.
3. Where may a tester send a private dump? Recommended: nowhere until we ask for one build; then a private channel you name.
4. The code job adds `CONTRIBUTING-HARDWARE.md` and an issue template, both public. Recommended: yes.
