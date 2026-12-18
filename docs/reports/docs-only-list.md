# Report: docs-only-list

Branch `docs-only-list`, 16 Dec 2026.

## Change
- `tools/check-record.sh`: `docs_only` gains `docs/hardware-unknowns.md`, `docs/stock-firmware.md`, `docs/work-plan.md`, named one by one. `tools/doc-pr.sh` and `tools/pr-merge.sh` call this one function (no copy of their own), so all three agree.
- `docs/working.md`, Docs-only paragraph: the list names the three files; "no tracked file outside `*.md` names" now reads "no build, test or tool reads"; a mention in a code comment is fine. The tools-that-read list gains `docs/hardware-reference.md` (`tools/panelsim/check.py`, line 66) and `docs/protocol.md` (`pmr171/tests/test_oproto.py`, line 640). Both stay off the list; no `docs/*.md` pattern.

## Check that nothing reads the three files
`grep -rnI` over the tree (not `vendor/`, `swd/`, `.git`) for each name, outside `*.md`:
- `work-plan`: no hits.
- `hardware-unknowns`: 6 hits, all comments in `firmware/expander/`, `firmware/test/test_expander.c`, `firmware/tuner/tuner.h`, `firmware/txcarrier/`.
- `stock-firmware`: 9 hits, all comments in `firmware/` (channel, cwprac, chanstore, filtsel, test_chanstore.c, test_uikeys.c, txswitch, uikeys).
- No hit in `tools/`, `.github/` or any Makefile. The hits were read by the grep's output lines, each a comment line; none opens the file.

## Tests
- `bash -n tools/check-record.sh`: ok.
- `docs_only` on one case each: hardware-unknowns.md yes, stock-firmware.md yes, work-plan.md yes, hardware-reference.md no, protocol.md no, settings-app.md no, tools/check-record.sh no.
- `tools/test-pr-merge.sh`: 44 passed, 0 failed (with `PR_TEST_DIR` on the worktree's filesystem; the default `/tmp` fails with "Invalid cross-device link" from the test's hard-linked clone, an environment fact, not a test failure).
- No test of `check-record.sh` itself exists beyond that.

## Needs the owner
A code owner's review: the pull request changes `tools/check-record.sh`. No radio step.

## Next
Merge `origin/master`, push, open the draft pull request.
