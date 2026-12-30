# Device runs over SWD

Every SWD session on the radio goes through `tools/swd/run.py`, one test row per call, so nobody types `openocd` commands by hand near the radio. Run it as:

```
python3 -I tools/swd/run.py <row> [elf] [--label NAME] [--write] [--dry-run] [--backup FILE] [--runs-dir DIR] [--probe-type stlink|jlink] [--probe-serial N]
```

It prints a summary of at most 20 lines and writes the full record (every `openocd` command, its output and the decoded values) to `~/Work/pmr171-re/swd/runs/<UTC time>-<row>[-label].txt`, local only. `--dry-run` prints the `openocd` commands a row would send and sends nothing.

Exit codes: 0 the row ran and its checks passed; 1 `openocd` couldn't run or its output made no sense; 2 refused, by a guard or an argument check; 3 the row ran and a check failed.

No run happens without the owner's OK in the thread and agreed device hours (`CLAUDE.md`, Device line).

## Before the first session (by hand)

1. The radio on its own battery, powered on, running the stock firmware.
2. ST-Link V2 (or a J-Link, see J-Link instead of the ST-Link below) on header `P6`: `SWDIO` pin 3, `SWCLK` pin 4, `GND` pin 5, `NRST` and `3V3` on pins 1/2. The probe's `3V3` wire goes to the board's `3V3` pin only as a sense line; the probe's own 3.3 V output stays unconnected, so the probe never powers the radio.
3. Nothing else using the probe.

## J-Link instead of the ST-Link

`--probe-type jlink` drives a SEGGER J-Link through `openocd`'s own J-Link driver: `-f interface/jlink.cfg -c "transport select swd"` in place of `-f interface/stlink.cfg`. The driver offers JTAG first, and `P6` has only the SWD pins, so the transport is always set. The ST-Link stays the default: a call without `--probe-type`, or with `--probe-type stlink`, sends exactly what it sent before. `development/hw-dump/hw_dump.py` takes the same option.

- `--probe-serial N` adds `adapter serial N` (openocd 0.12), for when more than one probe is plugged in. Letters and digits only. It works for either probe.
- `--swd-khz` sets the clock for either probe. Without it the clock is the target file's (`adapter speed 1800` in openocd 0.12's `target/stm32h7x.cfg`).
- Wiring: the probe's SWDIO to `P6` pin 3, SWCLK to pin 4, GND to pin 5, and its VTref to the board's `3V3` pin (pins 1/2, as in step 2). The probe's reset pin stays unconnected. Check the probe's own pinout in SEGGER's manual for the model you have.
- VTref is how the J-Link senses the target's I/O voltage, and the guards read it as the target voltage (openocd prints `VTarget = 3.208 V`). With VTref not wired it reads about 0 V and the guard refuses.
- Linux: openocd 0.12 built with its J-Link driver (libjaylink), and udev rules that give your user the SEGGER USB device (vendor ID `1366`; check that your openocd's `60-openocd.rules` lists it). Windows: through WSL2 (Ubuntu's openocd 0.12.0 package), with usbipd-win passing the J-Link to Linux (15 Dec 2026); the openocd package's rules already list SEGGER's IDs for the `plugdev` group. Native Windows and macOS: not tried.
- The J-Link EDU Mini is sold for non-commercial use under SEGGER's terms. OpenPMR is a non-commercial open-source project, which looks like that use; each owner checks SEGGER's terms for their own case.

The J-Link path first ran on a radio on 15 Dec 2026: aramder's PMR-171 (stock V3.7.2 with a boot-logo patch, board V4.2), a J-Link EDU Mini on `P6`, openocd 0.12.0 with its J-Link driver. The init lines the guards expect, taken from the driver source, matched the real log (`J-Link EDU Mini V1 compiled ...`, `VTarget = 3.160 V`). With a J-Link, a full debug adapter rather than ST's high-level one, `target/stm32h7x.cfg` also creates the APB access port target `stm32h7x.ap2` and sets the core's reset to SYSRESETREQ; the rows still talk to `stm32h7x.cpu0`, which the file selects last. One write row has run through a J-Link: `restore-app --write` with that radio's own backup, exit 0, then `verify-app` passed, and the radio stayed powered through the reset (the `verify-app` 53 s later read 3.18 V). The other reset and write rows haven't. A first J-Link session, before any write row:

1. `run.py probe --probe-type jlink`: the guards pass. The voltage is the radio's 3V3 as the probe reads it: 3.19 to 3.21 V on the project's unit with its ST-Link on battery, 3.16 to 3.18 V on aramder's with a J-Link on a 12 V bench supply; both well inside the guards' 3.0 to 3.4 V.
2. `hw_dump.py --probe-type jlink`, twice, into two folders (`development/hw-dump/README.md`): each `manifest.json` gives the same SHA-256 for `flash.bin`. That file is the full flash backup.
3. `run.py verify-app --probe-type jlink --backup <the first flash.bin>`, then `verify-protected` and `verify-store` the same way: all pass.
4. Only then a write row, with the rules above.

## One radio run at a time

Every program that talks to the radio holds one lock for its whole run: `tools/swd/run.py` (every row, `tx-row` included, and the openocd sessions it starts) and `tools/rx-trial.py`. The lock is an exclusive `flock` on `${XDG_STATE_HOME:-~/.local/state}/openpmr/radio.lock`, outside the repository (`tools/radiolock.py`). The holder writes one line into it, its pid, its start time in UTC and its command. A second run waits up to 60 s (`OPENPMR_RADIO_LOCK_WAIT` sets another cap), then refuses with exit 2 and that line. The kernel drops the lock when the holder ends, `kill -9` included, but not while an openocd it started is still running.

A nested call goes ahead under the lock already held: run.py's own rows inside `tx-row`, the `run.py ft8-mode` that `rx-trial.py --cat` starts, and any command run as `python3 -I tools/radiolock.py run -- CMD`. Use that form for `rigctl`, `rigctld` or a script of several rows, so nothing else gets the radio between them. `python3 -I tools/radiolock.py status` prints `free` or the holder's line. Dry runs and `--help` take no lock.

A check by process name (`pgrep` for openocd, run.py or rigctl) only paces runs now. It can't stop two runs overlapping, and it can match the waiting shell or a stand-in. The lock does that job. The guard below that refuses while another `openocd` runs stays as a second check.

## Guards (every row, before anything else)

The guards run in their own `openocd` session (`init`, then reads of `CPUID`, `DBGMCU_IDC` and `FLASH_OPTSR_CUR`, then `shutdown`; no halt). Any failure ends the call with exit 2 and its reason.

| Guard | Passes when |
|---|---|
| No other `openocd` | no process named `openocd` is running (checked again before the row's own session) |
| Probe answers | `openocd` opened the probe and reported it (ST-Link: its `STLINK` line; J-Link: its firmware line or `VTarget`) |
| Target voltage | 3.0 to 3.4 V |
| Core | `CPUID` (`0xE000ED00`) is an Arm Cortex-M7 (part `0xC27`) |
| Device | `DBGMCU_IDC` (`0x5C001000`) device ID `0x450`: STM32H742/743/753/750 |
| Readout protection | `FLASH_OPTSR_CUR` (`0x5200201C`) bits 15:8 read and printed: `0xAA` level 0, `0xCC` level 2, anything else level 1 |

The voltage bound: the ST-Link reads the board's own 3.3 V rail through the sense pin. This unit read 3.19 to 3.21 V on its battery (27 Nov 2026). Below 3.0 V the radio is off, the battery is flat or the sense wire is not on the board; above 3.4 V it isn't this board's rail (the MCU's limit is 3.6 V). A reading in the window can't prove the probe isn't powering the board: that is step 2 above.

The guard line also prints `FLASH_OPTSR_CUR` bit 4 `IWDG1_SW` and bit 31 `SWAP_BANK`. Write rows and reset rows refuse (exit 2) unless `IWDG1_SW` is 1 (the IWDG starts only when software starts it) and `SWAP_BANK` is 0 (if 1, every erase is refused and saves fail).

Rows that read or write flash (`verify-app`, `verify-store`, `restore-app`, `flash-boot-test`) and the reset rows also need level 0. Nothing in the runner lowers the level: going from level 1 to 0 erases the whole flash, sectors 0, 14 and 15 included.

Every `openocd` session also turns off its GDB, Tcl and telnet ports, and the runner checks each row's commands against the row's allowed list before sending.

TX with the ST-Link connected (9 Dec 2026, the owner: "you can't reliably tx with stlink on"): at the stock's setting 10 (about 1 W) the SWD link failed the instant it keyed, both tries, and the CAT unkey took 2 and 3 tries; at 0.1 to 0.3 W both held through every key-up that day. So SWD is never a safety while keyed, and with the ST-Link on, key-ups stay at 0.3 W or less and rely on the firmware's own protections and the CAT unkey. Anything higher waits for the owner at the radio with the ST-Link unplugged. Later that day (sitting 1) one SWD read failed at 0.085 W on 7.170 MHz, where both firmwares' meters read SWR 2.6-2.9: the link can fail well under 0.3 W, so a row stops at the first read error. A busy-channel limit must sit above the band's floor: on 40 m at 21:30 UTC ours' S-meter floor in NFM read -80 to -81 dBm, so a -85 dBm limit never cleared.

A setting written into RAM by SWD for a test (TX lock, the watt limit, the TX audio source) can be stored by the firmware's own saves: on 9 Dec 2026 a TX lock of 0 and a 5 W limit set that way were still there after a restart. The run puts each one back by SWD before it ends, gives the radio a CAT change so a save follows, restarts it and reads the value back.

Audio muted (the owner, 5 Dec 2026, with the standing flash OK: "Just keep audio muted from the radio"): every run that installs an image or leaves the radio running ends with the speaker volume read at 0, `ts.rx_gain[0].value`, the byte at `ts`+8 (`run.py symbol ELF --sym ts --offset 8 --words 1`, the low byte; check the offset with `gdb -batch -ex "print (char*)&ts.rx_gain[0].value - (char*)&ts"` on the running ELF). If it isn't 0: by the link, AF press and release (the Audio panel opens at Volume), ENCODER turns down (the first turn after the link opens may be lost: send a zero turn first), AF press and release; read it again. The script `$CLAUDE_JOB_DIR/tmp/mute/mute.py` does this (keys AF and ENCODER only). Found 11 Dec 2026 03:47 UTC at 8 of 30 after the night's radio checks; set to 0.

## Before an image is offered

A parity check comes first (3 Dec 2026, after image AA): what changed since the last image is checked against the stock for what the owner would feel (draw times, waits, anything that blocks the main loop, defaults), from the code, panelsim and the parity reports (`docs/reports/parity-ui.md`, `parity-radio.md`); panelsim's end frames are compared with the last image's and each difference is explained.

## Rows

Read rows never halt the core: their sessions use only `init`, `mdw`, `mdb`, `sleep`, `dump_image` and `shutdown`, and each command must match its plain form whole, so no `;`, `[` or line break can carry a second command. The one exception is `save-poll`'s loop: a fixed Tcl text that reads with `read_memory` and `dump_image` only, checked whole against the runner's copy with only its folder, cap and pair count free. Rows that need the radio in a state print `set:` and what to set before anything else.

