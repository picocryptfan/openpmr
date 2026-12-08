# tx-indicator: the TX mark and why a key-up is refused (8 Dec 2026)

Branch `tx-indicator` in both repositories. No device, no key-up.

## Done
- `firmware/txrefuse/`: one table of refusal reasons, texts and PTT_STATE codes (TX policy 1-16 as now, TX protection 32 + its reason, the rest from 48). `test_txrefuse` (new; failed before: no module).

## Next
- Fork glue: note each refusal, show it, push PTT_STATE to links; main view TX mark; panelsim scenes; builds.
