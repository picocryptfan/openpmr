# bt-fw: our firmware runs the Bluetooth module as the stock does, plus MUSIC that lets the phone go

Agent: pmr171-dev, Opus high (code that runs on the radio, and a TX path). Call budget 45, hard: about 8 for reading, 25 for code and tests, 5 for builds, the last 7 for docs and the report. Written 30 Nov 2026 by the coordinator. Building lane, both repositories. Config ids 492-495 are yours; take only what you need, from 492.

## Why

The owner wants no lost Bluetooth function (30 Nov 2026), and found two things on the stock:
- "music is just a bt speaker": MUSIC is an A2DP speaker for the phone.
- Closing MUSIC stops the music on the radio, "but my phone thought it was still connected and thought it was playing there still".

`docs/reports/bt-modes.md` has the stock's set-up for both module families, the list for our firmware (§ list items 1-6) and the device checks of 30 Nov 2026. Check 4 found MUSIC's switch: `S`+0x64 bit 6, plus four expander bits in the upper half of the words at `0x24000B20` and `0x24000B28`.

## Read only

- `docs/reports/bt-modes.md` (all of it, 55 lines) and `docs/reports/uart-trace.md` § Bluetooth.
- `docs/protocol.md` § links (the SPP row) and the settings list.
- `firmware/expander/` (which expander and pin each RAM word's upper half is) and the per-model tables `firmware/` keeps; the fork's `drivers/pmr171/pmr171_uart_glue.c`.
- The stock analysis at `~/Work/pmr171-ana-save-trigger` (its listing), only to find MUSIC's close path and any pause or disconnect command it sends.

## What to do

1. **Boot probe** (list item 1), in `firmware/` with host tests on a fake UART:
   - USART1 at 115200: `AT+QV` for family A, then `AT+BAUD` for family B, then the `BAUD8` recovery at 9600, 3 tries each, then "not detected".
   - The family goes in a byte of our own, readable over our protocol as a read-only setting.
   - The names come from the per-model table, keyed by model id and board variant.
   - No step blocks the main loop: a state machine with timeouts.
2. **Each family's set-up** (list item 2), with host tests of the exact command order. Volume and mic level become settings, each written with the family's own command. Family A has no `AT+VOLUME`: use `AT+CA`, with its 0-30 range mapped.
3. **Serial entry** (list item 3): our protocol and A5 CAT share USART1, split by sync byte, as `docs/protocol.md` § Byte streams says. Host tests with both kinds interleaved.
4. **Bluetooth mic PTT** (list item 4): the `04 00 00`/`04 00 01` frames go through `txp_check` like every key-up. It unkeys when the link drops or when no release comes within the TOT. Host tests for both, and a test that a refused check never keys.
5. **MUSIC route** (list item 5, from check 4):
   - The Bluetooth audio route goes in the per-model table: the four expander bits and `S`+0x64's meaning, off at boot.
   - Opening MUSIC switches it in. Closing it switches it out and sends the family's pause or disconnect command, so the phone stops. If neither family's command is known from the stock's code, use the public command name for the module class and mark it a guess in the report.
   - Host tests for open, close, and close with no module.
6. **Wiring in the fork:** the glue calls the state machine from the main loop, never from an interrupt beyond the UART's receive buffer. No TX-side pin changes. The pin check stays as it is, or the report says why.
7. **Report** `docs/reports/bt-fw.md`, at most 50 lines: what each part does, the commands per family with their source (stock address or guess), the config ids used, what's untested until a device run, and the commits.

## Leave alone

- No device calls.
- No PIN command: that waits on the family (list item 6).
- No change to `rx-boot`'s files (`-DPMR171_RX_ONLY`, the boot stages, the flash rows). If you need one, say so in the report instead.

## Checks

On the final commits:
- `make -C firmware check test`
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warning counts stay as they are, or the report says why.

## Done when

Branch `bt-fw` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/bt-fw` from `origin/master`, and the fork's at `~/Work/pmr171-wt/bt-fw/uhsdr` from `origin/pmr171`. Hand back at most 10 lines.