| Row | Reads or writes | Checks |
|---|---|---|
| `probe` | the guards only | the guards |
| `gpio --label NAME` | `MODER`, `IDR`, `ODR`, `AFRL`, `AFRH` of GPIOA to GPIOK (`0x58020000 + 0x400 * n`, 10 words each), `RCC_AHB4ENR` (port clocks), `EXTI_CPUPR1` (pending lines). The label (rx, tx, a key name) goes in the record's name | the record has a per-pin table (mode, alternate function, ODR, IDR) to compare between labels |
| `stock-ram` | expander output cache `0x24000B20` (8 words), SPI4 table `0x24000CA4` (8 entries of 24 bytes), SPI2 `CR1`, `CR2`, `CFG1`, `CFG2` (`0x40003800`), the bytes `0x2405D3A0 + 0x5CF`, `+0x5A2`, `+0x5BD`, `0x2405E1EC`, `0x24016F8C` | `CFG1` decoded: clock divider and word size |
| `eeprom-cache` | the stock's config store byte `0x2405D3A0 + 0x24E` (before and after) and its RAM copy of the serial EEPROM, `0x49A` bytes at `0x2405D994`, read twice | the store byte must read the same both times, `0x00` (settings go straight to the chip, the steady state after boot) or `0xAA` (a save is working in the copy); `0x05` (error), `0xFF` (flash store), anything else, or a change between the reads, is refused with exit 2. The two cache reads must match, else exit 3. The copy's header must be one the stock's copy writes, byte 0 a usable type from the probe table at `0x080eb2a4` (13, 15-19) and byte 1 `0x00`, else exit 2: the stock fills the copy only at a save, so a refusal here likely means no save since boot (`docs/reports/eeprom-guard-2.md`). Saves the copy as `<UTC time>-eeprom-cache.bin` next to its record (mode 600) and prints only its size, its SHA-256, the store byte and the header's type, never the values |
| `heartbeat` | our boot-test words at `0x20000000` (11 words; the full images write the same words, stages `0x10` to `0x18`, and word 10 the exception number from `IPSR`), read twice a second apart, then `DHCSR` and three `DWT_PCSR` samples (reads, no halt) | magic `0x31373150`, stage (1 to 6, `0x10` to `0x18` by name, or failed at stage n), loop counter moving, fault record (`0xFA17FA17` with stacked PC, LR, `CFSR`, `HFSR`, `BFAR`, the exception named). When the counter has stopped: halted, sleeping or locked up from `DHCSR`, and the PC samples. Exit 0 only for stage 6 or `0x15`, counter moving, no fault |
| `tune --label F` | per receive state: expander output cache `0x24000B20` (8 words), the SPI4 PLL object `0x2405D208` (9 words), SPI4 `CR1`-`CFG2` (`0x40013400`), settings words `0x2405D3A0 + 0x4C` (TX IF), `+0x1F8`, settings bytes `+0x1D` (gain), `+0x1F` (A/B), `+0xB3`, `+0x1E6`, `+0x5CF`, `+0x5A2`, `+0x5BD`, flags `0x2405E1EC`, `0x2405E1ED`, `0x24016F8C`, `0x2400DD04 + 0, 8, 0x14`, the A/B saved copy `0x30000FDD`. The label names the frequency and state (`7-1`, `145-fm`, `1296-b`) | expanders 3 and 4 decoded (relay number and strobe; pins 15, 7, 8 and 9-12), taking the half of each 4-byte object that isn't its address byte (a guess at the layout); SPI4 `CFG1`; no pass or fail |
| `keys --label KEY` | the stock's key map word `0x2405D988`, `EXTI_CPUPR1`, `IDR` of GPIOB, C, D, E, G, H, I, the expander cache; all twice, 0.5 s apart. The label is the key held (`none` for nothing) | the key map's bits, named where known (keys report). Exit 3 if the two reads differ (the key wasn't held through the read) |
| `encoder --label cw\|ccw` | `GPIOD_IDR` 1500 times back to back while the owner turns one detent; the row prints "turn now" just before | A (PD4) and B (PD5) edges, the stock's count by its rule (A equal to B at an A edge counts +1). Exit 3 if two pins changed between samples (turn slower) or no A edge was seen |
| `audio --label rx` | SAI2 `GCR` and blocks A and B `CR1`, `CR2`, `FRCR`, `SLOTR` (never `DR`: a read pops the FIFO), DMAMUX1 channels 10 and 14, DMA2 streams 2 and 6 `CR`, `NDTR`, `PAR`, `M0AR`, the streams twice 0.1 s apart | mode, data size, frame and slots per block; each stream's direction, circular mode, `NDTR` moving, request id |
| `verify-app` | sectors 1-11 (`0x08020000`-`0x0817FFFF`) read back, nothing written | SHA-256 of each sector against the stock backup. The first read of the backup records its hash in `runs/backup.sha256` |
| `save-poll [--cap S] [--power-off]` | the store byte `0x2405D3A0 + 0x24E` and the copy's two header bytes (`0x2405D994`), polled every 20 ms in one session with no halt, each read logged with openocd's clock; once a save is seen (the byte at `0xAA`, then `0x00`), the copy (`0x49A` bytes) read twice and the store byte once more | prints `press now: long-press MENU, then long-press MENU again` (with `--power-off`: `power off now`) once it is polling. Exit 0: the two reads match, the byte stayed `0x00` and the header passes `eeprom-cache`'s check; writes `eeprom-cache.bin` (mode 600) and `eeprom-cache.bin.sha256` to a new `calib-<UTC stamp>/` under `--store-dir`, refusing if the folder exists. Exit 2: a store byte other than `0x00` or `0xAA`, or a header that fails. Exit 3: the reads differ or the byte left `0x00`. Exit 4: no finished save within the cap (default 120 s). With `--power-off` it keeps taking pairs until the target goes away (up to 100) and keeps the last matching one; none, exit 5. The summary carries only the path, 16 hash digits, the store byte and the header's type |
| `watch --set keys\|encoder\|bt [--cap S] [--settle S] [--events N] [--min-ms MS] [--stuck-s S]` | one session, no halt: the `keys` set is the key map, `EXTI_CPUPR1` and the key ports' `IDR`; `encoder` is `GPIOD_IDR`; `bt` is `0x2405D7FA` (module set up), `0x2405D404` bit 6 (Bluetooth audio), `0x2405D942` (model index), the expander words `0x24000B20` and `0x24000B28`, and the USART1 buffer `0x30007420` (64 bytes). Polled as fast as the link allows for `--cap` s (default 120, at most 600); the first `--settle` s (default 5) are a baseline with nothing touched, then the row prints "act now". Each pass that differs is logged with openocd's clock | bits that changed in the baseline (noisy, left out); the events in order, each a set of bits leaving the baseline and coming back, with its start after "act now" and its length; `encoder` adds the stock's count per event. `bt` prints only the module's upper-case words and when they appeared, never raw bytes, names, PINs or addresses; the raw buffer goes to `<record>-bt-raw.bin` beside the record. `--events N` ends it after N events. For `keys` an event is a change in the key map lasting at least `--min-ms` (default 100), the GPIO and EXTI bits only annotating it; `encoder` keeps its count with the same minimum; shorter changes are listed as blips and never count. A bit changed for longer than `--stuck-s` (default 5) moves to the baseline, named with its time, so it holds no event open. The record keeps each pass that differs in bits that aren't noisy, plus one a second, and the summary counts the passes left out. Exit 0 ran to the cap or `--events`, 2 refused, 3 the link dropped (the log so far is kept and summarised), 4 no event |
| `verify-store` | sectors 10-15 (`0x08140000`, `0xC0000` bytes) read back, nothing written | each sector against the same range of the backup: the summary prints match or differs per sector, the record keeps the hashes. Exit 0 only when all six match with no read error (sector 14 may instead equal the newest `save-store` copy, and the line says so); a difference or a read error stops the first flash |
| `verify-protected` | sectors 0 (`0x08000000`), 14 and 15 (`0x081C0000`, `0x081E0000`), 128 KB each, read back in one session, nothing written, no halt | each sector against the same range of the backup: the summary prints match or differs per sector, the record keeps the hashes. Exit 0 only when all three match (sector 14 may instead equal the newest `save-store` copy, and the line says so); 3 a difference, 1 a short or failed read, 2 refused (level 1 or 2, or the backup's hash not the recorded one). For A0 and A8 |
| `settings-read` | sectors 10-11 (`0x08140000`, 256 KB), the settings store and the key slots, read in one session, nothing written, no halt; `--id N` (more than one allowed) and `--dials` choose what prints | judged by the fork's own store code (`uhsdr_flash.c`): each page's state, what the next start would do to them, the live page and its slots used, values and skipped (torn) slots; per `--id` its latest good value; with `--dials` the stored dial value and mode of VFO A and B for bands 0-16, raw, `-` where nothing is stored. Key slots print only their number, empty or in use, and the integrity verdict, never a key's bytes, net name, length or id; the dump is deleted once read and no hash of these sectors is kept. Exit 0 with a valid page, 3 none, 1 a short or failed read, 2 refused (level 1 or 2) |
| `save-store` | sector 14 (`0x081C0000`, `0x20000` bytes) read twice in one session, no halt, nothing written to the radio | exit 3 and nothing saved if the two reads differ; otherwise writes `sector14.bin` and `sector14.bin.sha256` to a new `store-<UTC stamp>/` under `--store-dir` (default `~/Work/pmr171-re/swd`), refusing if the folder exists. The summary and record carry the hash's first 16 hex digits and the path, never bytes. Run it before the first flash, since the stock has saved to sector 14 since the backup |
| `save-store --span 10-13` | sectors 10-13 (`0x08140000`, `0x80000` bytes) read twice, as above | writes `sectors10-13.bin` and its `.sha256`; for `store-run.sh` |
| `restore-app --write` | writes sectors 1-11 from the backup, one write per flash bank. It reads sectors 10-13 first | refused while an older build's settings in 10-11 never moved to a new store that checks, or while that can't be read, unless `--store-dir` has a `save-store --span 10-13` copy of the same 10-11: run that first, then this again. When the settings did move and an older build's page is still in 10-11, it leaves 10-11 as they are and says so; a backup that goes on into sector 10 needs the copy first |
| `restore-app --keep-10-11 --write` | writes sectors 1-9 only | refused when the backup goes on into sector 10. A failed flash of an image that ends in sector 9 names this one when the backup does too |
| `restore-store --write` | writes sectors 10-13 (`0x08140000`, `0x80000` bytes: the config store in 10-11, the channel store in 12-13) from the backup, then reads them back; never 14 or 15 | see write rows |
| `restore-store --from FILE --write` | as above, from a `save-store --span 10-13` file instead of the backup | refused before any session unless the file is `0x80000` bytes and matches its `.sha256`; a failure names this same command |
| `restore-all --write` | one halted session: `reset halt`, sectors 10-13 from the backup, then sectors 1-9, the readback of each, then `reset run`; never 14 or 15. For when our image can't hold the power: the owner holds Power and the stock never runs on our stores | see write rows; after a failure it names itself again |
| `diag ELF` | our image's `pmr171_diag` block (8 words; address from `arm-none-eabi-nm` on the running image's ELF, which must hold the symbol), read twice 1 s apart, then the heartbeat (`0x20000000`, 11 words) and the boot-fault count (`0x2001FF00`, 3 words) once, no halt | magic `0x44494147` in both reads (else exit 3, with the heartbeat's line); one line each: `RCC_RSR` at main with its bits named (`CPURSTF`, `D1RSTF`, `D2RSTF`, `BORRSTF`, `PINRSTF`, `PORRSTF`, `SFTRSTF`, `IWDG1RSTF`, `WWDG1RSTF`, `LPWRRSTF`: the bit positions from the fork's CMSIS header `stm32h743xx.h`, none guessed), and on the same line (issue #153) the heartbeat's stage, loop count and uptime (its tick at the last main loop pass), the last fault since power-on (stacked PC and LR, CFSR, HFSR, BFAR and the exception by name, or none; the record lasts until power-off) and the boot-fault count (faults in a row before a boot got through, valid only when its magic matches and the third word is the second's complement; a fault or a non-zero count is also in the problems line), `dim_ticks` moving (about 1500 a second) or not, the backlight word (level, blanked, PD2 level and mode), the display type and device code (`0x7789` is the ST7789V), the power key (pressed, seen released, held ms) and its polls, the LEDs |
| `rom-check` | the ROM's first 2 words at `0x1FF09800` (stack pointer, reset vector), the mark word at `0x38000000`, GPIOA (`0x58020000`) `MODER`, `IDR`, `ODR`, `AFRH`, no halt | the stack pointer in `0x24000000`-`0x24100000`: the stock bootloader jumps to the ROM on the mark, so `rom-dfu` can be tried (else exit 3: it skips the jump, and the route is the fallback, our app jumping to the ROM itself). PA9's mode, AF, `ODR` and `IDR` bits decoded: "driven high" (an output with `ODR` 1, or an AF with the pin high) may key VHF/UHF TX. A mark of `0x99` means the next reset goes to the ROM |
| `key-code ELF` | our image's `pmr171_keylog` (4 words: magic, last key event, event count, a bit per code seen; address from `arm-none-eabi-nm`, fork `key-codes` `6e570c82` or later), read once, no halt | magic `0x4B455953` (else exit 3); the last event's code, short or long, panel (or mic) or link, and its name from `firmware/keys/keys_map.c` or "unnamed"; the event count; every code seen with its name |
| `relay-start ELF` | the normal image's `pmr171_expanders` (8 words) and the tuner glue's `rly` (10 words, or `rly.lto_priv.N`), addresses from `arm-none-eabi-nm`, read twice 1 s apart, no halt, no write (fix-26-7 or later) | exit 0 when both reads show `relays_set` 1 with expanders 5 and 6 started (the relay start-up ran to its end) and `rly.failed` 0; else exit 3 with which failed; refused without either symbol or with a 28-byte `pmr171_expanders` |
| `symbol ELF [--sym NAME]` | one named variable of the running image, `pmr171_wspr_time` by default (fork `wspr-glue-2` or later): address and size from `arm-none-eabi-nm`, RAM, at most 64 words, read twice 1 s apart, no halt, no write, no reset | `pmr171_wspr_time`: magic `0x52505357` (else exit 3), then slots, last_ms, worst_ms, wall_ms, wall_worst_ms (a line when over 6000: the next slot was late), slice_us, slice_worst_us, hits, cand, bytes; another word-aligned symbol: its words in hex; a byte or unaligned symbol: the aligned words holding it are read, and it shows its address, size and bytes, with its value when it is 4 bytes or fewer. Both reads go in the record |
| `flash-boot-test ELF --write` | writes the ELF's loadable bytes (as one span, gaps filled with `0xFF`), only the sectors that span covers; the image must start at `0x08020000`, where the stock bootloader jumps. An image from before the settings moved to sectors 12-13 (its layout table says so) is refused over a radio with the new store: give it its own stores with `--from`, or name `--allow-older-image` | see write rows |
| `flash-boot-test ELF --from FILE --write` | one halted session: sectors 10-13 from FILE (checked as `restore-store --from`), then the ELF, then one `reset run`, so the image never starts on the stores it replaces | see write rows |
| `store-fault ELF --reset` | from a reset, a breakpoint at `Pmr171Chan_Init`, the store mark at `0x2001FF10`, pc `0x00200000`; a breakpoint at `Reset_Handler`; resume, 3 s, halt | `0x2001FF00`-`1F` at each stop and `RCC_RSR`; "kept over the restart and the bootloader" or "not as the fault path left them" (both exit 0), exit 3 if a stop missed. No flash written |

`diag`'s stack figure (issue #153, `docs/reports/stack-hwm.md`), at the end of its first line. In an image with the stack fill (the ELF has `pmr171_stackfill`, an absolute symbol holding the pattern `0xA5A5A5A5`), the row also reads `_sbrk`'s break (newlib's `heap_end`, one word) and dumps the gap from `_end` to `_estack` once (`dump_image`; 153,608 B in the full image and 168,352 B in the receive-only one, Arm GNU Toolchain 15.2.Rel1 builds; the read time over SWD is not measured). The first word above the heap's top that is not the pattern is the stack's deepest point since the reset. The line gives the bytes used down to it, the bytes left between it and the heap's top, the heap's size and the gap. Unwritten slots in a frame don't move the figure; a word at the deepest point that happens to hold the pattern makes it read 4 B low. Heap blocks never count as stack, as the scan starts at the break; if the heap later grows past the stack's old deepest point, that point is lost and the line shows what is left above the new top. Without `heap_end` in the ELF, or with the break not read, the scan starts at `_end` and the line says so: heap use then reads as stack. Not known: whether SWD reads see dirty D-cache lines (the gap is AXI SRAM, write-back cacheable under the default memory map, no MPU region over it). If they don't, the deepest stack lines and the break word can lag in RAM, so the figure can read low until those lines are written back, and a stale break reads as "no margin left". `problems:` names "stack no margin", "stack fill not found" (no pattern above the heap's top: the image running is not this ELF, or the gap is used up) and "stack read missing". An image without the fill reads "no stack fill in this image", which is not a problem.

Write rows, before any `openocd` call:

- refuse without `--write`;
- refuse any write outside sectors 1-13 (`0x08020000`-`0x081BFFFF`), so sectors 0, 14 and 15 are never erased or written;
- refuse unless the backup is 2 MiB and its hash matches the one recorded at its first read (so `verify-app` has to have run once).

Three starts in a row that end in a fault or a watchdog reset open the update writer on the next one, whoever caused them (`docs/serial-update.md`, boot-rescue). A `reset run` never counts. Between watchdog resets, write 0 to `0x2001FF40` first; a power-off and on also gives a normal start.

Then two sessions. The first only reads: the heartbeat and fault record (`0x20000000`, 11 words) and the DTCM words `0x2001FF00`-`0C`, saved in the run's record (openocd's flash loader uses `0x20000000` as its work area and overwrites them), and `RCC_RSR` (`0x580244D0`). If that session fails, a restore says so in one line and goes on to the write, and a missing `RCC_RSR` counts as unknown, with a line saying so; `flash-boot-test` instead writes nothing and exits 3, its last line saying why (no image over a link that just failed, with `IWDG1RSTF` unknown). If `IWDG1RSTF` (bit 26) is set, a watchdog reset since power-on (`iwdg-reset` pass 2, or a fault), the row writes nothing and exits 3: power the radio off and on (that clears the flag), then run the row again. The second session: `reset halt`; for each bank's part the IWDG refresh key (`mww 0x58004800 0xAAAA`, a register write: a fault may have left the IWDG running, and it counts while the loader runs), `flash write_image erase` and `verify_image`, a read-back of each part compared with what was written, `reset run`. If `openocd` stops partway the core may be left halted, and the last line names the restore to run next. In the recorded runs openocd prints "auto erase enabled" just before each "wrote N bytes" line, once the part is written, with only bank and padding notes before them: nothing in its output marks when the erase begins, so with no write confirmed any of the row's sectors may be half-erased; otherwise the parts up to the next one. `restore-app --write` for sectors 1-9, `restore-store --write` for 10-13, the stores first when both; a read-back that differs names them the same way, by the sectors the row wrote. A write row never refuses because of a fault: when `0x2001FF0C` reads "WDG1" the row says so, and its last line tells the operator to power the radio off and on, since the image now in flash (the restored stock app, or the boot test image) may not refresh the IWDG the fault started.

Every write must prove it landed: each `flash write_image erase` has to be followed by openocd's `wrote N bytes from file F` with N the part's size. A missing line, 0 or a short count fails the row with "write did not land", the sectors, and the restore to run, even when the verify and readback pass (until `bcc2440` every write past `0x08100000` did nothing and passed, the data already matching).

## Reset rows (chanstore-reread's device checks 3-5)

Each needs `--reset`, halts and restarts the core, and ends with the stock running. They write only the RAM and the core and peripheral registers below: never flash, option bytes or the serial EEPROM. Each session's commands must be exactly the row's own list (the breakpoint only inside sectors 1-9). If `openocd` stops partway the row exits 1: the core may be left halted (with `dtcm-reset`'s breakpoint, or `fault-ignore`'s FAULTMASK), so run `probe` and power-cycle the radio if the stock isn't running.

| Row | Sends | Passes when |
|---|---|---|
| `dtcm-reset --reset` | pass 1: read the app's reset vector `0x08020004`; halt; `mdw 0x2001FF0C` (the fault path's mark word); `mww 0x2001FF00 0x464C5431`, `0x2001FF04 1`, `0x2001FF08 0xFFFFFFFE`, `0x2001FF0C 0x5AA5C33C` (a test word, never "WDG1"); `reset run`; 3 s; halt; `mdw 0x2001FF00 4`; resume. Only if that differs, pass 2: the same with a hardware breakpoint at the vector (less the Thumb bit), then `reg pc`, the read, `rbp`, resume | pass 1 reads the four words back (DTCM kept over a reset), or pass 2 stops at the vector with them intact (the stock app changes them, not the reset or the bootloader). Exit 3 otherwise, or if the vector isn't in sectors 1-9. Each pass also prints what `0x2001FF0C` held before the test (the fault path's "WDG1" mark or not); the test word then overwrites it, so run the row before any normal-image fault whose mark matters |
| `iwdg-reset --reset` | per pass: halt; `RCC_RSR` (`0x580244D0`) `RMVF` (bit 16) set then clear; pass 2 only: `mww 0x58004800 0xCCCC` and `mdw 0x58024474` (`RCC_CSR`); `mww 0xE000ED0C 0x05FA0004`; 3 s; `mdw 0x580244D0`; pass 2 only: `mdw 0x58024474` again; halt and resume | each pass `SFTRSTF` (24) set and `IWDG1RSTF` (26) clear. Pass 1 has no `0xCCCC`; if it shows bit 26 set, or no `SFTRSTF`, the row stops before pass 2. Pass 2 prints `LSIRDY` (bit 1) after the start and after the reset: not part of the verdict |
| `fault-ignore --reset` | halt; read `CFSR` (`0xE000ED28`); `mwh 0x24070000 0x6808` (`ldr r0,[r1]`), `mwh 0x24070002 0xE7FE`; `reg r1 0x00200000`; `reg faultmask 1`; `CCR` (`0xE000ED14`) bit 8 set; `reg pc 0x24070000`; `step`; `reg pc`; read `CFSR` and `BFAR`; `reset run` | pc `0x24070002` after the step (BFHFNMIGN ignores the fault). The summary says whether `CFSR` recorded it; if not, SR2's flag decides alone. Exit 3 on any other pc (`0xEFFFFFFE` is a lockup) |

All three need the owner at the radio. `iwdg-reset` can leave it restarting every 0.5 s until a power cycle (only if a system reset didn't stop the IWDG; a system reset stops a software-started IWDG1 (device check 5 Dec 2026 06:00 UTC, `tools/swd/iwdg-survive.tcl`: IWDG1 started at about 32 s, not frozen, then a system reset with the core held at the reset vector: no watchdog reset in 45 s; the control, the same with no reset: a watchdog reset), so it can't); `dtcm-reset` and `fault-ignore` can leave it halted if `openocd` stops partway. Run them just before the first flash, after `verify-app` and `verify-store`. After `iwdg-reset`, power the radio off and on before any write row: its pass 2 can leave the IWDG running at about 0.5 s with no mark, and a write then gets cut off mid-sector with no warning (boot-review-2 § 4).

## Key row (scripted key presses)

`key --write --key CODE [--long]` writes one RAM word, never flash, option bytes or the serial EEPROM: `0x4B59` in the top half, the kind (1 a press, 2 a long press) in bits 8-15 and the code (as `key-code` names them) in bits 0-7, at `0x38000020` (SRAM4, a cache line nothing else uses). Our firmware reads it once a key scan, clears it and presses the key as the panel's own, so it answers the update question as a hand on the radio would; SWD access already means the case is open. The row reads the word back after 500 ms (0: taken, exit 0; else exit 3) and always writes 0 last. Its only writes are a key word or 0 at that address (`test_key_writes_only_its_word`), with `rom-dfu`'s guards.

## TX rows (tx-rows: one call per row of the tx-plan's testing list)

`run.py tx-row N ELF` runs row N of `docs/reports/tx-plan.md` § 2 in one call (`tools/swd/txrows.py`). It never keys and never writes: every session is a read (`init`, `mdw`, `mdb`, `shutdown`). Everything goes to one file per row, `build/tx-rows/row-NN-<UTC stamp>.txt`: `diag` before, keyed and after (each with its record, the expander lines in it), the state read, the guards, the key-up and unkey, the checks. Lines print as they happen, so a warning such as `unkey now` reaches the person while keyed; the call ends with the row file's path.

Order inside the call: the phone guard (with `--phone SERIAL --app PACKAGE` only: the app has the window focus and no call is active, read by `adb`); the ELF's fields; `diag` before; the probe guards; one state read (the power step, the dial, the mode, receive or TX, the CW pitch, split, TUNE's power level for row 16, `pmr171_txlast`); the guards below; the phone guard again; then the key-up. Any guard that fails refuses (exit 2) before any key-up is asked for.

