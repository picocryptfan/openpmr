# glue-fix report (3 Dec 2026)

Fixes for the nine findings of `docs/reports/glue-review.md`. Fork paths are under `uhsdr/mchf-eclipse/drivers/`. Branch `glue-fix` in both repositories, the fork pushed first.

## Findings
1. **No retune in TX** (fork 21548040). `Pmr171Hop_Tick1ms` returns while `ts.txrx_mode` isn't RX, clears `run.have` (so the first receive tick retunes) and ends its own mute. `Pmr171Hop_Changed` with Hop on in TX starts nothing and sets `pend_rx`; `Pmr171Hop_Poll` (main loop) starts Hop once back in receive. `stop()` never writes the PLL in TX. No host build of the hop glue: the device run checks it (Hop on while keyed into a dummy load, `pmr171_hop_diag.retunes` stays put until unkey).
2. **Crypt on, clear senders refused** (fork 6f25e07d, main below). `Pmr171Crypt_ClearRefuse(why)` (`pmr171/pmr171_crypt_clear.h`): 0 with Crypt off, so nothing differs; with Crypt on it puts the reason in place of the strip's lock for 3 s and counts it. Refused: JS8_SEND's MSG, HB and CQ and every JS8 key-up, automatic replies too ("Crypt: JS8 not sealed"); FT8_SEND free text ("Crypt: text not sealed"), the app hears ERROR 9 (OPE_TX_REFUSED); in `RadioManagement_SwitchTxRx`, after the Hop refusal, any DIGI key-up (FreeDV "Crypt: voice not sealed", PSK and RTTY "Crypt: PSK/RTTY not sealed"): PTT dropped, CAT PTT dropped, the app's key-up refused as the Hop one. FT8 CQ and answers (call, grid, report) still go. APRS beacons, KISS and link frames are sealed already. No CW text sender in the glue; UHSDR's own CW macro keyer isn't covered (Next). `test_send_glue` 53 checks (7 new in `test_crypt`, incl. Crypt set on between the send and its slot), `test_send_glue_rx` 7, 0 failed.

## Next
- Item 3 (findings 3 and 4).
- UHSDR's CW macro keyer with Crypt on: refuse or leave as operator keying (owner's call).
