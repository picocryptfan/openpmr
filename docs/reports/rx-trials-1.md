# rx-trials-1: the decoders on air, receive only

Brief: `docs/briefs/rx-trials-1.md`. Radio on store-16's build, link `/dev/ttyACM0` (free by `fuser`), 10 Dec 2026 00:38-00:41 UTC. No key-up, no SWD, no flash write. **Blocked: the decoder rows need control, and control needs a person at the radio.**

## The blocker
CONTROL (want 1) got ACCESS 1, reason 0: "waiting for the operator" (log `menu-20261210T003801Z.jsonl`). `firmware/opctl/opctl.c` `control()` (lines 90-114) has one path to control: the prompt on the radio, answered there, 60 s (`OPCTL_PROMPT_MS`); protocol §2.3 says the same. STATE_SET, FT8_CTL, JS8_CTL and SET_VALUE all need control, so no row could tune or turn a decoder on. The brief said the job needs nothing from the owner; the code says it needs one accept on the radio. The prompt cleared with the next HELLO (`reset()`, opctl.c 27-33), and times out at 60 s anyway.

## The runner (`411d3b9c`)
`tools/rx-trial.py`: tunes (STATE_SET RX Hz, mode, filter only), turns one decoder on, sends FT8_CLOCK from the PC's UTC (NTP synced) for FT8, FT4 and JS8 and every 60 s, collects pushes, undoes each step, BYE. `--listen` runs without control (reads and streams only). `batch --rows FILE` runs every row in one session, so the owner accepts once: it waits 62 s for the accept, with a PING every 1.5 s. Every outgoing frame is checked on its bytes (`check_out`): HELLO, BYE, PING, PONG, CONTROL, STATE_GET, STATE_SET (no TX Hz, no power), SUBSCRIBE (no audio), MENU_READ, SET_GET, SET_DESC, SET_VALUE (only CW decoder, Digital on Mode or DECODER), FT8_CTL (0-2), FT8_CLOCK, JS8_CTL, JS8_TABLE. Raw logs stay in the job's scratch; summaries hold counts, SNR and frame types only.
Host tests `pmr171/tests/test_rx_trial.py`: 48 passed on `411d3b9c` (26 refused frames: PTT on and off, FT8_SEND, JS8_SEND, TEXT_SEND, PACKET, KEY, SET_STEP, AUDIO, stock CAT 0x07 and tune, TX Hz and power, others; the link writes nothing refused; no callsign or grid in a summary). Whole `pmr171/tests`: 120 passed.
Rows for the owner's session: `tools/rx-trial-rows.txt`, 9 rows, 2085 s of radio time.

## Rows run (listen-only)
| Row | Result | Evidence |
|---|---|---|
| Menu read | worked | 281 items in parts (MENU_END), 0 errors, host and radio drop counts 0 |
| GPS state | worked | GPS frame: fix 1, flags 0x3F, 9 satellites; FT8_STATE clock 3 (GPS) |
| Link and state, 20 s | worked | 128 frames, 0 garbage, radio drops 0/0/0/0; RX 3.503 MHz LSB, TX lock flag set; S-meter -88.7 to -86.5 dBm |
| FT8 40 m and 80 m, FT4, JS8, CW, RTTY, PSK31, APRS, NavTex | not run | control not given (above) |

## Findings
1. Control needs the person at the radio, once per connection (above). Confidence high: code and protocol agree, and the radio answered ACCESS 1.
2. No client way to choose the RTTY, PSK, APRS or NavTex decoder. The protocol (PACKET row) says "while DECODER is APRS", but the settings a client reads (MENU_READ, 281 items) have no DECODER row: settings-move-7 took `CONFIG_PMR171_DECODER` out of UHSDR's menu (`firmware/test/test_menuwalk.c` 172), and panelsim (`sim_main.c` 707) ties the decoder to the mode's home screen. `development/hidden-settings.md` doesn't list it. Confidence medium: whether the table should carry it, or the mode picks it from a client's STATE_SET, is not known until a row runs with control.
3. CW decoder, Digital on Mode and GPS are on (SET_GET 1 each).

## Next
The owner at the radio, any time: `cd ~/Work/pmr171-wt/rx-trials-1 && export CLAUDE_JOB_DIR=<a job folder> && python3 tools/rx-trial.py menu && python3 tools/rx-trial.py batch --rows tools/rx-trial-rows.txt`, then accept "Allow rx-trial on USB" within 60 s; about 36 minutes, receive only. Then a job writes the rows table from `summary.txt`. The RTTY offset in the rows file is not known (0); read it from the fork's RTTY code first.

## rx-trials-2
Brief: `docs/briefs/rx-trials-2.md`. No control, no key-up, no flash write; the one SWD write is `pmr171_ft8_mode`.

**CAT path** (`74107b67`, `1a67e95c`, `70921cc0`, rows `tools/rx-trial-rows-cat.txt`): `--cat` never sends CONTROL. Found on the radio: CAT frames sent inside an open-protocol session are dropped (STATE unchanged, no echo), since once a HELLO claims the USB port every packet is the open protocol's until DTR falls (fork `pmr171_oproto_glue.c` `Pmr171Oproto_UsbReceive`). So each CAT step gets a port session of its own (no HELLO, closed so DTR falls) between listen-only sessions. The allowlist adds, on a `--cat` link only, CAT 0x09 (VFO A inside a Region 2 ham band, VFO B 0: left alone) and 0x0A (VFO A's mode, VFO B 0xFF: left alone); 0x07, 0x00 (keys TX) and every other command 0x00-0x6F refused, and a bad CRC (`test_cat_allowlist_only_freq_and_mode`, `test_send_cat_writes_nothing_refused`). `tools/swd/run.py ft8-mode ELF [--value 0-8 --write]`: one byte at the ELF's `pmr171_ft8_mode`, read, write, 500 ms, read; `check_ops` refuses any other address, a word write, a second write, flash (`test_ft8_mode_writes_only_its_byte`). Checked live: CAT tuned 3.503 MHz LSB to 7.074 MHz USB and back; `pmr171_ft8_mode` read 0 (FT8_STATE mode 0, clock 3 GPS).

Next: the rows batch, then the table.
