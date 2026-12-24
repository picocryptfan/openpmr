# dmr-trace: the DMR stack's hardware, the hop sync, the FHSS key fields, RADIO and MESSAGE

> Correction, 9 Dec 2026 (dmr-1, dmr-static-2): "bus and chip: none" below is wrong. The DMR stack drives the module's SCT3258 through its 8-bit host port, bit-banged on GPIOs (PH9-PH12, PC9-PC12, PH15, PI0, PG11, PH14, PI10), which is why no peripheral address turned up. USART1 carries a packet server's and debug replies, not the module link. See `docs/dmr-design.md`. The text below is kept as written.

Static reading of the V3.7.2 app image (SWD backup from 0x20000, linked at 0x08020000) with `tools/stock-ana.sh` and small capstone helpers outside the repository (corrected 23 Dec 2026: the backup is V3.7.2). No device, no build, no code changed. Brief: `docs/briefs/dmr-trace.md`. Call budget 50: spent mostly on DMR (about 30), so RADIO and MESSAGE are shallower than planned.

## Commits
- `67289e4`: this report and the `docs/stock-firmware.md` DMR, HFSS, RADIO and MESSAGE rows (docs only).
- The next commit: the checks line in this report.

## DMR: what the stack talks to
- What the stack is (high): an AT-style command server in the form of a DMR module's host interface. Its table maps reply names (apps-trace counted 31) (+ZONE, +CH, +RXFREQ, +TXFREQ, +SPK, +MIC, +GLED, +RLED, +SDKREAD, +SDKWRITE, +CHIP, +TXPWR, +TDMA, +SLOT, +DMRCALLID, +DMRGID, +DMROWNID and others, table at 0x080EB7E0) to handlers; each handler formats a `+NAME:value` reply. A version block names the vendor and build ("Sicomm", a V1.6 SDK version string, a 2019 build date), so the stack is a third-party DMR module SDK built into the image.
- Replies go out by a polled printf on USART1 (0x0807E994 writes the data register of 0x40011000 a byte at a time; 68 callers). USART1 is the Bluetooth module's port in uart-trace. Confidence high for the code, medium that anything is listening.
- Input (medium-high): the parser (0x0807E680, a byte state machine) reads a 256-byte ring (head 0x2405E808, tail 0x2405E80A, data 0x2405E80C). No code writes the head: no literal of the head, of the data or of a base near them is used by a writer (raw search of every halfword-aligned word, and the users of the nearby block at 0x2405E7FC checked). So the command server is never fed from a port in this image: it runs (started from the PI9 detect, 0x080730B0, via 0x080735C8 and 0x0806ED6A) but has no input.
- Bus and chip (medium): none. The stack loads no SPI, I2C, SAI or UART address of its own besides USART1 for its printf. Its lowest calls go to the radio's own parameter accessor (0x08071AD8 splits by group: two local tables, else 0x08085C54, the same 19-case dispatcher the main UI uses), so "SDK" reads and writes, frequencies and power are the radio's own settings, not a DMR chip's registers. The I2C wrappers it seemed to call (0x0806D9C4 family, hardware I2C3 if the handle is I2C3, else the soft I2C) belong to the serial EEPROM driver at 0x0806E298 onwards (device 0xA8), which sits in the same address range but is not the stack. No HR_C5000/HR_C6000, AT1846S, AMBE chip or other baseband name; the vocoder names (AMBE+2, AMBE3000 and others) are only reply texts.
- GPIO the stack drives (high for the writes, guess for the use): PB9 and PB12 as a complementary pair (set by the SPK/MIC-type handlers and 0x080714E8; likely speaker and microphone routing), PG6, PG7 and PC7 as single outputs (0x0807221C, 0x08072264, 0x08072240; likely the LED or PTT lines the GLED/RLED/PTTCALL commands name), PG10 read (0x08070E20), PI9 read for the detect.
- Audio and RF when DMR is on (unknown): nothing in the stack touches the BK4819, the codec or the expanders directly; anything it changes goes through the radio's parameter accessor. So with this image a DMR module would have to be a complete radio-side board of its own, reached by a path not in this code, or DMR is not functional in V3.7.6. Which of the two: unknown; a board photo settles it.