- Power step: read back from `ts.power_level` (step = 25 - level) and must be the row's step. Row 16 (TUNE) reads `ts.tune_power_level` instead, unless it is 25 (TUNE keeps the current level).
- Receive: `ts.txrx_mode` must be 0 and `pmr171_txlast` not keyed.
- Dial: `df.tune_new` must be the row's frequency, inside the bands the rows use (40 m, 20 m, 2 m, as allocated in all three IARU regions). Split (`ts.vfo_mem_mode` bit 0x80) must be off.
- Mode: `ts.dmod_mode` must be the row's (FM, USB or CW; row 16 takes any). Rows 14 and 15: `ts.cw_sidetone_freq` must be the row's pitch.
- Who keys: by default the owner (`the owner keys now: ...`). `--key-by coordinator --owner-ok` prints the exact key-up step for the coordinator instead, and only at step 1; at any other step only the owner keys. The key-up line names the frequency, mode, step, longest key time, the antenna (`--antenna TEXT`, needed by every key-up row) and the row's own setting, such as row 10's watt limit.
- The call then waits `--wait` s (default 120, at most 600) for the key-up, reads `diag` keyed, waits for the unkey (the row's hold plus 60 s), and reads `diag` after. No key-up: exit 4, nothing keyed. Keyed, the TX frequency in `pmr171_txlast` and the step must be the row's, or the call prints `unkey now` at once; an SWD read that fails while keyed prints `unkey now` too. A failed check (these, the keyed `diag`, the step at the peak, the row's own checks) exits 3.

The fields come from the ELF's debug info by `gdb` (about 100 s on the full image on this PC, 16 Dec 2026), cached by the ELF's hash in `build/tx-rows/fields-*.json`: run `run.py tx-row N ELF --dry-run` once per image before the owner is there. The owner's meter goes in afterwards, with no radio: `run.py tx-row N --owner-watts W --row-file FILE` (and `--note TEXT`, for row 12's second receiver or row 5's waterfall).

| Row | Set first | Reads and checks | What it settles |
|---|---|---|---|
| 1 | nothing, no key-up | `pmr171_eepromcal_result`, `settings-read` ids 440-455 | whether the trims were imported or left at x1 |
| 2 | step 1, FM, 7.165 MHz; `--swd-khz 1000` | `diag` keyed; the link's reads by `--extra SYM` once job E names them | whether a keyed read at 1000 kHz holds |
| 3 | step 1, USB; PTT by CAT | `diag` keyed | the tuner latch timing and PTT source bits under CAT |
| 4 | step 1, CW; PTT on the mic | `diag` keyed | the PTT source bits for the mic in CW |
| 5 | step 5, FM | exp 2 after the unkey is `0x1848`; the owner's watts | exp 2 back after the unkey; the step 5 ratio |
| 6, 7 | step 10, step 15, FM | peak forward; the owner's watts | the ratio at each step |
| 8 | step 25, FM | as 6; with the owner's watts, the four ratios of rows 5-8 and the scale by the plan's formula, saved only after job A | whether the ratios agree within 10 % |
| 9 | step 25, FM | ours within 10 % of the owner's watts | whether the meter shows the owner's watts |
| 10 | step 25, FM; watt limit on, HF 10 W | `pmr171_txlast` shows the watt limit acted | that the watt limit acts |
| 11 | step 5, CW, 7.030 MHz | exp 0 bit 3 keyed, as the stock leaves it | exp 0 bit 3 in CW |
| 12 | step 25, CW, 7.030 MHz | watts; `--note` where a second receiver hears the carrier | the CW watts and the carrier's place |
| 13 | as 12, exp 0 bit 3 cleared (job C) | exp 0 bit 3 keyed is 0 | the CW watts with bit 3 cleared |
| 14, 15 | as 12, pitch 400 Hz, 1500 Hz | the pitch read back; watts | the CW watts at each pitch |
| 16 | step 25, TUNE | watts against row 12's | TUNE's watts against CW's |
| 17 | step 25, USB, the mic | watts | USB's watts from the mic |
| 18 | step 1, FM; TX timer 40 s; PTT held | the TX timer trip at 38-42 s, then no key-up for 10 s | that the TX timer unkeys and holds off |
| 19 | step 1, FM; the mismatch the owner chose | the SWR trip | that the SWR trip acts |
| 20, 21 | the stock firmware | refused: our ELF's symbols don't apply, and the stock's power setting address is not known (job G) | nothing over SWD yet |

## ROM updater row (usb-cable's device test 1)

`rom-dfu --write` writes one RAM word and resets; never flash, option bytes or the serial EEPROM. Every command must be one of its own: the only writes allowed are `0x99` or `0` at `0x38000000` (SRAM4), and any other address, value or write form is refused before `openocd` runs (`test_rom_dfu_writes_only_the_ram_mark`). Run `rom-check` first.

Before: the owner's antenna on the socket (there is no dummy load), the radio's USB-C cabled to this PC, no other `0483:df11` device plugged in (the row refuses then), and the owner watching the TX light, ready to switch the radio off. The owner OKs it knowing its PA9 reads come at once after the reset, inside the ROM, not our app: there is no 30 s wait.

| Step | Sends or does |
|---|---|
| enter | the guards; read `0x1FF09800` (2 words); halt; read the mark; `mww 0x38000000 0x99`; read it back; `reset run`; 300 ms; PA9's 4 registers; 3 PC samples (`DWT_PCSR`, no halt); the mark again (0: the bootloader took it) |
| watch | on this PC, `/sys/bus/usb/devices/*/idVendor` and `idProduct` for `0483:df11`, every 0.1 s up to 10 s; when seen, its manufacturer, product and each interface's string (alt 0's is the flash layout); no root, no `dfu-util`. Skipped if enter failed |
| leave | always, whatever happened: halt, `mww 0x38000000 0`, read it back, `reset run`. Our app is starting: the last line says to wait 30 s and run `diag` |

The record gives the time from enter's start to leave's end (the ROM runs inside it, at most about 12 s). What the answers mean: `0483:df11` seen, with a layout of 16 x 128 KB: the ROM route works (exit 0). Not seen (exit 3): with the stack pointer check passed and PC samples in `0x1FF0xxxx`, the ROM ran but its USB didn't come up (the clock, G); with no samples there, the bootloader didn't jump. PA9 "driven high in the ROM": the ROM may key VHF/UHF TX, so the ROM route needs PA9 handled first (a summary line says so). If leave can't attach over SWD while the ROM runs, or fails partway, the row exits 1 and its last line says: the owner turns the radio off and on (the RAM mark does not survive it), then waits 30 s and runs `diag`.

## Order for the first session

One checklist, ordered so the radio's state changes as few times as possible. Each step is one call; times are rough and include setting the radio. Write rows stay as below, each with the owner's OK. Keep a record of what each label meant.

| # | Radio's state (set by hand) | Row | Settles | Time |
|---|---|---|---|---|
| 1 | On its battery, stock firmware, receive, as found | `probe` | the guards, the MCU revision | 1 min |
| 2 | same | `stock-ram` | expander outputs, SPI4 table, SPI2 clock, variant bytes at start-up | 1 min |
| 3 | same; the owner at the radio | `save-poll` (then `eeprom-cache` if it fails) | the only copy of the calibration we can take without code on the target: at `press now`, long-press MENU to open the menu, touch nothing, long-press MENU to leave it. If the menu doesn't open, the encoder's long press does the same. Fallback: `save-poll --power-off`, then a normal power-off at `power off now` | 3 min |
| 4 | same | `verify-app` | the backup's hash, the app unchanged | 3 min |
| 5 | same | `gpio --label rx` | the TX-side pins' setup in receive (pin-map) | 1 min |
| 6 | Receive with audio playing | `audio --label rx` | SAI2 and DMA set-up against the audio-sai table | 1 min |
| 7 | Tune 7.1 MHz, LSB or USB | `tune --label 7-1` | exp 3 relays, exp 4 pins, PLL words, gain, TX IF, flags (HF) | 2 min |
| 8 | Tune 70 MHz | `tune --label 70` | exp 4 at the 70 MHz edge (exp4-range) | 1 min |
| 9 | Tune 145 MHz, SSB | `tune --label 145` | VHF state, PLL words | 1 min |
| 10 | 145 MHz, FM | `tune --label 145-fm` | mode bytes `+0xB3`, `+0x1E6` for the wide overrides (rx-switch) | 1 min |
| 11 | Tune 435 MHz | `tune --label 435` | UHF state, PLL words | 1 min |
| 12 | Tune 1296 MHz, if the radio tunes it | `tune --label 1296` | exp 4 at 1296 MHz | 1 min |
| 13 | Same frequency, setting A/B to B | `tune --label 1296-b` (or the step's frequency) | the A/B byte and its saved copy, exp 4 pins 15, 7, 8 under B; then set A back | 2 min |
| 14-36 | From the main screen, nothing touched for the 5 s baseline, then at "act now" each key tapped once (a short press, about half a second, never a hold: a hold is the stock's long press, about 2 s, and MENU's opens the app list, where a digit can start an app that transmits, such as the VSWR scan) with about 2 s between, in the order the coordinator sends: BAND, MENU, MODE, BW, AF, RF, PA, the four D-pad keys, digits 0-9, the encoder push; never PTT | `watch --set keys --cap 150` | each key's code (event k is the k-th key sent), the unnamed bits, which of PG9 or PE4-PB4 the push is, and the bits that change with nothing held (`keys --label none` failed on one, 30 Nov 2026) | 3 min |
| 37-38 | Nothing touched for the baseline, then each knob a few steps one way, a 2 s pause, the same steps back; 2 s between knobs | `watch --set encoder` | edges per step, the stock's sign for clockwise, which pins each knob moves | 2 min |
| 39 | Hold the power key about 3 s, last: it may turn the radio off | `keys --label power` | whether PC8 goes low | 1 min |
| 40 | With the owner's phone (bt-modes checks 1-5): nothing touched for the baseline, then pair the headset entry, then the code entry, then connect QRadioBLE or a BLE scanner, then open MUSIC and close it, with about 10 s between steps | `watch --set bt --cap 300` | the module's family from its words (`QV`: A; `BAUD`, `NAMA`, `MICVL`: B), the set-up byte, the audio bit and expander bits per step, the model index | 6 min Run 30 Nov 2026 05:05 UTC: `docs/reports/bt-modes.md` § Device checks. |

About 40 calls and 50 to 60 minutes. Then, only with the owner's OK for each write: `restore-app --write` (the restore drill, roadmap 5), then `flash-boot-test build/uhsdr/fw-i40h7-pmr171-boot.elf --write`, `heartbeat`, `restore-app --write`.

At the start of the owner-present part (step 6 on), the 0x0B status reply's length over USB CAT (hamlib-check): opening the radio's serial port raises RTS for a moment, and the stock keeps RTS for PTT as UHSDR does (usb-trace), so it runs only with the owner watching the TX indicator, the port opened with RTS and DTR set low.

Later, with the owner present and the radio on an antenna matched for the band (the HF one through the owner's ATU; no dummy load, 29 Nov 2026, Waiting on me item 5), each with its own OK: the owner keys PTT by hand at the lowest power on one HF, one VHF and one UHF frequency they pick, and the runner runs `gpio --label tx-<f>`, `tune --label <f>-tx` and `audio --label tx` while keyed, then unkey (pin-map, rf-switch, board-chips, synth, full-pins).

## The calibration is not in the flash backup

The unit's factory calibration (frequency, S-meter, voltmeter, PA bias, IQ, power per band, SWR coupling) is in the stock's config store on an I2C serial EEPROM, not in flash (`docs/reports/calib-format.md`, `docs/reports/eeprom-guard.md`), so `flash_2M.bin` doesn't hold it. `eeprom-cache` saves the stock's RAM copy of the chip's first `0x49A` bytes. The stock fills that copy only during a settings save, not at boot (`docs/reports/eeprom-guard-2.md`), so after a power-up with no save it holds nothing and the row refuses; the chip may hold more than that. A read of the whole chip needs code running on the target, which is a later job, with the owner's OK. Our firmware never writes the chip (`tools/check-pmr171-eeprom.sh`).

## Known limits

- Keys are tapped, never held: a hold of about 2 s is the stock's long press, MENU's opens the app list, and a digit there starts an app (30 Nov 2026: the holds asked for started apps and changed a stored setting).
- A debug read of RAM goes around the core's data cache: with the D-cache on, a value the core has just written to AXI SRAM (`0x24000000` on) can lag in the read. DTCM (`0x20000000`, the heartbeat) is not cached.
- The same goes for `eeprom-cache`: the copy is written during a save, so a line still dirty in the D-cache would read stale in both reads alike. Check the saved copy against what the stock shows before relying on it.
- The register reads are a snapshot: two reads in one row are a few milliseconds apart, and `IDR` changes with the inputs.
- The expanders' own input registers are inside the chips, not in memory; SWD sees only the stock firmware's RAM copies.
- `openocd`'s `stm32h7x.cfg` writes `DBGMCU_CR` when it attaches (debug in low-power modes, watchdogs frozen while halted). That is a debug-unit write, not a halt, and it stays until the next power cycle.
- After a fault, the stock bootloader's update mode and the boot test image run without the IWDG: a system reset stops a software-started IWDG1 (device check 5 Dec 2026 06:00 UTC, `tools/swd/iwdg-survive.tcl`: IWDG1 started at about 32 s, not frozen, then a system reset with the core held at the reset vector: no watchdog reset in 45 s; the control, the same with no reset: a watchdog reset). Since watchdog-1 our image starts the IWDG (about 32 s) on every boot; openocd freezes it while the core is halted.
- The voltage window can't tell a probe-powered board from a battery-powered one; the wiring check does.
- A read can fail part-way: on 30 Nov 2026 at 02:26-02:27 UTC `verify-store` twice ended with openocd exit 1 and no error line, then the probe couldn't reach the core for about 4 minutes with the radio on, then four read rows in a row passed at 02:40. Cause not known (a guess: the ST-Link or a wire). A failed read row is re-run. Before any write row, `verify-store` three times and `verify-app` once, all passing.
- A session's resets can leave the receiver wrong until a power-off. After the first flash and restore (02:52-02:54 UTC 30 Nov 2026) the stock, on 3.725 MHz LSB, showed only a comb of evenly spaced spikes and no band (the owner, about 03:00). Unplugging the ST-Link changed nothing; turning the radio off for 10 s and on cleared it. A `probe` row at 03:03 didn't bring it back, as far as the owner saw, and neither did a plain reset (`dtcm-reset`, 03:09; the waterfall stayed fine). Cause not known; left (guesses): our boot image's 45 s leaving a chip outside the MCU in a state the stock doesn't set again, or the stock halted about 30 s by `restore-app` mid-transfer to such a chip. One reset is one sample. So: a session with a reset or a write ends with the owner turning the radio off for 10 s and on, and any receive check starts after a power-off. The second flash and restore (03:32-03:34 UTC) left the receiver fine (the owner, 03:36), so far only the first image, which hung about 2 min at SPI2 with PLL3 started, was followed by the spikes.
- Tested against the stand-in `openocd` in `tools/swd/test_run.py` (`python3 -I -m pytest -q tools/swd`); the output formats come from the 27 Nov 2026 probe log of `openocd` 0.12 with this ST-Link. The J-Link's come from openocd 0.12's driver source and matched a real log on 15 Dec 2026 (J-Link instead of the ST-Link, above).

## Plan: the receive-only image's first run (rx-boot)

For the coordinator with the owner at the radio, after the owner's OK in the thread. The image is `build/flash/rx-eab2844b.elf`, built from fork `eab2844b`, the build `rx-review` read; a newer receive-only build needs its own review first (it holds code no review has read for TX-side pins). That image has the old stages: `0x10` clocks, and no `0x16`-`0x18`. The runner is `tools/swd` as `runner-review` read it (`260d080`, unchanged at `5480c97`), passed for this flash and its restore (30 Nov 2026); `runner-fixes-2` (merged 30 Nov 2026) changed only that review's three items, all toward stopping sooner, and the coordinator read its diff, so master's runner from `1d9612f` is the one to use; a later change is checked the same way before use; a failed read session no longer stops a restore, so the old fallback runner is dropped. It refuses every TX request; never press PTT all the same. Each step is one runner call; stop at the first one that fails, except that from step 3 on any failure goes straight to steps 6 and 7, the restore and its check (from the rx-review, 30 Nov 2026).

1. `verify-app` and `verify-store`: sectors 1-9 and 10-15 match the backup.
2. `restore-store --write`, then `verify-store`: the store restore's first run on the radio, before anything of ours is written. It writes back the backup's own sectors 10-13, blank on this unit's stock.
3. `flash-boot-test build/flash/rx-eab2844b.elf --write`: written, read back ok.
4. `heartbeat`, polled every 2 s for up to 60 s: stage `0x15` main loop running, counter moving, no fault record. On 30 Nov 2026 the image sat in `0x14` audio for about 17 s and reached `0x15` 19 s after reset; a single read right after the write shows `0x11` and is not a failure. Any other stage names the step it stopped in (`0x10` HAL start-up, `0x16` clocks, `0x17` peripherals, `0x11` bus and expanders, `0x12` panel, `0x13` `Board_InitFull`, `0x18` config and channel stores, `0x14` audio).
5. The owner's checks, one line each:
   - The main screen draws.
   - The knob tunes: clockwise up, one step a detent, no hop back.
   - BAND, MODE and the digits work.
   - 7.1 MHz LSB on the antenna: audio from the speaker, the S-meter moving.
   - FM broadcast, or 145 MHz NFM, if receive works there.
6. `restore-all --write`: the stores (sectors 10-13), then the app (1-9), in one halted session, so the stock never starts on our store data. Prefer it whenever our image has run, since it wrote both regions. `restore-store --write` then `restore-app --write` stay for a region alone, or when a runner from before `restore-all` is the one reviewed.
7. `verify-app` and `verify-store`: all sectors match the backup.
8. If our image turns the radio off and it won't stay on (30 Nov 2026): the owner holds Power the whole time while `restore-all --write` runs; its `reset halt` keeps our code from cutting the power, and the stock, started by its `reset run` on its own stores, then holds it. On 30 Nov 2026 (14:58 UTC) this was done with `restore-app --write` first and the stores straight after, so the stock ran about 15 s on our stores; `restore-all` closes that gap. Then step 7.

## Plan: the next receive-only run (rx-power)

From `docs/reports/rx-power.md` § Next device run must show (branch `rx-power`). For the coordinator with the owner at the radio, after the owner's OK in the thread. The image is `build/flash/rx-ebc3f03b.elf` (fork `ebc3f03b`: `rx-screen`, `audio-ear`, `power-fix` and `spk-clip` on top of the first run's `5580785f`; kept out of the build folder so no build overwrites it), passed by `docs/reports/rx3-review.md` (the speaker clip it asked for is `spk-clip`, done after it); `ELF` below is that file, for the write and every `diag` read. The runner is master's `tools/swd` from the `runner-diag` merge, its diff read by the coordinator first. Never press PTT. Each step is one runner call or one owner check; stop at the first failure, and from step 3 on any failure goes straight to steps 9 and 10. The owner taps keys only; Power is held only in step 8, which comes last.

1. The radio on and awake, on the stock: first the owner turns it off with Power and on again, so the stock saves its settings to the serial EEPROM (it saves only at a normal power-off or a menu save). Then `verify-app` and `verify-store`: sectors 1-9 and 10-15 match the backup. When `verify-store` names only sector 14 (the stock saved settings since the backup), `save-store`, then `verify-store` again, which must match.
2. `flash-boot-test ELF --write`: every part written (the "wrote" counts), read back ok, core reset and running.
3. `diag ELF` about 5 s after step 2's `reset run` (at 2 s start-up is not done and the block is still zero): magic ok; the `RCC_RSR` line names why the radio last reset; `dim_ticks` moving; the backlight and display lines (device code `0x7789` is a constant in our code, not the panel's reply); the screen words (expanders started, the reset writes' status, panel commands sent, SPI2 failures) read as `docs/reports/rx-screen.md` § What the next run's diag settles.
   Then `gpio --label ours-rx` (about 1 min): every pin's mode and level, checked against the stock's record `20261130T012941Z-gpio-rx.txt` with the list in `docs/reports/panel-supply.md` § 3.
4. `heartbeat`, polled every 2 s for up to 60 s: stage `0x15`, counter moving, no fault record.
5. `diag ELF` again, 30 s or more after step 2: magic, `dim_ticks` still moving, and `RCC_RSR` naming only the reset that started this run (the image clears the flags at each start, `RMVF`, so they no longer pile up). A restart since step 3 shows as `dim_ticks` and polls lower than there, with `RCC_RSR` naming its kind (pin, watchdog, brown-out, software); one between the two reads shows as `dim_ticks` "went down". With a black screen: PD2 high and in output mode points at the panel's start-up; PD2 low at the dimming or blanking.
6. The owner's checks, one line each: the main screen draws; the keys stay unlit (expected: the key light is not driven yet); the knob tunes; BAND, MODE and the digits work; 7.1 MHz LSB gives audio from the speaker (volume 24 on a fresh config) and a moving S-meter; turning the volume up to 30 gets louder without crackle.
7. The owner changes one setting (the band) for step 8's save check.
8. Power, last: the coordinator starts `diag ELF` and the owner presses and holds Power at once, until the radio turns off. Expected: pressed 1 in the reads with the held time rising, and the radio off at about 3 s (the code powers off on a 3 s hold). Off means the rail is cut: the probe gets no answer once Power is released (the ST-Link does not power the MCU). The probe still answering means our power-off failed to cut the rail. Still on after 6 s of holding: PC8 is not the power key; let go and skip the rest of this step. The owner powers it on again: the band from step 7 is kept (the config was saved at power-off). Power held through a start (the 10 s check in the rx-power report) needs a second Power step: left for a later run.
9. If step 8 turned the radio off, the owner turns it on with Power: our image's first start from power-off (no run has done one), so `diag ELF` first, then the restore. `restore-all --write` with the radio on; if our image won't stay on, the owner holds Power through it (rx-boot plan step 8). `restore-all` has never run on the radio: if it fails, `restore-app --write` then `restore-store --write` at once, the pair that worked at 14:58 UTC 30 Nov 2026.
10. `verify-app` and `verify-store`: all sectors match the backup.

## Plan: the black screen, one change at a time (panel-fix)

From `docs/reports/panel-fix.md` (branch `panel-fix`). For the coordinator with the owner at the radio, after the owner's OK in the thread; about 25 minutes. Receive-only images in `build/flash/`, each one change on the one before: A `rx-aafc5dc6.elf` (SPI2 keeps SCK and MOSI driven between transfers), B `rx-aafc5dc6-m99fa50f.elf` (A, and exp 0 bit 5, the panel reset, left an input), C `rx-9d9d14f9.elf` (B, and D/C set before the select); `rx-3a45e396.elf` is C with the fan held low from the first lines of `main`. The runner is `panel-fix`'s `tools/swd` (diag reads 16 words; older images are refused). Never press PTT. Each step is one runner call or one owner check; any failure from step 3 on goes straight to step 7.

1. The radio on and awake, on the stock: the owner notes the AF and RF settings, turns it off with Power and on again (the stock saves its settings), then `verify-app` and `verify-store`; when `verify-store` names only sector 14, `save-store`, then `verify-store` again, which must match.
2. `gpio --label stock-spi2`: the last line gives the stock's SPI2 `CR1`, `CFG1`, `CFG2`: AFCNTR 1 means the stock keeps its panel pins driven between transfers, as image A does.
3. `flash-boot-test` A `--write`, then `diag` A about 5 s after its `reset run`: magic, `dim_ticks` moving, `SPI2 CFG2 ... AFCNTR 1`, and the `exp 0 inputs` line (bit 5 should read high after the pulse). The owner says what the screen shows. Lit: stop here, go to step 7.
4. Black: B the same way. `exp 0 inputs` bit 5 now shows the line's own level (high: the pull-up, as in the boot test; low: something else holds the panel in reset). Lit: step 7.
5. Black: C the same way. Lit or black, step 7 next.
6. Only when the owner wants the fan check: the fan image the same way, the owner says whether the fan stays off from power-on.
7. `restore-all --write` (if it fails, `restore-app --write` then `restore-store --write`), then `verify-app` and `verify-store`: all sectors match the backup.
8. Settings (the loss after both runs): the stock is running from the restore's reset. Before anything else, and before any power-off, the owner checks the AF and RF settings against step 1. Same: the owner turns it off with Power, waits 10 s, turns it on and checks again. Different: `dtcm-reset --reset` (a clean restart with the stock idle), then the owner checks again. Right now: the restore's reset caught our image mid-transfer on the shared I2C bus and the stock's boot-time read of its settings chip failed; every restore then gets a second restart. Still wrong: the owner sets them back by hand, and the chip contents go to a trace job.

## Plan: the boot test's pins, and what the full image sends the panel (panel-diag)

From `docs/reports/panel-diag.md` (branch `panel-diag` in both repositories). For the coordinator with the owner at the radio, each flash after the owner's OK in the thread; about 20 minutes. Images in `build/flash/`: the boot test `boot-924b1ba2.elf` (lit the panel before), and `rx-27113dfe-diag.elf`, the receive-only image with the panel command log, the panel read-back after its start-up, and a second start-up with the boot test's screen at about 5 s. The runner is `panel-diag`'s `tools/swd` (`diag` also reads `pmr171_lcdlog`; the 48-command log is in the run's record past the summary's cap). Never press PTT. Any failure from step 2 on goes straight to step 5.

1. The radio on and awake, on the stock: `eeprom-cache` (read only; note its SHA-256), then `verify-app` and `verify-store`; when `verify-store` names only sector 14, `save-store`, then `verify-store` again, which must match.
2. `flash-boot-test boot-924b1ba2.elf --write`. The owner says what the screen shows. Then `gpio --label boot-lit`, and `heartbeat` (the boot test has no `pmr171_diag`, so `diag` refuses it; the heartbeat row reads its counter).
3. `flash-boot-test rx-27113dfe-diag.elf --write`. The owner says what the screen shows before and after about 5 s. `diag` with the same ELF at about 20 s, then `gpio --label rx-diag`.
4. Only if the owner wants a second look: `diag` again, to see the counts move.
5. `restore-all --write` (if it fails, `restore-app --write` then `restore-store --write`), then `verify-app` and `verify-store`: all sectors match the backup. Then `eeprom-cache` again: its SHA-256 must match step 1's. Different: the coordinator compares the two saved `.bin` files by offset (offsets only, no values in any committed file).

What the answers mean:

- The boot test lights the panel and `gpio boot-lit` differs from `gpio rx-diag` on a panel pin (SPI2, D/C, select, backlight): that difference is the next fix.
- The UI appears after the 5 s re-start: the panel takes our start-up later but not at boot time, so the first start-up's timing or order is at fault (the log's ticks show when each command went).
- The boot text appears at 5 s but the UI never draws over it: the UI's own bytes are at fault; the log and counts show which commands (a `MADCTL`, `INVON`, `SLPIN`, `DISPOFF` or `SWRESET` after the start-up, or windows and `RAMWR` with the wrong data counts).
- Still black after the re-start, with pins matching the boot test's: look at the SPI2 kernel clock and the stock's /4 prescaler next.
- The read-back: RDDID 0x858552 means the panel answers on PI2 and is an ST7789V; RDDPM 0x9c means it is awake with the display on, so the black is in the pixels or the backlight path. All bytes 0xff or 0x00 means the line's idle level: PI2 does not reach the panel (or it does not drive it), which answers nothing about the panel's state.

## Plan: receive levels and the band path (expander-rx)

From `docs/reports/expander-rx.md`. Image F: `build/flash/rx-23726726-me684ac0.elf`. The radio runs image E, whose settings live in sector 10, so `verify-store` stops there (exit 3) and can't gate a flash from E: the stock goes back first. Each write after the owner's OK in the thread; each check gates the next write with `&&`. No key-up.

1. The radio on its own battery. `restore-all --write && verify-app && verify-store` (the stock back, sectors 10-15 and the app matching the backup).
2. `&& flash-boot-test build/flash/rx-23726726-me684ac0.elf --write`. The owner says what the screen shows.
3. The owner tunes 3.7 MHz LSB, 7.1 LSB, 14.074 USB and 28.5 USB, and says at each whether signals are louder than on image E. At each, `diag` with image F's ELF: its last two lines are our expander outputs (`expanders:`) and the band path's counts (`band path:` calls, failed variant reads, last apply, last frequency).
4. Image F stays on for the owner's use. When they want the stock: `restore-all --write && verify-app && verify-store`.

What the answers mean: rows 3, 4, 7 move with the band and `last_apply` is 0: the band path works; compare with the stock's reads in the report's table. `calls` 0: the tune never reaches the filter call. `variant_fails` rising: the row 0 read fails on the bus.

## Plan: the key light (key-light)

From `docs/reports/key-light.md`. No step writes flash or the EEPROM; step 1 is optional and runs the stock.

1. Optional, read-only, the stock on the radio: SET › KEY-LED ON, then an `expanders` read; KEY-LED OFF, then an `expanders` read. The owner says each time whether the keys are lit. Row 1 bit 14 should follow KEY-LED. Then LED_BRIGHTNESS at its brightest and its dimmest: the owner says what dims (the keys, a separate LED, nothing seen).
2. After the next image with `key-light` is flashed: the keys are lit from start-up with no menu change. If they are dark, check SET › KEY-LED (a unit that saved the old default holds OFF): turn it ON once.
3. Screen sleep: AUTO-SLEEP at 10 s, wait for the screen to blank: the keys go dark with it; a key press wakes both.
4. KEY-LED OFF: the keys go dark within a moment and stay dark through a sleep and wake; ON lights them again.
5. LED_BRIGHTNESS 0 to 5: the owner says what dims. Expected: not the keys (they are on or off only); if the keys do dim, PB9 is in the key light's path and the report's Next applies.

What the answers mean: keys follow KEY-LED and sleep: done. Keys dark with row 1 bit 14 high: bit 14 is not the key light; recheck the trace. Keys dim with LED_BRIGHTNESS: the brightness belongs to the keys through PB9, and the menu text should say so.

## Plan: the keys on the main screen (ui-keys)

From `docs/reports/ui-keys.md`. Image G: `build/flash/rx-<fork>-m<main>-ui.elf` (the report names it). Receive only: no key sends; no step writes the EEPROM or sectors 0, 14, 15. The flash itself only with the owner's OK in the thread, as image F's plan, the stock back first if the radio runs an image whose settings block `verify-store`.

1. After the flash, on the main screen, the owner presses each key short, then long, through the key table in the report, and says what the screen did. TUNE long, `.` long and 1-4 long: the key line says sending is off; nothing else happens.
2. Typed frequency: 7, 0, 7, 4, MENU (the knob press): 7.074 MHz. Then 1, 4, `.` (once the `.` key's code is known), 5, hold MENU: cancelled, the frequency stays.
3. Band list: BAND, turn the knob and press ▲ ▼: the row moves; MENU tunes there; BAND again closes it; MODE with it open closes it and changes the mode.
4. Step: the knob press steps 1 Hz to 100 kHz; the underline follows; the knob tunes by it.
5. Key line: shown for 5 s after each key, then gone. Sleep: AUTO-SLEEP at 10 s, wait for the screen to blank, press MODE: the screen wakes and the mode stays.
6. Hand mic: A, B, C, D, P1-P4, UP, DWN, `*`, `#`: each does what its panel key does. With no mic plugged in, five minutes on the main screen: no key fires by itself.
7. MENU held: UHSDR's menu opens (the apps screen comes later); MENU in the menu closes it, and the keys go back to the main screen's map.
8. The unnamed keys (`docs/reports/key-codes.md`): needs an image with `pmr171_keylog` (fork `key-codes` `6e570c82` or later; image G built from `08f63704` has none, and the row refuses it). The owner taps SPLIT, R/X, A/B, DSP, `.` and Power one at a time, short (Power only a short tap), and says which; after each, `run.py key-code ELF`: its "last key" code is that key's. Unnamed before the session: 2, 5, 9, 12, 16, 29, 30 (seven codes for six keys). A read of AXI SRAM can lag the D-cache: if the event count has not moved, run the row again a few seconds later. Then the coordinator adds the names to `firmware/keys/keys_map.c` and the jobs to `firmware/uikeys/`.

## Plan: receive on each band (rx-fix)

On the next image (with fork `rx-fix`), one `diag` row per step, each with its own `--label`; the owner tunes, then says what they hear (noise, a station, silence) before the row runs. Receive only, no key-up.
1. 3.7 MHz LSB (`--label rx-3m7`).
2. 7.1 MHz LSB (`--label rx-7m1`).
3. 14.074 MHz USB (`--label rx-14m074`).
4. 28.5 MHz USB (`--label rx-28m5`).
5. 145 MHz FM (`--label rx-145`).

Each record should show `band path variant: row 0 read, A 2, model setting 0xff, model used 6` (or the setting the owner saved), `last apply 0 (OK)` at that frequency, and rows 3, 4 and 7 off their start-up values (0x0c00, 0x1080, 0x0803). Silence with all three in place points at the next suspects in `docs/reports/rx-fix.md`.

## Plan: settings at the first start and the 1 MHz step (rx-sound)

After the next flash of an image with fork 3856ec60 or later, no TX.
1. At the first start, before any key: `tools/swd/run.py diag <elf>`. Expect `rx store ... store flash, no record of ours: every setting at its default` after a stock restore (`our record: settings loaded` on later starts), and `rx settings ...: mode LSB, DSP active 0x00 (NR 0, NB 0), AGC slow`. A store of `error, no store` means the flash store failed to format: report it.
2. The owner listens on 40 m LSB (7.074 MHz) and 20 m USB (14.074 MHz): the strip shows a 3.2k filter, no NR or NB, and the audio is clear, not muffled.
3. The owner presses the knob until the step reads `STEP 1 MHz`, with the underline under the MHz digit; one knob turn moves 1 MHz; the next press goes back to 1 Hz.

With fork a8db2d93 or later (rx-spectrum), the owner looks at the main screen:
4. The top quarter holds the strip, the big frequency, the meter and the VFO line; the spectrum fills the next third (rows 60-119), the waterfall the rest down to the screen's last row, with no unused rows at the bottom.
5. No light blue box in the spectrum. The key line shows over the waterfall's bottom rows; when it goes, the waterfall fills those rows on its next line.
6. Tune by several 1 kHz steps: the waterfall's lines shift with no black strip at the side; the uncovered side shows the line's own noise colour. Change the step and open and close the band list: note any amber block after the VFO B frequency or near STEP and the meter (rx-spectrum could not reproduce them in panelsim).

## Plan: the quick panels and UHSDR's menu (ui-panels)
Image: the coordinator builds it from the merge of `ui-panels` (both repositories). Receive only; no key-up.
1. AF short: the Audio panel opens at Volume. Turn the knob: the volume changes and you hear it; the frequency does not move. ▲ ▼ move the row; ◀ ▶ change Treble and Bass and you hear them. AF short closes it; reopen, MENU closes it; reopen, MODE closes it and changes the mode.
2. RF short: RF gain, AGC (I-V, OFF), IF gain, Squelch (in FM), A/B each change and act. RF held: USB audio, every row marked ` *`.
3. BW held: the Spectrum panel, every row marked ` *`. DSP short: NR strength and NB threshold act with NR and NB on.
4. PA short: Power, Range, Drive are marked; Range L stops Power at 5 W. Nothing transmits.
5. BAND held: CW keyer speed, keyer and pitch (in CW, the sidetone pitch moves). SPLIT held: CTCSS; R/X held: Repeater offset; both marked.
6. Each change: no flash, only the changed rows redraw.
7. MENU held: UHSDR's menu. The knob and ▲ ▼ move between rows; ◀ ▶ change a value and open or close a group; the knob press opens a group; the knob held closes the menu and the main screen returns.

## Plan: the DSP key and settings kept over a power-off (rx-keys)

After the next flash with this branch (fork `rx-keys`), with the owner at the radio:

1. `diag`: the new line `store state` shows the flash start `ok` and the lock bits seen before it; `rx store` reads `flash` (0xFF), not 0x05.
2. Press DSP: its panel opens. Press SPLIT, R/X, A/B and `.` in turn: each does its job (`.` short is the DMR key, a message in this image). `key-code` after each: the name and the new `last key timing` line.
3. Tap one key once and let go at once; `key-code`: a short and no long. If a long follows, its timing line says whether the line read held again at once (about 1520 ms after the short) or a second press.
4. Change one setting (the AGC or the filter), `diag` (store state: a save, `ok`), power off with the Power key, power on, `diag` again: the setting is still there and `rx store` says our record was loaded.

## Plan: the audio interrupt's rate and the waterfall (rx-waterfall)
Image: the coordinator builds it from the merge of `rx-waterfall` (both repositories). Receive only; no key-up. Report: `docs/reports/rx-waterfall.md`.
1. Wait 30 s after power-up, then one `diag` read with the image's ELF: `dim_ticks` "moving, 1500 in 1 s" (1499-1504 passes). "started between the reads" means the interrupt was still starting: read again once.
2. The owner watches the waterfall at each speed of the Spectrum panel's Waterfall speed (until that row is bound, at UHSDR's default, speed 10) and says how it scrolls: one thin line at a time or in steps of three rows, and whether it lags the trace.
3. A steady carrier (a broadcast station) shows as one column or two, not a blurred band three or four wide; noise shows as single specks, not pairs.
4. Tune by several steps: the lines shift with the tuning and the text and trace stay clean (the pixel writes changed: any stray colour, torn line or garbled row is a finding).

## Plan: the mode each band starts in (rx-band)
Image: the coordinator builds it from the merge of `rx-band` (both repositories). Receive only; no key-up. Report: `docs/reports/rx-band.md`.
1. Note the mode shown, then open the band list (BAND) and pick 40 m, 20 m, 2 m and 70 cm in turn; write down the mode shown at each. Expected on a band the store holds nothing for: 40 m LSB, 20 m USB, 2 m FM, 70 cm FM. A store written by an earlier image already holds a mode for every band (UHSDR saves all of them, LSB where none was set), so on this radio a band may come up in that saved LSB: that is the band memory working, not a finding. To see the defaults, run this after a settings reset, or set FM once on 2 m and 70 cm and check it is kept.
2. On 20 m, change the mode (MODE) to LSB. Band list to 40 m, then back to 20 m: 20 m shows LSB, and 40 m shows the mode it had before.
3. Type a frequency on another band (145.000 MHz, then 14.074 MHz): each lands in its band's mode as in steps 1 and 2.
4. Power off and on after step 2: 20 m still comes up in LSB (the band memory is saved with the settings).

## Plan: the flash store's first save (rx-store)

After the next flash, with the owner's OK for it in the thread. Image J left page 0 with only its receive mark (sector 10's first flash word) and page 1 blank; the new image finishes that page at its first start with no erase (host case "the next boot: page 0 only the receive mark").

