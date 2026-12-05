# serial-update-1: report

Brief `docs/briefs/serial-update-1.md`, branch `serial-update` from master a946cc15 and fork 4e1701e7. Design only: no code, no build, no device. The design: `docs/serial-update.md` (commit 8bb258df, 83 lines).

- Main choices: a separate small writer program, linked for ITCM and DTCM (free in the app's layout, out of DMA's reach) and carried in the image as a blob, so the linker proves nothing calls into flash once it's erased. It polls both links: USB re-enumerates with the app's own descriptors, so the page reopens the same port; the Bluetooth module keeps its SPP link. Sector 1 is erased first; chunks go in order, each with a CRC-32 and read back; the first chunk is held in RAM and word 0 is written last, after a SHA-256 of the whole image; the whole image is hashed again before the reset. On a lost link the writer waits, with no time limit, for a resume on either link.
- Answer read from the bootloader report: a blank or half-written app area doesn't start the stick update by itself. The radio switches off at power-on until a stick is in or BAND (PB2) is held.
- Protocol 1.5: 0xB8-0xBF (UPDATE_BEGIN, UPDATE_STATE, UPDATE_CHUNK, UPDATE_ACK, UPDATE_END, FLASH_READ, FLASH_DATA, UPDATE_GET), capability bit 28. Guessed times for the 973 KiB image: about 4 minutes over Bluetooth for the backup and the write; under 30 s over USB.
- Guesses to check on the device: the page reopens the port with no picker; the Bluetooth link survives the handoff; the rates and erase times; the writer under 32 KB of code.
- Open questions for the owner: the battery floor (the low-battery warning can be off); whether a resume may come from any Bluetooth HELLO; whether WebUSB leaves the app once the device runs pass; where stock versions are fetched from.
- First install from stock still needs the stick or the ST-Link: stock firmware has no open protocol.

Next: the coordinator briefs job 1 (fwwriter core with fake-flash host tests) and job 2 (the protocol) from `docs/serial-update.md` §6. Both can run in parallel; jobs 3 to 6 follow in order.
