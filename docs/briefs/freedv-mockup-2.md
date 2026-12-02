# freedv-mockup-2: finish FreeDV in the mockup on top of the fixed master; every scene renders with no script error

Agent: pmr171-dev, Sonnet (a mockup page to a written spec). Call budget 18, hard: about 3 for reading, 9 for the merge, edits and renders, the last 4 for the report. Items in priority order. Written 2 Dec 2026 08:47 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/freedv-mockup`, branch `freedv-mockup` (your last commit e59949a). Read `docs/reports/freedv-mockup.md` (yours: what is done and Next) and `docs/briefs/freedv-mockup.md` lines 13-20 (the spec of items 1-4). You change only `docs/screen-mockup.html`, `tools/mockup-shot.js` and your report; nothing in the fork.

## What changed on master since

Master (8d1f9ce) restored the block 9369de8 deleted (the same lines you restored), and fixed two older script errors the new render check found: `alertLine` sat inside `vfoLine`'s body (it now follows it), and the key table read `KM[S.view]` with no entry for the start-up view (now `KM[S.view]||{}`). `tools/mockup-shot.js` now fails a scene on any script error (Runtime exceptions), and the merge check runs it.

## What to do

1. **Merge master into your branch** (`git merge master`). Expect a conflict in `docs/screen-mockup.html`: keep the restored block once, with your new `BAR` entries, and keep master's two fixes. Check with `grep -c 'function vBoot\|function alertLine'` (want 2) before committing the merge.
2. **`width()`**: give FreeDV its entry (your Next), so `vFdv` draws.
3. **`tools/mockup-shot.js`**: FT8 and JS8 are now modes 8 and 9 in its scenes; add scenes for the FreeDV screen (sync, no sync, sending) and FreeDV's settings panel.
4. **Render**: `timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/fdm-shot`: rc 0 and every scene "ok". Look at the FreeDV scenes and FT8 (key bar) PNGs. Measure, at their fonts, the strip ("VFO A FreeDV 700D SYNC" plus the clock) and the status line ("SNR 6 dB  BER 0.02  700D") against 320 px, with `tw()` in the page (say the numbers).
5. **Item 3's note**: Text sent says it comes from the phone or laptop, as JS8's notes do for text.

## Leave alone

Every other screen and the keys: no press or hold changes anywhere (the owner). The fork. `tools/merge-check.sh`. No PNGs, no photos, nothing from `vendor/` or `swd/`. Scratch files under `$CLAUDE_JOB_DIR/tmp/fdm-*`. Do not merge into master: the coordinator does.

## Report

Rewrite `docs/reports/freedv-mockup.md`, at most 20 lines: each item with its commit, the render's result (scenes ok, count), the widths, choices you made that the spec left open, Next (the code job: what the radio needs for this screen). Branch pushed. Hand back at most 4 lines.
