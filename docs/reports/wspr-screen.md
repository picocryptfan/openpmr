# wspr-screen: the WSPR decode list on the radio, in the mockup and in panelsim

Brief `docs/briefs/wspr-screen.md`, branch `wspr-screen` here (from 2cae591) and in the fork (from e73b3a21). Items 1 to 3 done, item 4 not started (calls).

1. **Mockup** (8cbe150, cf8c3a4): a `wspr` view beside `ft8`: the strip (WSPR, the dial to the Hz, RX, the clock), the two-minute slot's bar, the list newest first, older slots dimmed, ▲▼ and the knob scroll, the status line `next 1:54   decode 3.2 s   12 heard`. A WSPR row after FT8 in the Modes list with its panel (▶, "none of its own yet"); JS8 moved to index 10 (mode mask 0x7FF, `tools/mockup-shot.js` js8 scenes mode 10).
2. **Radio** (fork 10eb69b9, 344ea64a): `pmr171_wspr_ui.c` draws it when `pmr171_ft8_mode` is 7, hooked into the modes glue the way JS8's screen is. It keeps the last 48 decodes over slots: each new `Pmr171Wspr_Decodes` generation goes on top, its UTC the slot whose audio just ended (the even minute at or before now - 111.6 s). A/B and ◀▶ say WSPR has no slots to pick and lists newest first. The status line waits out a key's message.
3. **Panelsim** scenes `wspr` (one slot, 6 decodes) and `wsprfull` (two slots, 12 decodes, ▼ three times): stubs in `scene.c`.

Columns as built: UTC, dB, dt, Hz, drift, call, grid, dBm. Frequency shortened to the audio Hz (1400 to 1600), as FT8's list does; drift kept. The call gets 6 characters at the 14 px font; a longer one (compound, `<hash>`) ends in "…". A type 3's six-character grid shows its first four. To give the call 9 characters, drop drift (the owner's call).

Picture comparison, `wsprfull` against `mockup_wsprfull`, by eye: same rows, columns, colours and wording. Differences: the mockup's strip shows a clock (17:04), panelsim's none (its clock is unset, as in its other scenes); the countdown differs (the mockup runs on the browser's time); the panel's font is a little narrower, so columns sit a few px left. No text position or wording fix needed. `wspr` not compared by eye (calls).

Checks on main cf8c3a4 with fork 344ea64a (panelsim `check.py`, ARM build `firmware-pmr171-rx`, `check-pmr171-layout.sh`, `make -s -C firmware check test`; the run's summary as printed): lock-ok;panelsim rc=0;panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 32/32 scenes pass;. The first panelsim run (on 8cbe150/10eb69b9) had 30/32 scenes: `wspr` a cut call, `wsprfull` the status line covered by its own redraw; both fixed in 344ea64a/cf8c3a4. Coordinator, 21:31 UTC: the run ended 21:30 UTC: ARM build rc=0, 0 errors, 37 warnings (as before); `make check test` rc=0; the run's layout step was called without an ELF, so the coordinator ran it on `build/uhsdr/fw-i40h7-pmr171-rx.elf`: layout ok, bank 1 807 644 B used, 109 860 B free.

Not done: item 4 (covers-4's leftover: main, linked and FT8 pictures against the mockup's).

Next: item 4; the radio's Modes row and dial for WSPR (wspr-glue-2); a host-tested row formatter in `firmware/uimodes/` if the list grows logic (now all in the fork file); the owner's choice on drift against call width.
