# ptt-trace: why test.8 doesn't transmit on the mic PTT, and why SWD drops when PTT is pressed

Agent: pmr171-dev, Opus high (TX path). Call budget 45, hard: 35 for the trace, 10 for the report. Static only: no device, no `openocd`, no USB serial port, no key-up, no code changes (findings and the fix plan only). Never guess (a hard rule since 8 Dec 2026): each cause is "shown by" a file:line or a test, or it's "not known" with what would settle it. Past about 150k tokens of context: commit, push the report as it stands, stop.

## What was seen (8 Dec 2026, the owner at the radio, test.8: main 560f1bde, fork 811c603f, `~/Work/rc/1.0-beta1-test.8/fw.1.elf`)

- T0 saved: TX lock off, TX range "filters", TX power the lowest step (the link reports 2.0 W), tune power lowest, TX timer 40-60 s.
- About 14:05 UTC: mic PTT, no forward power on the owner's meter and nothing on the screen: no message, no meter, nothing that says TX or why not. The ST-Link couldn't connect from 14:07 (target voltage 3.19 V present; init mode failed), through a power cycle; it came back at 14:24 after the owner reseated the P6 wires.
- 14:26 UTC, FM on 7.167 MHz, mic PTT: SWD poll of `meters.lto_priv.0` and `swrm` over 240 s: no forward power, supply 13.12-13.33 V; 272 SWD read errors 14:26:19-14:26:22 and 3 at 14:26:35, reads fine after; CAT (`rigctl -m 40001`) PTT read 0 throughout. From 14:30 SWD init fails again.
- 14:31-14:35 UTC, a listen-only link client (HELLO 1.3; the radio answered link 1.5, model 6): no PTT_STATE push and no STATE change in the window (whether the owner keyed in it is being asked).
- A tester reports TX worked from the Windows app over FT8 (build not known).
- Diag at 14:24 UTC: problems none, settings loaded from our store, model setting 6, model used 6.

## What to find, from test.8's sources (`git -C uhsdr show 811c603f:<path>`, main at 560f1bde)

1. The mic PTT's path: which pin(s) the PMR-171 build reads as PTT (the docs list PC2, PB8, PA10/PG10 as candidates), how a press reaches `RadioManagement_Request_TxOn`, every check on the way (TX lock, TX range, model answer, calibration, the PMR-171 block in `RadioManagement_SwitchTxRx`, mode rules for FM and CW, the TX timer, the meters' unknown-reading refusal), and which of them refuses without a message on screen. Name the most likely reason the owner's presses did nothing, and what read would prove it (a symbol and its address in test.8's ELF for the coordinator's SWD read, or a link message).
2. The `.` carrier key and the link's PTT (the FT8 path the tester used): where they join the same path and where they differ from the mic PTT.
3. SWD dropping while PTT is held: anything in the PTT or TX path that touches PA13/PA14, the debug registers (DBGMCU), low-power modes, the clock tree, or that holds the bus long enough to stall the AP; or nothing (then say the wiring is the likelier cause and why).
4. Every TX refusal that shows nothing on screen: list them; the fix plan is a clear TX indicator and a message for each refusal (the owner: "Nothing visual is telling me I am transmitting or not").

Report `docs/reports/ptt-trace.md`, at most 30 lines: each finding with file:line, the likeliest cause, the reads that would prove it, and the fix plan (jobs, model). Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/pt-*`. Commit and push the report. Hand back at most 5 lines. Written 8 Dec 2026 by the coordinator.