1. Before the write rows: `verify-store` now reads sectors 10-11 as changed, since image J wrote one flash word there. `restore-all --write` puts them back from the backup first, so after it `verify-store` matches again. The pre-write `verify-store` (§ above, three passes) can't pass while our store is on the radio: it needs a mode that names sectors 10-11 as ours (reported, not a stop) and still requires 12-15 to match. Until a job adds it, run `verify-app`, then `restore-all --write`, then `verify-store` three times.
2. Flash the new image, then `diag`: `store state` reads flash start ok (Flash_Init 0), bank 2 unlocked after, and `store failure: none since start`. A failure line names the step (`bank 2 locked`, `erase failed`, `program failed`, `program still busy`, `read back differs` and others), the flash word or sector, and bank 2's SR2 error bits and HAL code: stop there and bring it back.
3. Change one setting from the panel (say the AGC mode), then `diag`: the save count has risen and the last save reads ok.
4. The owner turns the radio off and on, then `diag` again: flash start ok, no failure, and the setting kept on screen. A second start erases nothing (host case), so the save count starts from 0 again with the same setting.

## Plan: the panel's pixels by DMA (rx-panel-dma)
Image: the coordinator builds it from the merge of `rx-panel-dma` (both repositories), flashed only after the owner's OK. Receive only; no key-up. Report: `docs/reports/rx-panel-dma.md`. `diag` doesn't print the new fields yet (`tools/swd/run.py` is `diag-problems`' to change): read `pmr171_diag` by symbol, `lcd_dma` at +72, `lcd_dma_fb` at +76, `wf_lines` at +80.
1. Wait 30 s after power-up, then two reads 10 s apart, the waterfall on screen: `lcd_errors` low 16 bits 0 at both (no SPI2 failures); `lcd_dma` moving (runs by DMA); `lcd_dma_fb` 0 (no fallback to the polled path, no timed-out run); `wf_lines` difference / 10 is the waterfall's lines a second (the code predicts up to about 13 at the fastest speed: see the report).
2. The owner tunes by several steps, opens and closes the menus and quick panels, and watches the waterfall: the screen keeps up with the keys, no stray colour, torn line or garbled row, the text and trace stay clean.
3. Read once more after step 2: `lcd_errors` and `lcd_dma_fb` still 0.

## Plan: the store's read-back (rx-readback)

After the next flash, with the owner's OK for it in the thread. Image K left sector 10 with only the receive mark and sector 12 blank; the new image finishes page 0 at its first start with no erase, and opens the channel store (host case "image K's state at the next boot").

1. The write rows as in the rx-store plan above (`verify-app`, `restore-all --write` if sectors 10-13 are to start blank, `verify-store` three times), then flash the new image.
2. `diag`: `store state` reads flash start ok (Flash_Init 0) and `store failure: none since start`. A `store note ... read back passed on read N` line means the first read after a program came back bad and a re-read passed: the radio runs, but bring the line back (it names the first read: unreadable with SR2's ECC bits and the bus fault status, or the word and value read). A `store failure ... read back differs after 4 reads` line: stop there and bring it back.
3. Change one setting from the panel (say the AGC mode), then `diag`: the save count has risen and the last save reads ok.
4. The owner turns the radio off and on, then `diag`: flash start ok, no failure, the setting kept on screen.
5. The channel store: `diag`'s channel lines show the store open (not read only, not closed), and a read of sector 12 over SWD shows a header at 0x08180000 after the boot's import, or the sector blank if no stock channels were found. A second start erases nothing.

## Plan: the apps grid and its screens (ui-apps)
Image: the coordinator builds it from the merge of `ui-apps` (both repositories), flashed only after the owner's OK. Receive only; no key-up. Report: `docs/reports/ui-apps.md`. The owner presses the keys; each step's photo is its evidence.
1. Hold MENU on the main screen: the grid's 14 apps, two pages. The arrows move the box, digits 1-9 open, MENU opens, hold MENU goes back home. An app with nothing behind it (say DMR) opens the "not built" page; any key goes back.
2. SET: up and down move the row, left and right change it. Brightness and auto-sleep act at once; step changes the main screen's step. Turn the radio off and on: the four new rows (key labels, linked view, apps order, clock) kept. TX lock and TX range only change their values: no key-up is tried.
3. VSWR: the grid, the band and the marker draw; left and right move the marker; MENU shows the line "The sweep transmits: off in this receive-only image" and nothing else happens.
4. Links, with the laptop app on USB: the session shows; when the app asks for control, ▶ on the radio accepts it and ◀ refuses; with control held, ◀ takes it back. Then, with Linked view "when linked", leave the main screen up while the app holds control: the linked view shows; any key gives the main screen back until control ends.
5. Watch for UHSDR's own draws (S-meter, clock, messages) over any of these screens: a photo of each one seen.
6. A link asks for control (USB or Bluetooth): wait about 1 s after the prompt appears, then a short RIGHT on the panel: accepted, the link in control. Again with LEFT about 1 s after: refused. A RIGHT sent by the link itself answers nothing.

## Plan: the mode's home screens (ui-modes)

Image: the coordinator's build of main `ui-modes` and fork `ui-modes` (receive-only). Each flash needs the owner's OK in the thread. No TX: every key that would send does nothing.

1. Main view up, mode USB, FT8 off: the main view stays (no home screen for USB, LSB, AM, FM).
2. MODE to CW on a busy CW frequency (e.g. 14.040 MHz), CW decoder on in UHSDR's menu: the text screen opens; the text scrolls in as decoded; the stats line shows the decoder's WPM ("No CW heard" with nothing there, "CW decoder off" with it off). ▲ scrolls back ("▲ n back"), ▼ forward. MENU: "Sends: off in this receive-only image", nothing keyed.
3. Hold MENU: the apps grid; hold MENU again: back to the text screen.
4. RTTY (UHSDR's DIGI mode set to RTTY) on 14.080-14.090 MHz: the text screen, "45.45 Bd   170 Hz shift"; PSK31 (DIGI, BPSK) near 14.070 MHz: "BPSK31".
5. USB with FT8 on (SET menu FT8, 14.074 MHz, clock set from GPS or a link): the FT8 screen opens; the slot timer counts down each second and the bar fills; the list fills each 15 s with dB, Hz and message, CQs in amber; the knob and ▲▼ move the picked line; ◀▶ cycle the sort; MENU and the knob press say sends are off.
6. Switch back to USB with FT8 off: the main view returns. Watch for UHSDR's own draws (filter changes, the knob's frequency) over the two screens and note where.

## Plan: store-12 (read rows only, after the next flash and `restore-all --write`)

1. `verify-store` before the start: sectors 10-13 match the backup.
2. After about 35 s: `diag --label <image>`: the store lines; Flash_Init 0, no failure, or a failure naming sector 10's word.
3. `flash-state`: sector 10 word 0 the receive mark, word 1 the valid mark; sector 12 word 0 our header when the import finished; SR2 no error bits.
4. A second start (owner's reset): `diag` shows Flash_Init 0, and `flash-state` shows sector 10 unchanged.
5. With store-review-3's MPU record in the image, the same `diag`: the `mpu left` line. `none of 3-15 on before MPU_Config` closes the question. Otherwise each region named was on and is now off: note its base, size, `cached` or not, and `covers bank 2`.

## Plan: store-13 (read rows only, after the next flash and `restore-all --write`)

1. `verify-store` before the start: sectors 10-15 match the backup.
2. No `diag` or other SWD row before 30 s after the start (rules out an SWD read during Flash_Init).
3. At 30 s or later, `diag --label <image>`. Fix working: Flash_Init 0 and either no store failure, or a `store note` (step 8 or 9): "read back passed within N reads" says how long the word took to read right; ", the program ended after the HAL's wait (EOP seen late)" says the wait returned before the program ran; "passed after a second issue" says a program never ran (image N's drop). Fix not working: a `store failure` with step 8 ("differs after 16384 or more reads") or step 9 ("still wrong after a second issue"): note both words, the late text, and the word.
4. `flash-state`: sector 10 word 0 the receive mark, word 1 the valid mark; SR2 without EOP (the store now takes an EOP that comes up after the HAL returns), no error bits, ECC_FA2 0.
5. `verify-store` after: sectors 14 and 15 still match the backup (the guard held); 10-13 differ only where the store wrote.
6. What splits the two causes left: EOP seen late with a pass means the wait returned early (a posted program); a pass after many reads with no EOP seen means the reads were served stale while the program had ended inside the HAL's wait.

## Plan: store-14 (read rows only, after the next flash and `restore-all --write`)

Rows 1-5 of "Plan: store-13" as they are, each its own record, on A (the first start after the restore) and B (a start after a plain reset). Added to row 3, in the same record: FLASH_SR2 0x52002110 and FLASH_CR2 0x5200210C, then 0x08140000 read twice over SWD 1 s apart.

1. `store failure` step 10, "read back blank ... though the HAL saw the program end (EOP), not issued again": the program ran inside the HAL's wait and the core's reads were wrong (stale or from elsewhere); no second program went onto the word. Then the next job looks at the read path (the MPU region over 0x08140000 at that moment, the AXI read path), not the program.
2. Step 9 ("still wrong after a second issue"): the HAL's wait ended without EOP, so the program had not run when it returned; with SR2 then showing WBNE (bit 1) or QW (bit 2) the word was still in the write buffer or queue.
3. Step 8 with ", the program ended after the HAL's wait (EOP seen late)": the program ran late, after both waits.
4. SR2 in row 3: 0 is idle with nothing pending; EOP (bit 16) left set means a program ended after the store last looked; WBNE or QW set long after means a word still pending. CR2: 0x31 locked, PSIZE x64 (as R3); PG (bit 1) or FW (bit 6) set after the store means a program left open.
5. The two SWD reads of 0x08140000: the mark in both with the store failed points at the core's reads; blank then the mark points at a late program.

## Plan: rx-waterfall-2 (read rows only, after the next flash)

1. Power on without touching MENU. At 30 s or later, `diag --label <image>`, twice 10 s apart: waterfall lines a second (image O: 6.9 at 8 MHz), panel DMA runs (rising), fallbacks and timeouts 0, SPI2 failures 0, `bk_missed` 0.
2. The owner looks at the screen: the frequency text, the meter, the trace and the waterfall clean (no shifted or speckled pixels, no wrong colours), and the waterfall's pace beside image O's. Then tune across a band edge and change band (the BK4819 runs on the same bus at its own 8 MHz: receive still follows).
3. If the screen garbles: power off, hold MENU, power on and keep holding until the screen is up. Panel writes then run at 8 MHz until the next power-on; `diag` as in row 1 for the record. Report it: the fast speed then needs a step down to 16 MHz (`SPIBUS_DIV_PANEL_FAST` 4 in `firmware/spidma/spibus.h`).

## Plan: mode-band (after the next flash; no TX)

1. Power on. At 30 s or later, `diag --label <image>` for the record: Flash_Init 0, no `store failure`.
2. The band list to 40 m: LSB on the screen. Then 20 m: USB. Then 2 m: FM. Each on a band not used since the store was last reset; a band showing LSB above 10 MHz may hold a mode saved by an image before rx-band (UHSDR's default was LSB for every band): note it.
3. On 20 m, MODE to CW. The band list to 40 m (LSB), then type 121.5 MHz (121500 and MENU): AM. The band list back to 20 m: still CW.
4. Type 21074 and MENU: 15 m in USB. Type 145500 and MENU: 2 m in FM.
5. Power off with settings saved, power on, the band list to 20 m: CW (the band memory reached the store). `diag` as in row 1.

## Plan: boot-handover (read rows only, image R3, fork 1572de61)

Two starts, each run twice: A, the first start after `restore-all --write` and a power-on; B, a start after a plain reset. Each row its own record. Addresses from `build/flash/rx-1572de61-m5f8207e-r3.elf` (Reset_Handler 0x080202f8, main 0x08026268).

1. Halt at Reset_Handler (hardware breakpoint 0x080202f8), read: SCB_CCR 0xE000ED14 (expect 0x00060200: IC on, DC bit 16 off; DC set would bring the cache-drop mechanism back), MPU_CTRL 0xE000ED94 (5), RCC_RSR 0x580244D0 (A: PORRSTF bit 23 set; B: SFTRSTF bit 24 or PINRSTF bit 22 only), RCC_CR 0x58024400 (PLL1ON bit 24 clear; set means the bootloader's PLL-off write raced its clock switch), RCC_CFGR 0x58024410 (SWS bits 5:3 = 0, HSI), FLASH_ACR 0x52002000 (WRHIGHFREQ bits 5:4 = 3), FLASH_CR2 0x5200210C (0x31, locked), FLASH_SR2 0x52002110 (0), SYST_CSR 0xE000E010 (ENABLE 1, TICKINT 0), NVIC_ISER0-7 0xE000E100-0xE000E11C (all 0), PWR_D3CR 0x58024818 (VOS bits 15:14), PWR_CSR1 0x58024804 (ACTVOSRDY bit 13).
2. Halt at main (0x08026268), read 64 words from 0x2403C8A4 (top of `.bss`, below _ebss 0x2403c9a4, expect 0) and 16 from 0x24000130 (`pmr171_store_state`, expect its initial value): any difference from the ELF's image rules out the copy and zero as done.
3. After the store's first program (the existing store-13 `diag` row): PWR_D3CR and PWR_CSR1 again, FLASH_SR2 and FLASH_CR2, and 0x08140000 read twice over SWD 1 s apart. A failing on A only, with RCC_RSR showing POR and ACTVOSRDY low or VOS changing, points at the supply on a power-on; A failing with everything above as expected leaves the store's own wait (Next in `docs/reports/boot-handover.md`).
4. Waterfall: on B with settings loaded and on a start with the store failed, the existing `diag` row's waterfall lines plus the settings words the store loaded; compare which loaded fields differ from the defaults.

## Plan: rx-waterfall-4 (read rows only, image R3 stopped; no halt, no write)
Read each twice, 1 s apart, while the waterfall is stopped; then once more after a key press. Addresses from `build/flash/rx-1572de61-m5f8207e-r3.elf` (gdb `&(name)`); the `sd.*` and glue statics were not resolved (gdb hung): get them with `gdb -batch -ex 'p &sd.state' ELF` and so on.

| Symbol | R3 address, size | Waterfall runs when |
|---|---|---|
| `ts.waterfall.scheduler` | 0x24015e8a, 2 | counts down 1500/s to 0, then reset to speed x 10; stuck non-zero = the audio tick stopped decrementing it |
| `ts.waterfall.speed` | 0x24015e88, 1 | 1-30 (10 default); 0 = off |
| `ts.waterfall.vert_step_size` | 0x24015e81, 1 | small (1 default); a line every N frames |
| `ts.scope_scheduler`, `ts.scope_speed` | 0x24015e78, 2; 0x24015e7a, 1 | as above, for the trace: tells whether the trace stopped too |
| `ts.flags1` | 0x24015f0a, 2 | `FLAGS1_WFALL_ENABLED` set |
| `ts.txrx_mode` | 0x24015dce, 1 | RX (0) |
| `ts.powering_down` | 0x24015e70, 1 | 0 |
| `ts.lcd_blanking_flag` | 0x24015f30, 4 | 0 |
| `ts.menu_mode` | 0x24015db4, 1 | 0 |
| `ts.mem_disp`, `ts.SpectrumResize_flag`, `ts.VirtualKeysShown_flag` | 0x24015f6c, 0x24015f38, 0x24015f3c, 4 each | all 0 |
| `ts.ptt_req` | 0x24015dd0, 4 | 0 (else each line's draw loop exits at once) |
| `sd.state`, `sd.RedrawType`, `sd.enabled` | not resolved | state cycles 0-5; RedrawType bit set then cleared; enabled 1 |
| `sd.wfall_line_update`, `sd.wfall_line` | not resolved | update 0 when a line is due; wfall_line moves |
| `pmr171_diag.wf_lines`, `pmr171_dma.inflight`, `.runs` | not resolved | wf_lines rises; inflight 0 between lines |
| `pmr171_data_only` (ui_spectrum.c), `up` (pmr171_uimodes_glue.c, pmr171_uiapps_glue.c), `ready`, `st.panel`, `bar_shown` (pmr171_uikeys_glue.c), `keybar_on` (pmr171_mainview_glue.c) | not resolved | data_only 0, both `up` 0, `st.panel` 0 (UK_P_NONE) |

Reading: whichever value sits outside its "runs when" column names the gate (report `docs/reports/rx-waterfall-4.md`).

## Plan: the tester build sitting (sitting-1)

The owner at the radio, about 15:00 UTC 4 Dec 2026, with the 1.0-beta1-test.1 build (`~/Work/rc/1.0-beta1-test.1/FW-NEW.bin`, SHA-256 `d8a8b455...`) and the stock V3.7.6 `FW-NEW.bin` on a stick. The radio on its own battery; the probe on `P6` as in "Before the first session". The steps for the stick, the cable and going back are in `docs/tester-guide.md` (Install by USB stick, Install by cable, Going back): follow them, don't copy them here. Every write (a stick install, a cable write) and the key-up needs the owner's OK in the moment, and a stop at once if anything on the stop list below shows. No values read from this unit go in the record (calibration, channels, ids, keys). Each `verify-protected` compares sectors 0, 14 and 15 with the stock backup.

| # | Radio's state (set by hand) | Row run by the coordinator | Settles | Time |
|---|---|---|---|---|
| 1 | As found, on its battery, receive | `probe`, `verify-protected`, then `save-store` | the guards pass; sectors 0, 14, 15 match the backup before anything changes; a fresh copy of sector 14 to compare against | 4 min |
| 2 | Off; the stock V3.7.6 `FW-NEW.bin` on the stick, in the USB-A port; the owner's OK; hold BAND and switch on, and if the update doesn't start, power instead | `verify-protected`, after the owner reports | which key starts the update (BAND or Power; the guide says BAND first); the stock V3.7.6 installs; sectors 0 and 15 still match. Sector 14 may differ only because the stock saved its settings after it started (it is the stock's store); then `save-store` before step 3 | 10 min |
| 3 | Off; the tester build's `FW-NEW.bin` on the stick; the owner's OK; the update key found in step 2 | `verify-protected`, after the owner reports | the owner notes the boot screen and version, TX Lock on at the first start, the stock channels copied; the protected sectors still match | 10 min |
| 4a | Tester build, WSPR screen, MENU held to open the Apps grid | none, the owner reports, with a photo | the line through the GPS and HFSS tiles: still there or gone; the FT8 help line: cut off or whole | 3 min |
| 4b | Tester build, on the owner's antenna (no dummy load), the band quiet | none, the owner reports | the S-meter's reading (it read S9+40 on an empty band before) | 2 min |
| 4c | Tester build, WSPR screen, MODE list | none, the owner reports | picking USB from the MODE list leaves WSPR | 2 min |
| 5a | Tester build; the radio's USB-C cabled to the PC; the app's Update firmware steps; the owner's OK for the write | `verify-protected` after the write | the cable update writes sectors 1 to 9 and the protected sectors still match | 15 min |
| 5b | Cable revert to the stock build, the same steps with the stock `FW-NEW.bin`; the owner's OK for the write | `verify-protected` after the write | the cable route installs the stock V3.7.6; the protected sectors still match | 15 min |
| 6a | Back to the tester build by stick (from the stock, the app can't restart the radio into its updater); the owner's OK for the write | `save-store` before (the stock has run), `verify-protected` after | the tester build runs again; the protected sectors still match | 10 min |
| 6b | Tester build; the owner is there and says yes in the moment; TX Lock off, TX range filters, lowest power, the owner's antenna through the ATU (the owner picks); the owner keys PTT for at most 5 s and watches the power and SWR | none, the owner reports the power and the SWR (`gpio --label tx-<f>` and `tune --label <f>-tx` only if the owner asks for a read while keyed) | the power read; the SWR; that the SWR trip holds if it shows | 10 min |

About 80 minutes. Steps 5 and 6 can be dropped if step 2 or 3 stops the sitting.

Stop list: stop at the first of these, tell the owner and write nothing more.

| What shows | What comes next (the tester guide's Going back) |
|---|---|
| a `verify-protected` failure | no further write; keep the log; the coordinator compares the three sectors with the backup before any more rows, and the restore drill (`restore-all --write`) needs the owner's OK |
| an "Error Code" on the screen, the light blinking | the owner turns the radio off; code 2 (file name or stick format) and 3 (file too big) stop before the erase; after any other code, hold the update key with a good stick in and the install runs again; then `verify-protected` |
| a power cut during a write | the radio is off with a part-written app; the bootloader is untouched, so hold the update key with the stick in and install again (the stock V3.7.6 first); then `verify-protected` |
| the SWR above the trip, or the power not as set | the owner unkeys at once; TX Lock back on; no second key-up; the record gets the reading and the frequency |

## Screen read-back (screen-read, Part 3)
- 15 Dec 2026 02:01 UTC, merge 28, 3.503 MHz LSB, receive only, no flash write: `run.py screen --write --out F.png` (the whole screen, SPI2 a half-duplex receiver on PI3) in one halt of 90.1 s; RAMRD takes 8 dummy clocks (`--dummy 8`); PNG `~/Work/pmr171-re/swd/runs/screen-20261215T020112Z-frame.png`. Restore read back DIFFERS and the firmware logged one panel DMA timeout; it carried on (`diag` 02:03 UTC). `docs/reports/screen-read.md` Part 3.

## Plan: the store-v2 run (store-run.sh)

`tools/swd/store-run.sh [--dry-run] NEW_ELF [OLD_ELF]`, one runner row a step; the steps, lines and exits are in `docs/reports/store-v2.md` § Device run script. Step 3's `storedump compare` decides whether every setting, key and channel came over (keys shown only as same or differs); step 5 puts step 1's sectors 10-13 and OLD_ELF back with `flash-boot-test --from` and one reset. Needs the owner's OK for the writes.
