# Hardware dump for testers: design

Written 8 Dec 2026 (job hw-dump-design). Design only: nothing here is built or tested yet; the code job is in section 6.

Testers with a PMR-171, TBR-119 or Q900 run one read-only command. They keep a full backup of their own radio; we get a summary, safe for a public issue, that tells boards, builds and chip revisions apart. Sources: RM0433 rev 9 (section numbers below), `tools/swd/run.py` (run.py), `docs/hardware-reference.md` (HWR).

## 1. What is read

Every read is a debug-port memory read (openocd `mdw`, `mdb`, `dump_image`) with the core running. The script never halts the core, never runs code on the MCU and never writes a register itself. The writes in a session are openocd's own, on connect, as in every row of `tools/swd/`. Its Cortex-M examine (`src/target/cortex_m.c`, which `hla_target.c` uses for the ST-Link) sets DHCSR.C_DEBUGEN, writes DEMCR = TRCENA, and zeroes every FPB comparator and DWT function register; the examine-end handler in `target/stm32h7x.cfg` sets DBGMCU bits (debug clocks, debug in sleep, stop and standby, watchdogs frozen while halted, trace clock) and the trace funnel. They stay until the radio loses power; a power cycle clears them. While C_DEBUGEN is set, a BKPT instruction run by the radio's program halts the core with no debugger attached; whether the stock runs one is not known. The guard session reads DEMCR after the connect, so `demcr` shows TRCENA set. Checked against openocd 0.12.0's source; the installed build (0.12.0-01004-g9ea7f3d64-dirty) names commit 9ea7f3d64, the 0.12.0 release commit, whose three files are the same, but its local changes (the `-dirty`) are not known.

