# settings-move-7

Base main 68a33301, fork ca4e1b2f.

- CW threshold (store 410, 1000-50000 in 500): the table's lo, hi and step widened from int16 to int32 (8 B a row), no scale, so the page, SET_DESC_R's step and SET_VALUE carry the real value. Modes group: "CW, FM and the digital modes."
- Test caught by int16 restored: test_settings lines 43, 65, 262, 304 (row 67's range, clamp, the text "-15536").

Next: build and layout check on item 1's commits; then FreeDV, FT8, Olivia, WeFax, group 7.
