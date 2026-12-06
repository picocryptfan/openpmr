# settings-move-9: report

Running record; final counts at the end.

- Item 1 (part 8 review): main c1 (this commit), fork c1. mw_row_text takes the row's own length (test_menuwalk: 17 characters on the FT8 station gets MW_ERR_BAD, failed with the old `n > 32u`); protocol.md's SET_TEXT line says so. Web: kind 6 text box and Set in settings-ui.js, Settings.setText, the demo's Modes group with an FT8 station text row; node test "a text row" (set, 17 characters refused, a row that isn't text refused). Fork: the glue's five refusal messages in sectors 8-9 (ST_BANK2). Panelsim: settext manifest (label and value areas, and a new "most" line: the row is an edit, not the amber bar); CTCSS check resets the stub tones first and checks choice 56 "no tone" gives 0 Hz, which receive takes as detection off (audio_driver.c tone_det_enabled), so "no tone" was already off; the check pins it.

Next: build and layout check, panelsim, then group 7.