| what | address and size | source | private dump | summary |
|---|---|---|---|---|
| guard words: CPUID, DBGMCU_IDC, FLASH_OPTSR_CUR | 0xE000ED00, 0x5C001000, 0x5200201C | run.py | regs.txt | decoded |
| DEMCR; RCC_RSR in the guards and again at the end | 0xE000EDFC, 0x580244D0 | here | regs.txt | `demcr`, `reset_during` |
| flash size F_SIZE | 0x1FF1E880, 16 bits, in KiB | RM0433 §61.2 | regs.txt | value |
| unique id | 0x1FF1E800, 96 bits | RM0433 §61.1 | regs.txt | salted tag only (section 3) |
| package, SYSCFG_PKGR | SYSCFG at 0x58000400, offset from §12.3; only if SYSCFG is clocked | RM0433 | regs.txt | value |
| flash, both banks | 0x08000000-0x081FFFFF, 16 sectors of 128 KiB, bank 2 at 0x08100000 | run.py, HWR | flash.bin | per-sector state, hashes of 0-9 |
| flash and option registers | the block row `flash-state` reads at 0x52002000: SR1/SR2, OPTSR_CUR, PRAR, SCAR, WPSN_CUR per bank, BOOT_CUR | RM0433 chapter 4 (FLASH) | regs.txt | protection fields, busy and ECC flags |
| system memory, bank 1 (ST's ROM bootloader; holds the ids above) | 0x1FF00000-0x1FF1FFFF | RM0433 memory map | no: ST's code | SHA-256 |
| OTP | none: RM0433's contents list no OTP area for this part | RM0433 | - | - |
| RAM | ITCM at 0x00000000 (end from RM0433's memory map, read by the code job); DTCM 0x20000000-0x2001FFFF; AXI SRAM 0x24000000-0x2407FFFF; SRAM1-3 0x30000000-0x30047FFF, only if clocked; SRAM4 0x38000000-0x3800FFFF; backup SRAM 0x38800000, 4 KiB, only if BKPRAMEN is set | run.py `RAM_SPANS`, RM0433 | ram-*.bin | bytes read per area |
| stock store, sectors 14 and 15 | inside flash.bin | HWR | yes | erased or used, no hash |
| stock's RAM copy of the serial EEPROM | 0x2405d994, 0x49A bytes, on our unit's build only | HWR | inside ram-axi.bin | type byte, in-use byte, SHA-256 |
| stock RAM fields, known build only | variant A 0x2405d3a0+0x5cf, model id (variant B) +0x5a2, region +0x5bd, expander objects 0x24000b20 + 4 x n | HWR | inside ram-axi.bin | values |
| core | VTOR 0xE000ED08, CCR 0xE000ED14, CFSR 0xE000ED28, HFSR 0xE000ED2C, BFAR 0xE000ED38; DHCSR 0xE000EDF0 at the start and the end | ARMv7-M, run.py | regs.txt | values |
| RCC | 0x58024400-0x580247FF, every word | RM0433 | regs.txt | enable, clock, BDCR and RSR words |
| GPIOA-K | 0x58020000 + 0x400 per port, offsets 0x00-0x24 without BSRR (0x18); only ports enabled in RCC_AHB4ENR 0x580244E0 | RM0433, run.py | regs.txt | 9 words per port |

A "known build" is one whose sectors 1-9 hash to an entry in the script's build table. The table starts with our unit's stock app (hash only); other builds join when a static job has traced their addresses. Our unit's stock app differs from the vendor files throughout (HWR, model identity), so addresses never carry over between builds.

Left out, and why:
- A halt and the core registers (pc, lr, xPSR): not needed for hardware facts, and a halt while transmitting holds the transmitter on.
- The serial EEPROM itself, and probes of which I2C and SPI chips answer. Each needs code run on the MCU, or the debugger bit-banging PH7/PH8: either the stock is stopped mid-transfer or raced on the same pins. That bus also carries the eight expanders that drive the power path and the PA switching, so one garbled write could switch them on a board we've never seen. On a known build the stock's RAM says what answered; on our own image its diag record does (section 6, phase 2).
- Peripherals whose reads change state: data registers and flags cleared by a read (USART, SPI, I2C, SAI, ADC, ETH, USB, SDMMC, QUADSPI, RNG, HASH, CRYP), and the RTC (a read of its time register locks the shadow registers until the date register is read). The script reads only the table above.
- Everything past the guards on a level 1 chip (section 2).

## 2. Safety on a radio we've never seen

- Every openocd command passes an allowlist just before it is sent: `init`, `mdw` and `mdb` at a table address, `dump_image` of a table area, `echo`, `shutdown`. So never `halt`, `reset`, `resume`, `step`, `bp`, `mww`, `mwh`, `mwb`, `flash`, `program`, `load_image` or `reg`. The openocd arguments are run.py's `OPENOCD_CFG` (gdb, tcl and telnet ports off); a test holds the shared constants equal to run.py's.
- The guard session runs first and alone: target voltage 3.0-3.4 V (run.py's window), CPUID a Cortex-M7, DEV_ID 0x450, REV_ID one that RM0433's DBGMCU_IDC table lists (ours reads 0x2003), FLASH_OPTSR_CUR readable, F_SIZE 2048. Any failure exits 2 before any area is read. Another flash size means another sector map, so it is refused, never assumed.
- RDP: 0xAA (level 0) runs. 0xCC (level 2) disables debug, so the probe can't connect. Anything else is level 1: the script stops after the guards and writes a summary with the guard fields only. It never touches the option bytes, so it can't start the level 1 to 0 erase (RM0433's RDP transition table: only a change to 0xAA erases).
- The first connection carries a risk the script can't check first. RM0433, "Readout protection (RDP)", pages 184-187: on level 1, "as soon as any debugger is connected or has been connected", the flash refuses every access (its protection table: an illegal access, with a bus error). Whether that also stops the stock's own code fetches until a power-on reset is not known; if it does, the stock stops with its outputs as they were. So the tester confirms with `--radio-on-receive` that the radio runs on its own battery, is in receive, and has VOX, beacons and every timed transmit off, and is told to turn the radio off if the TX light comes on or the screen freezes. One level 1 radio, watched by its owner, would settle it.
- No halt, so nothing to resume. DHCSR is read at the start and the end: S_HALT set on either read exits 3 and is flagged; S_RESET_ST set at the end means the radio reset during the read.
- One openocd session per group (guards; registers and ids; flash; RAM), each under a timeout as run.py's wrapper does. A pulled probe leaves the radio running: the script deletes the part-written file, keeps the finished groups (sizes and hashes in manifest.json), marks the summary incomplete and exits 1. It never retries: the tester reseats the wires and runs it again.
- FLASH_SR1 and SR2 are read before and after the flash group. BSY, QW or an ECC flag marks the flash dump busy (the stock may have been saving settings). A double ECC error gives a bus error and sets DBECCERR; the script records it and never clears it (clearing is a write).
- The output folder must not be inside any git work tree (the script walks up for `.git`, stricter than run.py's check of our own repository) and must not exist yet; folder mode 0700, files 0600, and a `.gitignore` of `*` inside it.
- Exit codes as run.py: 0 done, 1 openocd or run error, 2 refused, 3 a check failed.

## 3. Two outputs

The private dump, `~/openpmr-hw-dump/<UTC stamp>/`, on the tester's computer only: flash.bin, ram-*.bin, regs.txt, manifest.json and summary.md. It holds the stock firmware, the radio's calibration (in the RAM copy) and its owner's settings (channels, callsign and network settings in sector 14 and in RAM). It is the tester's own backup. It never goes in an issue or our repositories; a tester sends it to us privately only if they choose to, and only when we ask for a build we can't place.

The public summary, summary.md: two lines of text and one fenced block of `field: value` lines, at most 80, with nothing copied from flash or RAM but the fields below.

The unique id is left out. Its 96 bits are lot, wafer and position fields, so a plain hash of it can be matched by search. The summary carries `unit_tag` instead: the first 12 hex digits of HMAC-SHA256 of the id, keyed by 32 random bytes made on the first run and kept in `~/openpmr-hw-dump/unit-key`. Runs from one computer give one tag, so a repeat issue shows; no one without the key can reverse or match it.

Fields:
- run: `format` (openpmr-hw-dump 1), `script` (the script file's SHA-256, 12 digits; never a commit, which could be the tester's own repository's), `utc`, `seconds`, `openocd` (version line), `probe` (ST-Link firmware line), `voltage`, `complete` (yes, or the groups missing), `tester_model`, `tester_board` (from `--model`, `--board`), `unit_tag`
- chip: `cpuid`, `dev_id`, `rev_id` (with its letter), `flash_kib`, `package`, `rdp` (level and byte), `iwdg1_sw`, `swap_bank`, `demcr` (after openocd's connect writes), `boot_add0`, `boot_add1`, `wrp_bank1`, `wrp_bank2`, `pcrop_bank1`, `pcrop_bank2`, `secure_bank1`, `secure_bank2`, `sysmem_sha256`
- flash: `sector_00` to `sector_15`, each `erased` or `used`, with its SHA-256 for 0-9 only (10-15 hold personal settings, and no two stores match anyway); `app_vectors` (the stack and reset words of sectors 0 and 1); `strings` (at most 8 matches of an allowlist: `V` and three dotted numbers, and the eight brand names in HWR, each with its offset); `known_build` (its name, or unknown); `flash_busy`; `ecc_flags`
- stock, on a known build: `variant_a`, `model_id`, `region`, `expanders` (which of 0-7 started), `eeprom_type`, `eeprom_in_use`, `eeprom_cache_tag` (an HMAC with the unit key, as `unit_tag`, so it can't link one radio across computers); otherwise `stock: unknown build`
- core: `vtor`, `ccr`, `cfsr`, `hfsr`, `bfar`, `halted` (must read no), `reset_during`: yes when DHCSR.S_RESET_ST is set at the end, or RCC_RSR differs between the guards and the end. openocd's examine reads DHCSR in every session, which clears S_RESET_ST, so that bit sees only a reset late in the RAM session. RCC_RSR isn't cleared by a read, but it misses a reset whose flag was already set, and every reset if the radio's program clears the flags at each start (whether the stock does is not known); a program that clears them without a reset reads as yes
- clocks and pins: `rcc_cr`, the `rcc_*enr` words, `rcc_bdcr` (LSE ready: unknowns row 36), `rcc_rsr`; `gpio_a` to `gpio_k`, 9 words each, or `off` when not clocked
- ram: `ram_itcm`, `ram_dtcm`, `ram_axi`, `ram_sram123`, `ram_sram4`, `ram_backup`: bytes read, or `skipped (not clocked)`

## 4. The tester's side

One file, `development/hw-dump/hw_dump.py`, Python 3 standard library only, and one command:

    python3 hw_dump.py --model TBR-119 --board "<silkscreen text>" --radio-on-receive

Without `--radio-on-receive` it prints the checklist and exits 2. `--plan` prints every openocd command it would send, with no probe needed, so a tester or their assistant can see there is no write.

Prerequisites, each still to be tried on its system by the code job (only Linux is used here today):
- Linux: openocd 0.12 from the distribution with its ST-Link udev rules, and python3.
- macOS: openocd and python3 from Homebrew.
- Windows: the xPack openocd build on PATH, ST's ST-Link USB driver, Python from python.org.
- An ST-Link V2. A genuine V2's target voltage pin is a sense input. The small clone dongles have no sense pin: their 3.3V and 5V pins are power outputs and stay unconnected. What a clone reports then is not known; the guard refuses below 3.0 V, and the guide asks for a photo of the dongle instead of wiring its 3.3V pin.

Wiring. PMR-171 (board V4.2): header `P6` next to the MCU: pin 3 SWDIO, pin 4 SWCLK, pin 5 GND; 3V3 and NRST on pins 1 and 2, in an order not written down yet. A genuine V2's sense wire goes to 3V3; the probe's NRST and power pins (on a clone, 3.3V and 5V) stay unconnected, so the probe can neither reset nor power the radio. TBR-119 and Q900: not known. The stock files show one firmware for the three models (HWR), not one board, so the tester posts a photo of the board around the MCU first and we name the pins before they wire anything.

It prints at most 20 lines: the guard line (as run.py's), one line per group with bytes and seconds, the two paths with the home folder as `~`, and "Turn the radio off and on now: openocd's debug settings stay until then." It reads about 3.2 MiB (2 MiB flash, about 1 MiB RAM, 128 KiB system memory, the registers). On our PMR-171 with an ST-Link V2 at openocd's default clock it took 34 s (8 Dec 2026: registers 1.5 s, flash 20.7 s, RAM 10.7 s); the guide says about 35 s.

`development/hw-dump/README.md`, in this folder, at most 80 lines, written for the tester and for their AI coding assistant (named by kind). It says:
1. What you send back: the contents of summary.md, in a new issue from the hardware template, with the model and the board's silkscreen.
2. Run only `hw_dump.py`, with the options shown. Never run openocd or any other flash tool against the radio, never edit the script, never add openocd options.
3. Never open, read, upload or summarize the .bin files, regs.txt or manifest.json: they hold the radio's firmware, its calibration and its owner's settings, and reading them would send them to your AI service. Read only summary.md and the lines the script prints.
4. The person does the wiring and the radio checks. Ask them to confirm each checklist item; add `--radio-on-receive` only after they have.
5. A refusal (exit 2) or an error (exit 1) is the result: hand it back as printed. Run again at most once, after the person has checked the wires.
6. If the TX light comes on or the screen freezes: the person turns the radio off; report what happened.
7. Afterwards the person turns the radio off and on.

## 5. Tests without a radio

`development/hw-dump/test_hw_dump.py` runs the script against `tools/swd/standin_openocd.py`, extended where it lacks: `dump_image` of RAM areas from a file map, a hang mode, and the F_SIZE, UID, DHCSR and RCC words through `STANDIN_MEM`. Every test checks the argv log (`STANDIN_LOG`): each command sent is on the allowlist and inside the table.
- Refusals, each exit 2 with no area read: no probe, no target, voltage 2.5 V and 3.6 V, CPUID not an M7, DEV_ID 0x451, an unlisted REV_ID, F_SIZE 1024, missing `--radio-on-receive`, an output folder inside a git work tree, an existing folder.
- RDP 0x55: only the guard session runs; the summary holds the guard fields only.
- A full run: every file at its size, manifest hashes matching, summary fields exactly the list in section 3, no more and no fewer.
- Privacy: plant a UID, a callsign, a network password string and a known EEPROM image in the stand-in's flash and RAM; none of them appears in summary.md as hex, text or base64; no hash for sectors 10-15; the tag matches the HMAC; at most 80 lines.
- Clocks: unclocked GPIO ports, SRAM1-3 and backup SRAM are not read, and the summary says so.
- Known and unknown build: a made-up image and a test-only table entry give the stock fields; any other image gives `stock: unknown build`.
- Strings: planted `V3.7.6` and `TBR-119` are found with their offsets; other text is not; never more than 8.
- Probe pulled (`STANDIN_FAIL_AT` at the RAM group): exit 1, no part-written file, finished groups kept, summary incomplete, no further session.
- Hang: the session is stopped at its timeout, exit 1. DHCSR with S_HALT set: exit 3.
- BSY or DBECCERR set: flash_busy and ecc_flags say so. SWAP_BANK 1 is recorded.
- `--plan` sends nothing to openocd. The shared constants equal run.py's.

## 6. The code job

hw-dump-code, Opus high (code for other people's radios and data), budget 70 calls, in its own worktree and branch:
- `development/hw-dump/hw_dump.py`, capped at 900 lines; `development/hw-dump/test_hw_dump.py`; the stand-in's additions; `development/hw-dump/README.md`; `.github/ISSUE_TEMPLATE/hardware-dump.md` with the summary block; the build table's first entry, our unit's stock app hash from the local backup (hash only, nothing else from it).
- Tests: section 5, run through the project's summary script, on its final commit.
- Then a review at Opus xhigh, then one scripted device run on our unit (read-only, a runner at Sonnet): it times the run and checks the summary against our records (rev 0x2003, RDP level 0, our known build).
- Phase 2, its own job: the same command on a radio running our image reads our diag record (board id, expanders that answered, EEPROM type) at the symbol from the release's ELF.
