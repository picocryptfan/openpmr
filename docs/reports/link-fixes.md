# link-fixes: the Bluetooth mic PTT needs the owner's accept and ends with the link; link steps keep to the pass's cap

Written 30 Nov 2026 (Opus, building lane). Base: here `origin/link-review` (`9cffccc`), fork `origin/settings-fixes` (`cd4da284`). No device calls. Brief: `docs/briefs/link-fixes.md`.

## Items
- **A, the mic PTT's accept** (btmod, in progress). The first `04 00 00` after each connection asks the owner (RIGHT allows, LEFT refuses, 300 ms guard, a held key answers nothing, 60 s unanswered refuses, 10 s refusal window) and keys nothing; allowing keys nothing either, the mic's next press keys. A CONNECT line, a refusal or a drop asks again. `PMR171_RX_ONLY`: no prompt, no key-up.
- **B, E** (btmod): unkey on the DISCONNECT line, a new CONNECT, the glue's line errors, `bt_mic_drop` (our port's 5 s silence close); a key-up not seen in TX in 500 ms, or TX ending, clears the mic PTT.

## Next
Glue wiring (prompt, keys, 5 s close), then C (SET_STEP over passes), D, builds.
