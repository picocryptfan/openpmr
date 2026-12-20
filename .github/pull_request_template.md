## What this changes

<!-- One or two sentences. -->

Fixes #
<!-- or "Part of #", or "No issue: <what the work is>" -->

## Checks

<!-- Paste the summary from build/job-checks.txt. Before merging, a pull request that isn't docs-only also needs tools/merge-check.sh's result, run once on the merge of master and the head, in the worktree tools/pr-check-prep.sh makes (job agents never run it; tools/pr-merge.sh checks docs-only pull requests itself). For app or web changes, say what you ran and on which system. -->

```
```

## Tried on a radio

- [ ] Not tried on a radio
- [ ] Receive only
- [ ] TX: radio owner, band, mode, power step, and what the meters read:

## Safety

- [ ] This touches TX switching, TX policy or protections, PTT, the RF path, flash, EEPROM or NOR writes, firmware update, calibration, the bootloader, the hardware guard checks, or the rules files. It needs another maintainer's approval (see CONTRIBUTING.md).

<!-- If ticked: what changes for TX or for what gets written to the radio? -->

## Before merging

- [ ] The checks above were run once on the merge of `master` and the head (`tools/pr-check-prep.sh`). Merging `master` into the branch is needed only when `tools/pr-merge.sh` refuses (a conflict, or a code-owned path both changed), and then as a merge, never a rebase
- [ ] Merging as a merge commit (never squash or rebase)
