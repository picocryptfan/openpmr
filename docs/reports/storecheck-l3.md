# storecheck-l3: store-check reads the channel store's layout 3

Branch `storecheck-l3`, code commit 3a7a94ca (tools/swd/run.py, tools/swd/test_run.py). Read only, no device.

- `store-check` now accepts layout 2 and layout 3 headers (header byte 14), as `header_kind` in `firmware/chanstore/chanstore.c` does. Any other layout byte (e.g. 4), model or geometry is "another layout or model", rc 3, as before.
- The scan follows `scan_active`: the chan+ext entry (tag 0xA5, type 3, 4 words, one CRC) counts as both a channel and an ext, and only in a layout 3 sector. In a layout 2 sector a type 3 entry is skipped as bad (4 words long, as the firmware advances).
- Output names the layout: sector lines "header good, generation N, layout L", a line "layout L, K chan+ext entries", and the verdict "store-check: valid (layout L)".
- New host tests on made-up sectors: layout 2 valid, layout 3 valid with chan+ext entries, torn chan+ext entry (skipped, counted), layout 2 sector holding a chan+ext entry (skipped), layout 4 (rc 3), layout 3 newer in sector 13.
- Each new check fails its test with its line taken out (store_check tests, failures out of 13): layout 4 accepted 1; layout 3 rejected 3; chan+ext type dropped 3; chan+ext allowed in layout 2 1; chan+ext length 1 word 4; chan+ext not counted as ext 3.
- `tools/capped.sh python3 -I -m pytest -q tools/swd`: 251 passed, run on 3a7a94ca.
- Not checked: the tool against the real radio (no device in this job). The firmware's `rec_size + 4 <= 120` guard is mirrored with the model table's record size.
