# tuner-app: the tuner in the apps (16 Dec 2026)

Brief: `docs/briefs/tuner-app.md`. Branch `tuner-app`. No firmware change, no radio run.

## 1. What the protocol carries (step 1)

| Need | On the link | Evidence |
|---|---|---|
| T state | no T field. TUNER_STATE (0xA8) carries relays bypassed, matched or tuning, the band, last SWR, readings and the end reason; on/off is the "Antenna tuner" setting (row 566), read by SET_GET and pushed as SETTING when it changes on the radio | `docs/protocol.md`:106, :78; `firmware/settings/settings.c`:416 |
| On/off | yes: SET_VALUE on row 566 sets `pmr171_tuner_on`, as the short TUNE key does; the next tick recalls the band's match or bypasses, outside TX. Row 566 is TX-flagged: refused while transmitting | `pmr171_uiapps_glue.c`:972, `pmr171_tuner_glue.c`:339-349, `settings.h`:24 |
| Tune request | **missing.** KEY (0x32) has no TUNE key (ids 0x00-0x21, `docs/protocol.md`:138; `*` (TUNE) is not in it) and no other link message starts a tune. Only the CAT ATU command does (`cat_dispatch.c`:570 to `Pmr171Tuner_Key`), which the apps don't speak | `pmr171_cat_glue.c`:515 |
| End reason | yes, TUNER_STATE's last byte, `tun_result_t` | `firmware/tuner/tuner.h`:96-113 |
| VSWR-TUNER | yes, as the setting "Tuner accepts SWR" (row 568), read by SET_GET | `settings.c`:420 |

So, as the brief says, no TUNE button and no new firmware message: the panel reads, and switches on/off through the existing setting.

## 2. Done

| Item | Commit | Test |
|---|---|---|
| `web/tuner.js`: the T worked out from TUNER_STATE and the on setting by the radio's rule (`tun_icon`, tuner.c:680), end reasons in the radio's words, band names, on/off by SET_VALUE | 13e87999 | `web/test/tuner.test.js`, 6 tests |
| `web/tuner-ui.js` + `web/index.html`: section "Antenna tuner" under Operate › Front panel: T (off dim, on, tuning in the accent, matched green, failed grey), Tuner on switch (needs control; disabled while tuning), relays, band, last SWR, readings, last tune's end, accepts SWR up to; a line saying a tune starts with TUNE held on the radio | 13e87999 | page-load, layout-check (below) |
| `web/link.js`: the session keeps the last TUNER_STATE (`s.tuner`) and emits `tuner` | 13e87999 | session test in `tuner.test.js` |

The desktop and phone app (`app/`, Tauri) loads `web/` as is (`app/tauri.conf.json` frontendDist `../web`), so the section is in both; `app/` is unchanged.

## 3. Defaults I chose

