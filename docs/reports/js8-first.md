# js8-first: free text keeps its first word

Brief `docs/briefs/js8-first.md`. Branch `js8-first`.

- JS8Call's rule (`firmware/third_party/js8call/varicode.cpp`): `Varicode::buildMessageFrames` sends a directed frame only when `Varicode::packDirectedMessage` packs one; that needs `directed_re` to find a command after the first word and `Varicode::isValidCallsign(to)` (basecalls, else `base_callsign_pattern` with length > 2 and a letter-digit pair, else `compound_callsign_pattern` and `isValidCompoundCallsign`: at most 9 characters less slashes; a slash form whose part before it isn't a basecall, or `@` group, or length > 2 with a letter-digit pair), and `to != mycall`.
- Oracle `firmware/test/js8_directed.py` runs those patterns in Python: 6 of the 332 corpus lines are directed (14, 150, 151, 152, 241, 242).
- Tests: `test_first_word` in `firmware/test/test_js8.c` (`build/test_js8 --first` runs it alone).

- Before the fix (c8d1c755, `test_js8 --first`): 5 of 17 checks failed: "GOOD MORNING DAVE", "K9 UNIT HERE", "599 HERE" and "@@AB HELLO" went out directed, and the corpus sent 319 lines directed (JS8Call: 6), 313 otherwise than JS8Call. The 8 directed cases and 3 of the free-text ones (no command, own call, too long) passed before too: they guard the other way.
- Fix 0c20eb8d: `js8_call_valid()` in `firmware/js8/js8_msg.c` mirrors `isValidCallsign`; `js8_build` reads the "to" as `directed_re` does (`@` only first) and directs only when it is valid. Checked against the Python oracle on 170,777 random and basecall-based tokens: 0 differ.
- JS8Call itself directs "MP3 FILES" and "AND/OR THIS" (a letter-digit pair, a slash), so the radio does too; tested as directed.
- `test_js8_words` sends through its own `build_data` (all free text, as `tools/js8/js8_words.py` does), not `js8_build`: its pins moved by 0; its comment now says so. Pinning `js8_build`'s sending instead would move the radio figures and part ways with the Python tool: the coordinator's call.
- Not covered: JS8Call sends lines starting "CQ" or "HB" as heartbeat frames (`packHeartbeatMessage`, checked before the directed one); `js8_build` sends them as free text, before and after this fix.
- After the fix (0c20eb8d): test_js8 418 checks 0 failed, test_js8run 88/0, test_js8_words OK (953 frames 53461 bits, unchanged).
- `tools/build-uhsdr.sh firmware-pmr171` on 0c20eb8d: rc=2, warnings 25, errors 39, all in the fork's glue (`pmr171_hop_glue.c`: `UA_HS_SYNCED` and like undeclared; `pmr171_scope_glue.c` doesn't compile). This worktree's `uhsdr/` is at 40e15d1b (a local merge of scope-draw, not origin/pmr171 fbcfbe0b), and nothing under `firmware/` at e38bcaf3 defines `UA_HS_*`: a fork and main out of step, not this change. Layout and bank 1 free not known (no image).
- `make -C firmware check test`: not run, the call budget ran out in the build's 10-minute CPU queue.

Next: put `uhsdr/` at the fork commit that pairs with main e38bcaf3 (or merge this branch onto the main that pairs with 40e15d1b), then run the firmware build and `make -s -C firmware check test` on 0c20eb8d's code.