## FHSS: rate and sync
- Hop timer (high): TIM4. Its update interrupt (callback 0x080307D0, which checks the handle) runs the hop step 0x0803AF54 and keeps a wrapping counter. TIM3 is a separate system tick (the same callback's other branch), not the hop timer.
- Rate (high): the rate setter 0x0803AEF8 clamps Hop Count to 1-1000 and sets TIM4's prescaler and period so the update rate is Hop Count per second. Up to 15 it uses a coarse tick; above 15 it switches to a finer tick so the period still fits the 16-bit register. Both paths give the same hops per second; the timer clock assumed is the 200 MHz APB1 timer clock (medium: from the two paths agreeing, not read from RCC).
- Sync (medium-high): 0x0803AFF8 zeroes the hop index, sets TIM4's counter just past its period (when that makes the next update happen is not settled), and sets the sync flag. Its only caller is the EXTI callback 0x08095174, on its PB5 branch (followed by 0x0803B488). So each PB5 rising edge (the GPS module's one-pulse-per-second line, a guess for the source) restarts the hop pattern at channel 1 on the next timer tick: the radios align once per second.
- Step conditions (medium): the step runs only when the FHSS state block's first flag is set, a settings byte also used by the PB5 branch is set, the sync flag is set, a second state flag equals one, and a settings byte (likely TX or busy) is clear. The first flag is written by 0x0803B160 (called from three places near the GPS code, 0x0803B2E4 onwards): this is the likely GPS-ready flag (medium-low).

## FHSS key fields
- Search: every function that loads the FHSS state block's address (0x2400DD04), with the offsets it reads or writes through that register (register-tracked, one level). The screen (0x08091F2C) itself touches only the on flag and Hop Count there; the other fields live in bytes 9, 0x0C, 0x13 and 0x15, written by the edit code 0x080560F8 and the settings load 0x08059C52.
- Readers (medium-low): none outside the edit code. The hop step, the rate setter, the sync, the DMR stack, CAT and the audio path never read those bytes. So Encryption, Secret Key, OWN ID and Target ID are stored and shown only; they change nothing on air. Which byte is which field is not proven.

## RADIO
- Screen (high): a dialog with a frequency text showing a default of 93.8 MHz, a "MHz" label, a volume progress bar (`RADIO_VOL_PB`) and a header. So it is a broadcast FM receiver with its own volume.
- Tuner (unknown, leaning to the main receive chain): no broadcast FM chip name (RDA58xx, BK1080, KT08xx, Si47xx) is in the image, no station, preset, stereo or RDS text. Range, step and the tuning call were not traced (budget).

## MESSAGE
- The icon list (0x080ED560 onwards) is pairs of bitmap and name: DMR, A-CALL, DIR, NETWORK, FHSS, MESSAGE, MUSIC, VSWR, APRS, RADIO, SET, ABOUT. MESSAGE has an icon and a name only; what a tap opens is decided by the icon index elsewhere and was not traced (budget). Confidence that it has no screen of its own: medium (apps-trace).

## Hardware facts for docs/hardware-reference.md
- PB5: EXTI rising edge; restarts the FHSS hop pattern (GPS one-pulse-per-second, guess).
- TIM4: FHSS hop timer, update rate = Hop Count per second (1-1000). TIM3: system tick.
- PI9: DMR module detect input (apps-trace).
- PB9, PB12: complementary outputs driven by the DMR stack (audio routing, guess). PG6, PG7, PC7: outputs driven by the DMR stack (LEDs or PTT, guess). PG10: input read by the DMR stack.
- USART1: also carries the DMR stack's replies and debug text (polled, besides the Bluetooth module).
- No DMR baseband chip on any bus the image drives.

## What a device run or a board photo would confirm
1. Photo of the DMR module and its connector: what chip it carries and which pins reach PI9, PB9, PB12, PG6, PG7, PC7, PG10, USART1.
2. USART1 traffic at boot with the module fitted: the stack's replies, and whether the module answers.
3. Scope on PB5 with GPS fitted against TIM4's counter: one pulse a second restarting the hops.
4. RADIO on the air: whether it tunes 88-108 MHz through the main receive chain.

## Checks
- `make -C firmware check test` on `67289e4`: exit 0; cat, channel_manager, txpolicy, calib, rfpath, keys, spipll, eepromcal, bk4819 all pass (0 failures); si5351 and flash store skipped (no fork in this worktree). Unchanged: docs only.

## Next
Trace the RADIO dialog's callback (the frame entry before the "93.8" widget, near 0x080ED4A0) for its tuning call, range and step; trace the main menu's icon-index switch for MESSAGE; map the FHSS bytes 9, 0x0C, 0x13, 0x15 to the screen's fields through the widget ids in 0x080560F8.
