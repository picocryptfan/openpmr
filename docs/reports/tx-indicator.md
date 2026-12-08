# tx-indicator: the TX mark and why a key-up is refused (8 Dec 2026)

Branch `tx-indicator` in both repositories (main and fork). No device, no key-up; `Board_EnableTXSignalPath` and the PTT pin untouched.

- Reasons table `firmware/txrefuse` (main 16c5cc36): every TX policy, TX protection and other refusal has a text ("TX lock is on", "TX off: outside your TX range", ...) and a PTT_STATE code (1-16 policy as before, 33-44 protection, 48-53 the rest). `test_txrefuse` new (failed before: no module), pass.
- Fork e2871df8: `Pmr171TxRefuse_Note` at every refusal: FM broadcast open (`RadioManagement_FmRefuse`, so PTT, CAT, link and tune), the RX-only image, an interrupt key-up, frequency not tunable, TX disabled or TX lock (`HandlePttOnOff`'s silent drop too), the TX policy and protection at `SwitchTxRx`, Hop, Crypt, the keyed recheck. The main loop's tick shows the text (`UiDriver_ShowTxProtect`) and calls `Pmr171Oproto_TxRefusedAll`: a keyed link released as before, links past HELLO told PTT_STATE off, reason 1, with the code. The same reason within 1 s isn't shown or told again.
- Protection reasons, Hop and Crypt: links get the code; the screen keeps the text those parts already show, so it isn't shown twice.
- Main view: a red "TX" first in the strip while `ts.txrx_mode` is TX, gone in RX; redrawn at the RX/TX change (`Pmr171MainView_MeterMode`). Panelsim scenes `rxmark` and `txmark` (main 9651c582; linked in 0823dc2d): box manifest (`some`/`only` red on the strip in TX, `none` red in RX).
- Web app (main e3d632be): `TX_CHECKS_MORE` texts for codes 16, 33-44, 48-53; `TX_CHECKS` kept at 16 entries (its test pins that). Protocol §5 line documents the codes (1644a899).

## Checks
- `firmware-pmr171` on fork e2871df8 / main 16c5cc36: rc 0, warnings 36, layout ok, legacy ok, pins ok; "bank 1 821144 B used, 96360 B free; sectors 8-9 233238 B". ELF `build/flash/tx-indicator-e2871df8.elf`.
- `node --test web/test/`: 264 of 264 pass (tree as committed in the web commit).

- `firmware-pmr171-rx` on the same commits: rc 0, warnings 36, layout ok, legacy ok, pins ok; "bank 1 760524 B used, 156980 B free; sectors 8-9 211638 B".
- `test_txrefuse`: ok (run directly, not through `capped.sh`). Panelsim on 0823dc2d: still running at the call budget (pids 3546220 3546224 3546225, log `$CLAUDE_JOB_DIR/tmp/txi-logs/ps2.log`); its first run on 9651c582 failed to link (txrefuse.c missing, fixed in 0823dc2d). `rxmark`/`txmark` not yet seen to pass.

## Not done / next
- No host test per refusal path in `radio_management.c` (not host-buildable); the table test and the panelsim scenes cover the parts that are. "TX switching not in this build" (ptt-trace plan B) not added: brief item 3 leaves switching alone.
- `docs/coverage.md` and README not touched (brief).
- Next: read `ps2.log` for `rxmark` and `txmark` and the summary; then the coordinator's `make check test` and full panelsim.
