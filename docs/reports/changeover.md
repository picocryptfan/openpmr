# changeover: our side moves to the pull-request workflow (issue #3)

Brief `docs/briefs/changeover.md`; branch `chore-3-changeover`, from master 5615580f with `origin/docs-3-tx-paths` and `origin/docs-contributing` merged in (54518c3e).

## Needs the coordinator
- The brief asks for every project rule to stay in `CLAUDE.md` and for `CLAUDE.md` under 600 words: with every rule word for word that came to 904 words. The task-only ones (the purpose quotes, "stock", stock features, unknown hardware, the README at each version) moved word for word to `docs/project-rules.md`, which `CLAUDE.md` points to (not imported): 570 words. Importing it instead costs about 420 words on every call.

## 1. CLAUDE.md split (commit below)
Attributions "the user" and "in my words" in the shared files now read "@picocryptfan"; quotes and dates unchanged.

| Old line | Now |
|---|---|
| Follow `CORE.md` ... GUIDE.md §7 | picocryptfan.md, How I work |
| This file rides on every call ... | CLAUDE.md |
| What it's for / Done / Control (purpose quotes) | project-rules.md, Purpose |
| TX lock and TX range | CLAUDE.md |
| Sideband | CLAUDE.md |
| Other models | CLAUDE.md |
| Name: OpenPMR | CLAUDE.md |
| Status file | picocryptfan.md, How I work |
| Commit identity | picocryptfan.md, Identity, plus a new sentence on GitHub's merge commits |
| My time zone | picocryptfan.md, Identity |
| Two repositories, public, release or tag, GPLv3 | CLAUDE.md as "One repository" (the fold, #2), public and GPLv3 word for word; "A release or a tag needs my word" to picocryptfan.md, Releases |
| Never commit `vendor/` or `swd/` | CLAUDE.md; "The stock flash backup is ..." to picocryptfan.md, Setup |
| Every new version on GitHub: README, facebook post | project-rules.md |
| Daily updates after the first release | picocryptfan.md, Releases |
| Push each commit; force-push hand-offs; junk | picocryptfan.md, Pushes |
| "Stock" means Guohetec's; the tuner copies the stock | project-rules.md |
| Stock features (encryption, hopping) | project-rules.md |
| Unknown hardware | project-rules.md |
| Docs list | CLAUDE.md |
| Agents: lean type, rank 1 | picocryptfan.md, How I work ("in the fork too" dropped: no fork since #2) |
| Builds: one heavy build at a time | picocryptfan.md, Setup |
| Device: probe, battery, pinout power rule | picocryptfan.md, Setup |
| Device: sectors 0, 14, 15 and the EEPROM | CLAUDE.md |
| Device: radio tests, device hours, settings loss | picocryptfan.md, What my agents may do |
| Device: TX key-ups, the coordinator's lowest-power key-ups | picocryptfan.md, What my agents may do |
| Device: no dummy load | picocryptfan.md, Setup |
| (new) imports, fail-safe, `CONTRIBUTING.md` and `project-rules.md` pointers | CLAUDE.md |
| (new) Merging: the coordinator through `pr-merge.sh`, job agents stop at a draft | picocryptfan.md |

## 2-6. Commits
- 2, e96254c7 and 0c655811: `docs/working.md` one repository; merges through pull requests (agents stop at a draft; the coordinator merges master into the branch, checks once, `pr-merge.sh`); the paired-bases and fork-first rules gone.
- 5, 23c4a14b: `pmr171-dev.md`: `<type>-<issue>-<slug>` branches, a draft pull request, never merge or run the merge tools; no docs worktree on master.
- 3, d3a37e9e: `OPENPMR_VENV` (default `~/Work/.venv`) in merge-check, job-checks, stock-ana (also `STOCK_RE_DIR`) and build-uhsdr; pinmap and an swd test find the main checkout from the common git dir. `merge-check.sh` runs in its own worktree (refuses elsewhere: rc 2 from `/`), lock in the common git dir, and fails unless the tree is clean at the start and HEAD unchanged at the end; it records commit and tree (`tools/check-record.sh`). New job-checks target `none` (no builds).
- 4, 218368ef and 0bcf19fb: `pr-merge.sh`, `doc-pr.sh`, `merge-push-guard.sh` on records; `tools/test-pr-merge.sh` (gh faked, a bare clone as GitHub): 29 passed, 0 failed on 0bcf19fb. Its first run, 27/2, failed on two setup bugs of the test (a fake master move with no content, a fork push named master), fixed in 0bcf19fb.
- Docs-only list (`docs_only`, `tools/check-record.sh`): STATUS, README, CLAUDE, CONTRIBUTING, status-archive, working, project-rules, briefs, reports, maintainers, agents, the PR and issue templates. Why: `git grep` found no build, test or tool reading them (the readers read `docs/settings-app.md`, `development/hidden-settings.md`, `CHANGELOG.md`); mentions in comments don't read. Their record is the public-tree check on the head, run by `pr-merge.sh`.
- GitHub's merge commits: authored by the merging account's noreply address. `picocryptfan.md`'s identity line says so; `pr-merge.sh` prints that author as GitHub's merge commit, then the branch's authors with counts, and flags neither.
- 6, e9efda5b (guard) and 0554e1b2: `tools/txtick/check.py` checks H7 `main()` -> `mchfMain()` loop -> `UiDriver_TaskHandler_MainTasks` -> `Pmr171TxProtect_Tick` under the full image's flags; 37 tests (removed, commented, `#if 0`, rx-only, unknown macro, under an if, early return, moved). Run by job-checks and merge-check. CODEOWNERS: the first set, the merge tools, `tools/txtick/`, `docs/project-rules.md`; the comment says why the requesters and `ui_driver.c` aren't listed.

## 7. Now out of step with the new flow (not edited)
- STATUS.md Session handoff: step 3 ("Pull requests: none; job branches merge locally"), step 4 (`git -C uhsdr`, the fork's `pmr171`, a merge not pushed then `build/merge-check.sh`), "Last pull request merged: none" (#4 merged).
- GUIDE §4 Git: status, brief and guide commits straight to the default branch and `doc-push.sh` (here: `doc-pr.sh`); an agent's docs worktree on the default branch (also `templates/agent.md`); "the script itself refuses to start from anywhere but the main checkout" and "while a merge check runs in the main checkout" (now any worktree, its own files); "the merge stays unpushed until its check passes" (now the up-to-date branch is checked and GitHub merges).
- CONTRIBUTING.md (Aram's; proposals): drop "Until the changeover pull request lands ..."; Checks: merge-check runs in the branch's worktree, and `pr-merge.sh` wants it for every pull request that isn't docs only, not only `uhsdr/` code; the template's Checks comment says the same. aramder.md: no change needed.

## 8. Checks, on fda90217 (code as 0c655811)
- `tools/job-checks.sh . none` (no builds): txtick rc 0, firmware check test rc 0, panelsim rc 0, swd 345 passed. txtick tests 37 passed; `tools/test-pr-merge.sh` 29/0; public-tree check, 0 differences; `stock-ana.sh "func 0x08020000"` rc 0. Not run: `merge-check.sh` (the coordinator's), the firmware builds (none in the brief), so `build-uhsdr.sh`'s one-line venv default is untested.
- Draft pull request #7, https://github.com/picocryptfan/openpmr/pull/7. Next: the coordinator's review, then Aram's.

## Review fixes (brief `docs/briefs/changeover-2.md`, review of c24b62ba)
- Must-fix 2, e6c8ec11: `pr-merge.sh` reads `gh api repos/{owner}/{repo}/pulls/N/reviews`; each changed CODEOWNERS path (the last matching line wins, as on GitHub) needs one of its owners, not the author, whose latest review is APPROVED with `commit_id` the head. "Latest" is literal: a later COMMENTED review also cancels. Team owners never match. The fake `gh` reads JSON and runs `--json` and `--jq` through `jq`. New tests: GitHub's APPROVED alone, a stale approval, the author's own, approval then changes requested, a non-owner, CLAUDE.md with no approval, a non-ASCII owned path, null and "" decisions as none, executable and symlinked docs files, a good approval (record lines printed). 42 passed, 0 failed; the same tests on the old script: 28 passed, 14 failed (it merged the owned path on GitHub's APPROVED alone).
- Suggestions 3, 4, 5 and 8 are in the same commit: the post-merge failures say to run `tools/merge-check.sh` at origin/master now; paths read with `-z` and `core.quotePath=false`; the record's commit, time and where are printed before the merge.
- Must-fix 3, 01ba447e: CODEOWNERS adds `tools/layout-negtest/`, `tools/build-uhsdr.sh`, `tools/capped.sh`, `tools/warnings-baseline`, `firmware/Makefile` to the checks' section.
- Must-fix 4, 8106a0ef: `tools/txtick/check.py` pins `PINNED`: the headers of the blocks around the `Pmr171TxProtect_Tick` call (now `''`, `if(ms-prot_ms>=10u)`; an else takes in its if chain) and the call's statement, comments and spacing folded out. Still unseen: a break, continue or goto before the call, or a change to what a condition reads. New tests: `if (0)` with and without braces, `while (0)`, an else, two changed conditions, a comment in the header (passes), the else chain. 45 passed; on the old guard 7 failed, 38 passed.
- Must-fix 5 and 6, 38995e8f (rules only): the stock-features line, word for word as the old `CLAUDE.md` had it, moved back from `project-rules.md`; "Builds: started only through `tools/build-uhsdr.sh`." beside the sectors rule (picocryptfan.md keeps "one heavy build at a time (the machine is shared)"); the pointer names plans, briefs and feature ideas (the purpose), stock and tuner work, unknown hardware, each new version. `CLAUDE.md`: 599 words.
- Must-fix 7: no change (the coordinator raises it with the owner). Must-fix 1: not in code; `docs/working.md` says plainly that until the ruleset is on, only `pr-merge.sh` holds the code-owner rule and GitHub's button and `gh pr merge` hold nothing; the ruleset is the owner's step after #1 and #7 merge.
- Suggestion 1: made in 85646b12, then reverted in e676ba24 on the coordinator's change of scope: Aram's PR #8 (`docs-contributing-followup`) carries the CONTRIBUTING follow-ups, :5 and :76 among them. CONTRIBUTING.md and the pull request template are as before this job.
- Suggestion 2, 6dd82cf6: `doc-pr.sh` checks each file before its public push (regular 100644 in the commit, UTF-8 with no NUL, at most 512 KiB, no private key, token, Intel HEX, hex dump row or 200-character base64 run; names the line only). No docs-only file in the tree hits a pattern today. New tests (a key, a NUL; nothing pushed or opened): on the old script 2 failed.
- Suggestion 6: not done in code. "A job agent can't merge" stays an instruction: its gh account can `gh pr ready` and `gh pr merge`, and GitHub allows it until the ruleset. Whether the harness can stop one command for one agent type is not known here; a project-wide deny of `gh pr merge` would stop the coordinator's `pr-merge.sh` too.
- Suggestion 7, 576e91f6: job-checks writes "builds: none (skipped)". Suggestion 9, 38995e8f and 059411e9: "in both repositories" gone; `~/Work/pmr171-re` moved to picocryptfan.md; attributions back ("@picocryptfan, 8 Dec 2026" in the shared file, "the user, 29 Nov 2026" in picocryptfan.md); `OPENPMR_WT_DIR` in `wt-new.sh`, `STOCK_RE_DIR` in `swd/run.py` and `calib/check.py`, same defaults. Not done: the branch-name item.
- Docs-only change, ca922c25: `docs/working.md` (approvals, doc-pr's checks, the ruleset).
- The owner's approvals rule (15 Dec 2026, for picocryptfan's agents only), 96ea5f5a (rules only): word for word in picocryptfan.md, What my agents may do without asking.
- Checks: `tools/job-checks.sh . none` on 685180ad (code as now): txtick rc 0, firmware check test rc 0, panelsim rc 0, swd 345 passed, "builds: none (skipped)". On 909ac664: `tools/test-pr-merge.sh` 44 passed, 0 failed; txtick tests 45 passed; public-tree check 0 differences. `tools/calib/check.py` ok on the uncommitted change (now 059411e9). Not run: `merge-check.sh` (the coordinator's), the firmware builds, `wt-new.sh` (`OPENPMR_WT_DIR`, untested).
- Next: the coordinator's merge check and review; the pull request stays a draft.
