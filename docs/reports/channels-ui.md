# channels-ui: channel mode, editing and memory scan on the radio

Running record; brief `docs/briefs/channels-ui.md`.

## Done
- `firmware/chanui` (keys' state machine, name entry, channel menu edits, scan source, screen text) and `test_chanui` (0 failed).

## Next
- Fork glue `pmr171_chanui_glue.c`, key and encoder hooks, scan in the 10 ms tick, S-level setting (config id 491), oproto CHAN messages, panelsim scenes.
