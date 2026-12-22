# batch3-web: the app batch's web checks (22 Dec 2026)

Branch `batch3-web` from `dash-all` 201c3cb7. Every fix is on this branch: the faults are in approved members (#274, #275) or in the tools, none in #273, #285 or #292.

## Failure kinds on dash-all, causes and fixes
1. "screen measure failed" (38 views per size). SCREEN's text held `box\'s` inside a template literal, so the page got a bare `'` and a SyntaxError on every view. Brought by #274 dash-screen (b2c9a2ab); the check never ran on any branch. Fix b02ee1fd (tool).
2. Once SCREEN parsed: "screen: scope not shown" on 17 of 19 views (1280x800). SCREEN expected the scope on every view; pages (#275 dash-menu, `body[data-page="on"]`) and the dashboards of their own (#278 on, e.g. `body[data-view="digital/ft8"]`) hide the strip and scope by design. Fix 5adaea80 (tool): a view with no strip has no screen to check; strip shown with no scope still fails.
3. "menu: 7 did not type into the dial". #275 dash-menu types a digit into `#freq` only when it shows; #274 dash-screen hides `#freq` off a phone until typing starts on the screen (`#strip .dial.typing`). Seen in the page: `#freq` had no client rects, focus stayed on the body. Fix 6b33585a (page): menu.js hands the digit to `PmrScreen.wired.typeIfShown(ch)`, which now takes the character (G still passes none).
4. "view wider inside (393 > 387)", operate/panel at 1280x800 only, both themes. Still there after the fixes at 1280x800; cause not traced (calls ran out). It does not show in #285's 05:38Z log, which changes the panel view; whether #285 is what clears it is not known.
5. web-smoke "the radio's menu reads into the Settings view" got 68. Not from the chain: an export of master (9dbee000) gives the same failure. The demo sends every table group (`SETTAB` in its caps), 68 settings; the smoke still expected 48 from 0e897e15. Fix e9f7257f (tool).

## #285 (dash-panel, coordinator's 05:38Z log), not worked on
- The 152 + 10 above are the same kinds; this branch's fixes cover them once merged with #285.
- 146 "target under 44 px: select.choice" with touch at 1280x800 and 820x1180, 100 of them in settings/radio: #285's regenerated settings table reads 313 settings, and the Settings view's choice selects are under 44 px with touch. Not fixed.
- web-smoke: 313 settings (this branch's 68 would fail there too; the count follows #285's table) and "a front panel key reaches the radio" got the panel's idle text, so the BW key press did not reach the demo radio. Causes not traced.

## Runs on 5adaea80
- Before 5adaea80 (on e9f7257f): layout-check `--size 1280x800`: "layout: FAIL, 36 new failures in 38 cases of 19 views" (34 scope not shown, 2 panel width; no dial failures). web-smoke on b02ee1fd's parent tree: "1 failed" (the 68); on a master export the same.
- `node --test web/test/menu.test.js web/test/screen.test.js` on 6b33585a's tree: pass 16, fail 0.
- The four-size layout-check, the default layout-check, web-smoke and `node --test web/test/` on 5adaea80: not run. A merge check was running (5 matches of `pgrep -f '[t]ools/merge-check.sh'`), and the rules say hand those runs back, so the waiting run was stopped.

## Next
- Run on 5adaea80, after no merge check runs: `/home/user/.cache/tmp/batch3-web/runs.sh` (waits up to 60 min, then layout-check at four sizes and default, web-smoke, `node --test web/test/`; summary in `runs.log` beside it).
- Trace item 4 (operate/panel 393 > 387 at 1280x800) and #285's three failures above.
- Over budget: 62 calls against about 60.
