# glue-fix report (3 Dec 2026)

Fixes for the nine findings of `docs/reports/glue-review.md`. Fork paths are under `uhsdr/mchf-eclipse/drivers/`. Branch `glue-fix` in both repositories, the fork pushed first.

## Findings
1. **No retune in TX** (fork 21548040). `Pmr171Hop_Tick1ms` returns while `ts.txrx_mode` isn't RX, clears `run.have` (so the first receive tick retunes) and ends its own mute. `Pmr171Hop_Changed` with Hop on in TX starts nothing and sets `pend_rx`; `Pmr171Hop_Poll` (main loop) starts Hop once back in receive. `stop()` never writes the PLL in TX. No host build of the hop glue: the device run checks it (Hop on while keyed into a dummy load, `pmr171_hop_diag.retunes` stays put until unkey).

## Next
- Item 2 (finding 2, Crypt refusals).
