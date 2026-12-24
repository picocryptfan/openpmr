# pin-map: report

Job: `docs/briefs/pin-map.md`. Branch `pin-map` (worktree base `d991ee1`, origin/master when the job started; the brief names `231778c`, an older master, with no effect on the job). Static analysis only: no device, no openocd. 27 Nov 2026.

## Result

- `tools/pinmap/pinmap.py` lists every GPIO pin an STM32H7 image sets up (port, pin, mode, pull, speed, alternate function, the peripheral clock beside it, `__FILE__` of the setup function, code address) and the `BSRR`/`WritePin` writes with known port and pin. Pure Python on capstone; finds the GPIO HAL functions by structure, both the struct form and the LTO argument form of `HAL_GPIO_Init`.
- `tools/pinmap/check.py`: on the OVI40 H7 reference ELF, 84 of 85 pins named in `UHSDR_UI_ovi40_config.h` come out with the right kind of setup: **98.8 %**; it exits 0 only at 98 % or more. The one miss: `IQ_CLOCK_DIV4_SIG` (PC9), only written in that build, never set up by a traced call. The RF config for OVI40 names no pins.
- `tools/pinmap/table.py` makes the table in `docs/pin-map.md` from the stock and reference output.
- `docs/pin-map.md`: 97 pins the stock V3.7.2 app sets up (corrected 23 Dec 2026: the backup is V3.7.2). Confidence: **43 two anchors, 22 one, 32 guess**. 33 the same as OVI40, 64 differ (marked per pin). 85 `HAL_GPIO_Init` calls, 82 resolved.

## Commits

- `644be5e` the tool and its OVI40 check. Failures fixed before it: the first runs found 0 init sites (the Init function wasn't recognised), then 22 calls lost their port across LTO calls and the I2C pins got swapped peripherals.
- `191b057` struct-form `HAL_GPIO_Init` found when its argument is copied first (before: the stock image resolved 0 of 85 calls)
- `cd6a6cd` table generator; `2f75774` `docs/pin-map.md`; `751b0f9` count fix and gap 7 in `docs/stock-firmware.md`
- this report, in its own commit

## TX-side list (confirm by SWD before driving)

- PB1 TX/RX switch (OVI40 `TXRX_CNTR`; written by the stock function that also drives the LEDs, as `RadioManagement_SwitchTxRx` does), two anchors.
- PA9 TX-path output, cleared and set by helpers the PB1 function calls and set in the key interrupt, one anchor.
- PA4, PA5 DAC1 (OVI40 PA bias on `DAC_CH2`), two anchors.
- PF0-PF2 outputs, pulled down, never written by a traced call: band or filter select is a guess.
- Key inputs PC2, PB8, PA10, PG10 (interrupt branch tests the demodulator mode, like UHSDR's PTT/paddle handler); PD4, PB5, PI9 other interrupt inputs.
- SPI2/3/4/6 pins (RF control per the hardware reference; chip selects not traced).
- 21 outputs with no traced use (listed in the doc).

## Gap 7 (stock bootloader)

No CRC, length, header or magic check over the app. Before the jump to `0x08020000` the bootloader checks only that the initial stack pointer word lies in `0x24000000`-`0x24100000` (`0x0800268c`, called from `0x08002b3c` and again in the jump routine `0x08002af4`, which then masks and clears the NVIC). The CRC unit (`0x58024C00`) is never referenced. Also seen: `0x080031a4` reads a RAM flag at `0x38000000`; `0x99` sends it to the ROM bootloader at `0x1FF09800`. The USB update path (`0x08002a80`) refuses a file over `0x1E0000` bytes. For our firmware: its first vector word must be in that range; the UHSDR H7 build's `0x2407fff8` is.

## Defaults chosen

- Check threshold 98 % (the rate reached, so a regression fails it).
- A peripheral clock is matched to an init call within the span between the neighbouring init calls; when two fit, the I2C clock enabled after the pins wins (CubeMX order), else the one before.
- A leaf callee's real register writes decide what survives a call (the LTO reference relies on this).
- A (port, pin) table with no traced user is linked to the only init call whose port and pin are both unknown.
- Signal names in the doc (`SPI2_SCK` and so on) are from the H743 AF table as we know it: check them against the datasheet.

## Dependencies, permissions

- `unicorn` 2.1.4 was installed into `~/Work/.venv` (the brief allowed it) and then not used: the pure-Python route worked. It can be uninstalled. No checksum file in this repo changed; no permission changes.

## Tests on the final commit

- `check.py`: pass, 84/85 (98.8 %). `make -C firmware check test`: pass (host-only; two `make` processes of other jobs were running at the time).

## Docs now out of date

- `docs/hardware-reference.md` § Known gaps ("no pin-level board support package") and the SPI row of the peripheral map (the stock also sets up SPI6, and SPI4 looks like the display bus): the coordinator's call.

## Device steps

None run. Proposed SWD check, needing the owner's OK and device hours, read-only, stock firmware running:
1. In RX, read `MODER`, `AFRL`, `AFRH`, `ODR` of GPIOA to GPIOI (`0x58020000 + 0x400 * n`, offsets `0x00`, `0x20`, `0x24`, `0x14`) without halting.
2. Key TX into a dummy load, repeat the read, unkey.
3. Compare with the TX-side list; settle the pins with more than one setup.

## Next

- The SWD check above, then mark the TX-side pins confirmed or corrected.
- Trace writes with ports from variables (band and filter switching) and input reads; emulating the TX/RX and band-change functions is the likely route.
- The display job can start from SPI4 (PE2, PE6) with PD2 backlight, PD3 reset, PG3 RS.
