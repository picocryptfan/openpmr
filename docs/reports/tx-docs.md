# tx-docs: stale TX claims corrected (16 Dec 2026)

Brief `docs/briefs/tx-docs.md`. Docs only; no code, build, radio or SWD. Source: `docs/reports/tx-plan.md` § 4 (draft PR #17). Evidence lines were re-read in this worktree. `g/` is `uhsdr/mchf-eclipse/drivers/pmr171/`.

| Doc | Was | Now (evidence) |
|---|---|---|
| `docs/reports/tx-review-6.md` finding 1 | a CAT mode set while keyed is never checked | marked fixed: `g/pmr171_cat_glue.c:264-265` returns in TX (tx-vu-2) |
| `STATUS.md` Waiting on me, 15 Dec 18:2x | "FM is refused from 17 MHz up" | FM's refusal starts at 28 MHz (`firmware/txcarrier/txcarrier.h:31`) and only when tone, PA level or bandwidth is not known (`txcarrier.c:142-146`) |
| `docs/work-plan.md` Phase 3 item 3 | "1.2-1.3 W against the stock's 21 W" | the 1.2-1.3 W was our forward reading, the 21 W the owner's meter; that meter read 23-25 W at step 25; so most likely the meter (inference, `tx-meter.md`) |
| `docs/reports/power-limit.md` item 3 | scale not mentioned | forward and reflected take setting 876's scale (`firmware/meters/meters.c:79`, `:204`), the trips the more cautious neighbour's trim (tx-vu-4) |
| `docs/reports/tx-protect.md` | "Trims passed as x1" | the same, as history |
| `docs/stock-firmware.md` trims bullet | no mention of setting 876 | added: 876, 50-5000 %, default 100 = x1 (`ui_configuration.c:625`) |
| `docs/reports/swr-sweep.md` device row | dummy load first | removed; there is none |

## Not changed
- The comment at `uhsdr/mchf-eclipse/drivers/ui/radio_management.c:1533` ("FM from 17 MHz") is code in the fork; no code change in this job. It needs a one-line comment fix in a code job (plan job A touches `rm.c:1533`).
- The old STATUS text and the plan's other checks (tx-plan § 4: "other checks not read") were not widened.

Checks: docs only, none run.

Next: the coordinator reviews the draft PR.
