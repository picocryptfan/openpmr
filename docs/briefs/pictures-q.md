# pictures-q: pictures of the Modes list and JS8 sending against the mockup

Agent: pmr171-dev, Sonnet (pictures and a record; no radio code). Call budget 24, hard: about 4 for reading, 13 for scenes and pictures, 2 for the checks, the last 5 for the report. Written 2 Dec 2026 01:20 UTC by the coordinator. Main repository only, no ARM builds, no device calls. `rx-waterfall-3` works beside you on the trace, the Spectrum panel and their scenes: leave those alone and expect a small merge in `compare.py`.

## Start

Worktree `/home/user/Work/pmr171-wt/pictures-q`, branch `pictures-q` (from master). Read `docs/reports/mode-key.md` part 3 and Next, `docs/reports/js8-tx.md` Next, and `tools/panelsim/README.md`.

## What to do

1. **Modes list:** a panelsim scene for the list (one with a mode unticked), `mockup-shot.js` for the mockup's Modes popup, a `compare.py` entry. Read whether the radio keeps the last ticked mode on (`firmware/uikeys/uikeys.c` near line 284) as the mockup does.
2. **JS8 sending:** the `js8` scene's sending case (js8-tx-2 added it, or add it), `mockup-shot.js` for the mockup's JS8 sending view, a `compare.py` entry for `js8tx`.
3. **Look:** open each pair of pictures yourself and list every difference (layout, colours, text, key line), each with where in the radio's code it is drawn. Also compare the Modes list with `docs/screen-plan.md`. Fix nothing in the radio's code: the list is the next job's plan.

## Leave alone

All firmware and fork code, the mockup (`docs/screen-mockup.html`) except a hook `mockup-shot.js` needs to open a view, the spectrum and waterfall scenes. Commit nothing from `vendor/` or `swd/`, no PNGs.

## Checks

On the final commit: panelsim `check.py` all scenes pass (detached, `setsid -w nohup sh -c 'python3 -I tools/panelsim/check.py > $CLAUDE_JOB_DIR/tmp/picq-check.log 2>&1' >/dev/null 2>&1 & echo $!`, waited with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/picq-check.log`). Leave no process running when you hand back.

## Report

`docs/reports/pictures-q.md`, at most 40 lines: the scenes and entries added, the differences list per picture, Next. Branch `pictures-q` pushed. Hand back at most 5 lines.
