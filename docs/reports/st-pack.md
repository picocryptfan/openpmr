# st-pack report

Running record. Fork st-pack bcde8221; main below.

- Before (master 3841afd1, fork 2f551c29): st_table 46,624 B, o_/h_ lists 11,304 B (57 symbols), sectors 8-9 7,911 B free, bank 1 98,924 B free.
- Change: label, unit, zero, help, choice and choice-help lists are `const char *`; settings.c built without LTO in the fork and its string sections renamed into .bank2_ro, so the text stays in sectors 8-9.
- Host: dump of every row's text and SET_DESC content equal before and after; test_settings, test_menuwalk, test_uiapps pass; width negative fails as it should.

Next: ARM builds pmr171 and rx, sizes after, panelsim, web tests, rows check.
