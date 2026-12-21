# remote-key: a full remote may press the radio's keys (21 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/remote-key.md`. Branch `remote-key`, stacked on `pair-prompt` (#246), not on master.

## Where the brief and the code differ
- The brief says to start from origin/master. On master the firmware can't tell a remote session from the computer's own app: there is no REMOTE message and no role check (`firmware/oproto/oproto.h` on master has no 0xCD). Both are on `pair-prompt` (#246, open draft, head d19028a2): REMOTE (0xCD) marks a session remote, `oppair_allows` (`firmware/opctl/oppair.c:89`) gives the role, `opctl_gate` answers ERROR 16. So this branch starts from `origin/pair-prompt`, and its pull request targets `pair-prompt`.
- The brief says KEY is refused to every remote "until now". On `pair-prompt` the code already allows KEY to a full session (`oppair_allows`: OPPAIR_DO_PANEL refused to a guest only) and its page already refuses an edit of the low-voltage cutoff rows made by a remote session's keys (`pmr171_uiapps_glue.c:1128`, `opctl_page_refuses`). Only `pair-prompt`'s protocol.md and the hub (`REMOTE_KEY_FOR_FULL = false`, #259) still said no remote gets KEY.

## How a remote is told apart
The app sends REMOTE with the device's id for a client it relays (protocol §2 6 on `pair-prompt`). The radio takes the app's word until the hub signs it (same paragraph): a modified app could leave REMOTE out. Not changed here.

## What is refused, and where
- Power key, long press or any: no KEY id maps to it. `key_code` (`pmr171_oproto_glue.c:633-644`) maps the digits, MODE, BAND, RF, BW, AF, PA, MENU, the arrows and the knob only; the power key is its own GPIO input read by `Pmr171Power_Poll` (`pmr171_power_glue.c:42`), acted on at `ui_driver.c:8510`. Nothing to refuse: no link can press it.
- Low-voltage cutoff rows (0x1008, 0x4000 + 387): SET_VALUE, SET_STEP and SET_TEXT from any remote session get ERROR 16 (`opctl_does`, `opctl.c:463`, on `pair-prompt`). An edit made on the radio's page by a remote session's keys is refused there (`pair-prompt`). New here: that KEY is answered ERROR 16 instead of KEY_DONE (`pmr171_oproto_glue.c:652`, set by `page_refuses` at :720), so the client is told; commit c68bbe0f.
- Other ways to switch off (from `pair-prompt`'s report, not re-checked here): the cutoff acting itself and the power-key-at-start paths are not reachable by link keys; CAT 0x0C switches the radio off and is left as it is.

## Commits
- c68bbe0f: glue (`lk_refused`, `page_refuses`), `firmware/Makefile` cuts `page_refuses` into the glue test, 9 new checks in `test_linkkeys_glue.c` (refused press and turn answer ERROR 16; an ordinary remote press after it, and a local press on the cutoff row, answer KEY_DONE).
- 42c60bf2: `docs/protocol.md` §2 6 and the KEY row.

## Tests
- None run. A merge check ran from before 22:31 UTC to at least 22:35 UTC (`pgrep -f '[t]ools/merge-check.sh'`), and the job's call budget ran out while it waited. The new checks have never been compiled: whether they pass is not known.
- The firmware build was not run (the coordinator builds); the glue change compiles only there and in the cut test.

## App part (remote-lan): not done
`cargo-259` was running in `remote-lan` the whole time (`pgrep -f cargo-259`), so nothing there was edited. The exact change is the script `edit2.py` in the job's scratchpad folder (`remote-key/`), in words:
- `app/src/hub.rs:256-259`: `REMOTE_KEY_FOR_FULL = true`, its comment saying a full session's KEY goes to the radio, which refuses its edits of the cutoff rows with ERROR 16; `:270-271` comment "KEY from a full session only".
- `app/src/remote_tests.rs:264-265`: drop the full session's KEY refusal assert; send `f.tx(t::KEY, &[1, 0, 0])` after the FW_UPDATE refusal; `:270` expects `n(t::KEY)` = 1. The guest's KEY refusal (`:235`, `:247`) stays.
- `docs/protocol.md` KEY row: the same text as this branch's KEY row, so the two merge cleanly.

## Next
1. In `firmware/`, once no merge check runs: `make build/test_linkkeys_glue build/test_opctl && ./build/test_linkkeys_glue && ./build/test_opctl`.
2. Once `cargo-259` has ended: the app part above, then `cargo test` of `remote_tests` in `remote-lan`.