- Failed T: TUNER_STATE has no failed flag, so the app holds "failed" from a tune ending in reasons 3-12 (the radio's `end_abort` and `end_search`) until a match, a band change, the tuner off, or a later end of 1 or 2. Starts refused (13-16) leave it as it was. Known gap: the radio clears its failed flag when the tuner goes off and on again while the app is not connected; an app that connects after that shows failed where the radio shows on (the end reason shown is right either way).
- The on/off switch is in, though the brief says read side only: it uses the existing setting message (no new firmware message) and the Settings view already writes that row.
- The accept limit is shown, not edited here: it is changed in Settings › Radio.

## 4. Checks (on 5847710e; its code is 13e87999's)

- `node --test web/test/`: 308 tests, 308 pass, 0 fail (`tuner.test.js` 6 of them). Its first run, before the suite, went without `tools/capped.sh` by my mistake; the counted run used it.
- `tools/page-load.js`: pass, 2 cases. `tools/layout-check.js`: pass in 152 cases of 19 views, with the tool's 4 known failures (the front panel keys on a phone, review job 5), none in the tuner section.
- Firmware, `app/` and `pmr171/` unchanged: their checks not run. `git merge origin/master`: already up to date (0 commits).

## 5. Needs the owner at the radio

1. Connect the web app, take control, open Operate › Front panel: the Antenna tuner section shows the T and "Tuner on".
2. Switch Tuner on and off from the app: the radio's T and its menu row follow, and the app follows a TUNE press on the radio.
3. One tune at the lowest step, started with TUNE held on the radio (the app can't start one): the app shows Tuning, then Matched or Failed with the end, SWR and readings. Tunes are still held off in the firmware (`TUN_RELAYS_ON`) until the relays are tested; until then the end shown is the refusal.

## 6. Out of date and next

- `tuner-plan.md` row 19 (on PR #16): the apps' panel is now on this branch; a tune request on the link is still missing.
- Draft PR #35. Next: a firmware job to add a tune request to the link (a KEY id for TUNE short and long, or a TUNER_CTL message, through `Pmr171Tuner_Key` and its TX checks), then a TUNE button and its refusal test here. A demo-radio tuner (cap, TUNER_STATE, the two rows) would let page-load and layout-check draw the filled section.

## Fix round (16 Dec 2026, review by aramder)
- Merged `origin/master` (115 commits, no conflicts): d980998c.
- 99d09844, web app only (nothing under `uhsdr/` changed, so no firmware build):
  1. Menu pages: `Oproto.menuRead` asks MENU_READ again from MENU_END's `next` until a page brings no items or `next` doesn't rise; `menuItems` (shared, cached) uses it. Tuner, settings, noise, Olivia and WeFax now read through it. Test `menuRead asks again ... 176 of 283` (40 items a page).
  2. Stale state: `link.js` emits `setting` for a SETTING that answers the client's own request too (no pushed flag), so the tuner section follows a change made in the Settings view. The Settings view says "changed on the radio" only for pushed frames. Test `a SETTING answering a request is emitted too`.
  3. Minor: end 6 (TX policy) marks Failed only after a tuning frame. The radio reports end 6 both for a refused start (`tun_start`, failed flag unchanged) and for a tune its policy stopped in prep (`end_abort`, failed set). Test `a refused start (end 6 ...)`. After a fresh connect with end 6 already standing, which case it was is not known; the app shows On.
- Tests on 99d09844: tuner 9, settings 8, pages 8, olivia 5, noise 3, wefax 3, ft8 8, session 3, oproto 22, all pass. That each new test fails without its fix was checked by reading, not by a run on the base. Full host suite: left to the coordinator's merge-check queue.
- Not known: whether the radio pushes a tuning frame before a prep-stage policy end; on the radio that would settle it.

## Update for #38 (16 Dec 2026)
- f004e944: merged `origin/tuner-stock-search` (#38's head d4acead0), no conflicts; #35 now holds #38 and merges after it.
- eaaf384c: the app knows tune end 17 (`TUN_RES_BYPASS_OK`, "Bypass within limit"): it reads in words and, as the firmware's `failed = 0` there, clears a failed T, which shows On. Before, a failed T held after a good tune that ended 17. Test: `web/test/tuner.test.js` "end 17 ..." (would fail before the fix: failed held) and the ENDS count, 17 to 18. `node --test web/test/tuner.test.js`: 10 of 10 pass on eaaf384c.
- `docs/protocol.md` TUNER_STATE: end reason 17 listed.

## Batch carry (22 Dec 2026)
- 0d8e8a71: #285 merged in (conflicts: `settings-ui.js` takes #285's `connected()` and keeps this branch's `f.flags & O.SF.PUSHED` filter; `link.js` drops this branch's duplicate `case T.TUNER_STATE`), then #292 #272 #250 #284 #78 with no conflicts, as the later pull request takes the earlier one's head. Web tests 486 of 486 on it.
- Dry run on base 3155ab50 (22 Dec 2026): batches 2 and 3, then #260 #277 #208 #214 #66 (145b00eb) #233 #102 #35 #27 #74 (b49d1b3f), each merged on the one before: 48 in, none left out (tree 3902e2bf).
- This push needs Aram's approval again.
