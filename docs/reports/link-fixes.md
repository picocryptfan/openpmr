# link-fixes: the Bluetooth mic PTT needs the owner's accept and ends with the link; link steps keep to the pass's cap

Written 30 Nov 2026 (Opus, building lane). Base: here `origin/link-review` (`9cffccc`), fork `origin/settings-fixes` (`cd4da284`). No device calls. Commits: here `0f0413f` (btmod), `6c52490` (menuwalk, opctl); fork `2ff284f2` (glue). Each new host test below fails on the base code: the asserted behaviour did not exist there (reasoned, not run against the base).

## Items
- **A, the mic PTT's accept** (`btmod.c` `mic_frame`, `bt_mic_*`; glue `panel_poll`, `Pmr171Oproto_Key`). The first `04 00 00` after each connection raises the prompt "Allow the Bluetooth mic to transmit?" and keys nothing. RIGHT allows, LEFT refuses, with the control prompt's rules: 300 ms guard after the drawing, a held key answers nothing, 60 s unanswered refuses, presses dropped for 10 s after a refusal. Allowing keys nothing: the mic's next press keys. A CONNECT line, a refusal or any drop asks again. A port's own CONTROL prompt shows first. `PMR171_RX_ONLY`: no prompt, no key-up. Tests (`test_btmod`, new `test_btmod_rx`): first press asks and keys nothing; guard, hold, allow, press keys; reset on reconnect; refusal window; prompt timeout; receive-only refuses even when allowed.
- **Telling the mic from a phone (device check):** capture USART1 while the real mic keys, then while a phone sends `04 00 00` over SPP. Look for a status line the module prints before the mic's frames (a profile or channel name, a different CONNECT text such as HFP or HID against SPP), or a different first byte. If the module marks the mic's channel, the prompt can be skipped for it.
- **B, the mic PTT ends with the link:** unkeys on the DISCONNECT line, a new CONNECT (a new sender), the glue's line errors, and our Bluetooth port's 5 s silence close (`bt_pass` calls `Pmr171Bt_MicDrop`). Each of these also needs the accept again. The TOT stays the backstop (test kept). Module reset or loss: no sign of its own is known, so no code for it. A reset seen as line errors is covered; a quiet reset is not, so the device row below needs the module's power-on text. `docs/pin-map.md` has no link or state pin for the module (only PB6 and PB7, USART1), so no pin check. Tests: one per sign in `test_btmod`.
- **C, SET_STEP keeps to the cap** (`mw_step_start`; menu glue `Pmr171Menu_Step` now runs through `Pmr171Menu_SetMore`; oproto glue holds it as a set in progress with its own reply type). Each step counts against the pass's cap: 250 in RX, 16 during TX; the rest carries over to the next pass, as SET_VALUE's does. Test `test_menuwalk` `test_steps`: 8 frames of ±127 during TX, at most 16 steps a pass, a single frame takes 8 passes, one SWR tick per pass, every step run.
- **D, a take-back cancels a set in progress:** `pass_begin` cancels a SET_VALUE or SET_STEP whose port no longer holds control (`opctl_in_control`) and replies ERROR 4 (listen-only). Test: `test_opctl`, in control before the radio's PTT take-back and not after.
- **E, a refused key-up clears the BT PTT state:** btmod reads `in_tx` (a new op): a key-up not seen in TX within 500 ms, or TX ending after it was seen (a protection trip), unkeys and clears `Pmr171Bt_PttActive`. Tests in `test_btmod`.

## Defaults I chose
Allowing doesn't key while the mic button is held; only the next press keys. The refusal window is 10 s and stays across a reconnect. The 5 s close drops the accept as well. The mic prompt reuses the control prompt's spot on the screen and its keys.

## Checks (here `6c52490`, fork `2ff284f2`)
`make -C firmware check test` passed (exit 0); `make -C firmware hamlib`: 33 of 33 (6 answers differ from the radio, as before); web 31 of 31. `firmware-pmr171`: rc 0, warnings 37, layout, EEPROM, pins and flash guard (59 of 59) ok. `firmware-pmr171-rx`: the same. `firmware-pmr171-negtest`: rc 0, warnings 37.

## Device rows (link-review § Next)
1. With a phone paired and no control, send SPP `04 00 00`: the prompt shows and nothing keys; LEFT refuses; a second press within 10 s does nothing.
2. Allow, key with the mic (owner at the radio), then drop the pairing: TX ends at once. Repeat with the phone app's session going silent for 5 s.
3. A SET_STEP flood of 127-step frames during TX on a non-TX item: time each pass and the SWR trip's reaction.
4. The capture in A, and the module's power-on text for a quiet reset.

## Docs out of date
`docs/protocol.md` (the mic PTT's accept, SET_STEP as a pending set), `docs/reports/link-review.md` A to E now fixed.

## Next
Coordinator: merge both `link-fixes` branches; device rows 1 to 4 with the owner.
