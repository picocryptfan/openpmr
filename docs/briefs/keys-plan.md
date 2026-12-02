# keys-plan: a key map where each hold fits its key, scanning on ◀ ▶, channels on the radio

Agent: pmr171-dev, Opus xhigh (design the owner will decide on). Call budget 28, hard: about 10 for reading, 10 for the plan, 3 for a check of what the code does today, the last 5 for the report. Written 2 Dec 2026 about 03:44 UTC by the coordinator. Docs only: no code, no builds, no device. `ui-finish` is changing the mockup and the main view: don't edit the mockup.

## Start

Worktree `/home/user/Work/pmr171-wt/keys-plan`, branch `keys-plan` (main 878996c). Read `docs/reports/keys-review.md` first (today's map and proposals A and B), then `docs/reports/channels-ui.md`, `scan-memories.md`, `channels-store.md`, `rx-keys.md` by section as needed, and `docs/screen-plan.md` §1.

## The owner's answers (2 Dec 2026, about 03:52 UTC), the rules for this plan

- "No button says its second use. So ideally the second use should make sense to the button in some way."
- "I don't know what plan A is or how it differs from plan B." "To be honest I don't know what split is or does."
- "Currently holding up or down only jumps 10khz once. The left and right buttons don't do anything, let's use them for scanning. Left for down the band, right for up, and we need some settings for scanning mode and a way to save channels on the radio itself."
- Dial lock locking only the knob and arrows: "I don't know where dial lock is right now. But yeah sounds smarter".
- Settled, keep: MODE press next mode, double press the Modes list, hold LSB/USB. TX-sending holds (TUNE, the digits' auto-call, `.`) stay deliberate holds and are marked as sending.

## What to do

1. **What the code does today** (read only): why ◀ ▶ do nothing on the main view (codes 6 and 7, `firmware/keys/keys_map.c` marks them likely); what ▲ ▼ hold sends (one long press, no repeat); whether the scan engine and channel store from `channels-ui` and `scan-memories` are reachable from the keys now.
2. **The plan**, `docs/keys-plan.md`, at most 80 lines, written for the owner in plain words (no jargon without a short explanation):
   - A table of every key on the panel and the hand mic (press, double press where used, hold), each hold with a few words on why it fits the label. Where nothing fits, say "none" rather than force one.
   - Dial lock on a key whose label fits it (for example holding the knob, if its press and MENU's being one code allows it; say what that costs).
   - Scanning: ◀ scans down, ▶ up; what stops it (any key, the knob); the settings and where they live (how it stops on a signal and resumes, the signal level, the wait, the range: the band, between two channels, or the channel list; a priority channel), with defaults.
   - Channels on the radio: save the current frequency (and mode, filter, tones) to a channel, pick one from a list, rename and delete; which keys, and how it shows on screen. Use what `channels-ui` built.
   - ▲ ▼ hold: keeps stepping while held.
   - Split in two plain sentences, and where split and quick split sit.
   - What moves from today's map and why, and what the web app keeps.
3. **Cost**: the code job(s) to build it, calls and model, and what the mockup needs (views for the scan settings and the channel list).

## Leave alone

All code, the mockup, `firmware/txpolicy/`, the TX path. Commit nothing from `vendor/` or `swd/`.

## Report

`docs/reports/keys-plan.md`, at most 30 lines: what the code does today (item 1), the plan's place, the questions left for the owner (at most 3, each with a recommendation and a default), cost. Branch pushed. Hand back at most 5 lines.
