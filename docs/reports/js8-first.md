# js8-first: free text keeps its first word

Brief `docs/briefs/js8-first.md`. Branch `js8-first`.

- JS8Call's rule (`firmware/third_party/js8call/varicode.cpp`): `Varicode::buildMessageFrames` sends a directed frame only when `Varicode::packDirectedMessage` packs one; that needs `directed_re` to find a command after the first word and `Varicode::isValidCallsign(to)` (basecalls, else `base_callsign_pattern` with length > 2 and a letter-digit pair, else `compound_callsign_pattern` and `isValidCompoundCallsign`: at most 9 characters less slashes; a slash form whose part before it isn't a basecall, or `@` group, or length > 2 with a letter-digit pair), and `to != mycall`.
- Oracle `firmware/test/js8_directed.py` runs those patterns in Python: 6 of the 332 corpus lines are directed (14, 150, 151, 152, 241, 242).
- Tests: `test_first_word` in `firmware/test/test_js8.c` (`build/test_js8 --first` runs it alone).

Next: show the tests failing on the test commit, then the fix in `js8_build`.
