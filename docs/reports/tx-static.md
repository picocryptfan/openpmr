# tx-static: the stock's PTT pin and key/unkey sequence (static, 8 Dec 2026)
Brief `docs/briefs/tx-static.md`. Read from the SWD dump's app (linked at 0x08020000) with `tools/stock-ana.sh` and a listing kept outside the repository (deleted). `ts` = `0x2405d3a0`. No device, no build, no code. Fork read at `fc1e3ea8`. Commits: `4a85abd7` (this report), `5644c7d4` (`docs/hardware-unknowns.md` rows 1, 2, 3, 8, 9, 34, new 46; HWR "TX/RX sequence"). Docs only: no build or test run.

## Findings so far
- PTT = **PG10** (high for the code read; that it is the hand mic's own pin is not known until a read with it held), EXTI line 10, active low. `0x0806d1d4` reads "PTT held" as PC2 low or PG10 low. PA10 and PG10 both set up line 10 in one init routine, PA10 first (`0x0802f6cc`) then PG10 (`0x0802f830`). The HAL writes the line's port on each such call, so port G holds it. Pull-up and falling edge: from the `docs/pin-map.md` rows.
- Press: the EXTI callback `0x08095174` does nothing while `ts+0x454` is 0. Line 10 (`0x080951f8`): PTT held and `ts+0x1e1` bit 3 clear gives source `ts+0x1c` = 1, **PA9 high at once** (`0x0809529c`, before any band or TX check; V3.7.2: V3.7.7 dropped it, `0x08095d22`-`0x08095d2a`), then request `0x080460e0`; in CW, RTTY, BPSK or with `ts+0x11d` set it also starts the keyer (`0x080378ec`). No press debounce: the keying routine `0x0804781c` (called at `0x080596aa`) keys on its next pass.
- Release is polled (`0x08047902`-`0x0804796e`): PTT read released with `0x240799f5` clear sets a deadline of `ts+0x1e8` + 3 ticks, and the routine unkeys once the counter passes it; a new press cancels the deadline. The tick unit is not known. In CW, RTTY, BPSK or with `ts+0x11d` set, only `ts+0xb2` unkeys (the keyer's path).
- Paddles: PC2 (line 2, `0x08095196`) and PB8 (line 8, `0x08095230`; read by `0x0806d204`) act only in the CW-type modes above. PC2 requests TX in every key mode. PB8 requests it unless the key mode `ts+0x11a` is 2 (KEY), so PC2 is the straight-key line. Which line is dit and which is dah would come from `0x080378ec` and `0x08037a8c`, which weren't decoded.
- Other key sources share the same request: `0x08094308` (software key: sets `0x240799f5` so a release can't unkey; 8 callers), and `0x0803a26c` (CAT at `0x0803a80e` and `0x0803aaaa`, a line-state PTT at `0x0803ad5e` and `0x0803ad6e`; source 0 or 2). Which caller is the `.` carrier: not identified.

**Key-up `0x080473e8(1,x)`, in order** (high for the order read; no key when the TX-range hook `0x08046db8` returns 2; with any `ts+0x1e1` bit set, or TRAINING in CW, it keys with no RF: LEDs, frequency and codec only):
| # | Step | Image | Ours (fork) | Missing |
|---|---|---|---|---|
| 1 | Countdown `ts+0x224` = 2; DAC ch1 = 0 (writes v>>2, v>>1, v); DAC ch2 = 0 | `0x0804755c`, `0x08045578`, `0x08045582` | `RadioManagement_DisablePaBias` radio_management.c:757 (ch2 only) | ch1 (UHSDR's ch1 is speaker volume, codec.c:131) |
| 2 | TX audio source: PTT source 0 or 1 outside CW: mic (`ts+0x131` = 0, old value kept at `0x240003e1`); codec mic power (`0x08036174`) | `0x08047574`-`0x080475a2` | `Codec_PrepareTx` codec.c:405 | WM8731 register writes not checked |
| 3 | Busy-wait until `ts+0x224` = 0 (audio routines count it down, `0x080341b8`, `0x08034282`) | `0x080475ea` | none | the wait |
| 4 | Exp 5/6 source code by band check: HF 5, VHF/UHF 7 | `0x08047604`, `0x0805ccc4` | tuner glue `latch` pmr171_tuner_glue.c:88 | no TX caller |
| 5 | Unless byte `0x24033d80` is 1: PB1 high (HF) or PA9 high (VHF/UHF) | `0x08047630`, `0x0806d1a0` | `Board_EnableTXSignalPath` uhsdr_board.c:817 | a stub |
| 6 | Exp 1 bits 8-10 = 7 (source 1, mic) or 1 (source 0); none for source 2 | `0x0804761a`, `0x0806d524`, table `0x080e9f70` entry 3 | none (expander glue has no TX bits) | all |
| 7 | PB12 high, PB9 low (LEDs) | `0x080475f8`, `0x080475fe` | `Board_RedLed`/`GreenLed` radio_management.c:1298 | none |
| 8 | Frequency set, TX (`0x08046fd4(1,f,1)`: BK4819 TX, exp 7, exp 7 bit 15/exp 0 bit 2, row 18); `0x08045e78`; `0x08034cd4` | `0x08047436`, `0x08047642`, `0x0804744e` | `RadioManagement_SwitchTxRx` :1144 | not compared |
| 9 | Codec to TX (`0x080361d4(1)`) | `0x08047704` | `Codec_SwitchTxRxMode` codec.c:446 | not compared |
| 10 | Unless `0x24033d80` is 1: DAC ch1 = 4 x (`ts+0x27` + trim) up to 250 on VHF/UHF; DAC ch2 = from a calibration byte, VHF/UHF; HF branches not read to the end | `0x08045590`, `0x08045f54` | `Board_SetPaBiasValue` uhsdr_board.c:740 (ch2, 8-bit) | ch1; the stock's values |
| 11 | `ts+0x224` = max(15 x `ts+0x21d`, 60 or 0), `ts+0x28` = 60 or 0; state `ts+0xaf` = 1 | `0x08047714`-`0x08047768` | `ts.txrx_mode` | the delays' use |

Unkey `0x080473e8(0,0)`: step 1; RX frequency set; `0x08034cd4(mode,0)`; wait `ts+0x224`; DACs 0 again; unless `0x24033d80` is 1, PB1 low, then `0x0806d174`: PA9 low, exp 2 bits 3 and 4 low; exp 5/6 codes 6 then 4 (`0x0805ccc4(2)`); audio source restored; PB12 low, PB9 high; codec RX (`0x080361d4(0)`); `ts+0xaf` = 0. Exp 1 bits 8-10 aren't written back. SWR trip (`0x080469ee`): DACs 0, `0x0806d1a0(0)`, latch `0x24016ffd` = 1, redraw `0x080516c4`; the radio stays in TX. TOT (`0x080578f4`): `0x08094370` clears the request and sets `ts+0xb2`, and the next pass unkeys.

## For the sitting (stock running): read list
Receive, before our first key-up: SYSCFG EXTICR1 `0x58000408` and EXTICR3 `0x58000410` (line 2 = C, 8 = B, 10 = G?); EXTI RTSR1 `0x58000000`, FTSR1 `0x58000004`, CPU IMR1 `0x58000080` (bits 2, 8, 10); `ts+0x1e8` (`0x2405d588`) twice, 10 s apart (tick unit); `0x24033d80`; GPIOA/B ODR `0x58020014`/`0x58020414`; DAC `0x40007410`, `0x4000741c`, `0x4000742c`, `0x40007430`; expander caches `0x24000b20`-`0x24000b3f`. PTT pin, with the core halted: GPIOG/GPIOC/GPIOB IDR `0x58021810`/`0x58020810`/`0x58020410`, PTT up, then held. The press stays pending (CPU PR1 `0x58000088` bit 10), and it keys on resume unless cleared: the owner's call.
Keyed (the owner there, before our first key-up): HF SSB and 2 m FM, the ODRs, DACs, caches, `ts+0x1c`/`+0xaf`/`+0x131`/`+0x224` (`0x2405d3bc`, `0x2405d44f`, `0x2405d4d1`, `0x2405d5c4`); then the same after unkey. Also, does a refused press leave PA9 high (GPIOA ODR bit 9)? Can wait: FM from 17 MHz, the tuner's tune carrier, the SWR-trip state.

## Jobs
1. `ptt-pin` (Opus high): PG10 EXTI falling with pull-up, PC2/PB8 paddles, in the model table; route to `Pmr171Ptt_Press`; poll the release with the stock's 3-tick hold; host tests. Can start now; the EXTICR3 read confirms it.
2. `tx-switch` (Opus high, after the keyed reads): steps 1-11 and the unkey in `Board_EnableTXSignalPath` and its glue, keyed by model.
3. Sitting runner (Sonnet): the list above as one runner script, one evidence file per row.
