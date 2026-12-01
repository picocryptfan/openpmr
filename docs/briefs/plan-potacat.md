# plan-potacat: POTACAT's ideas into our plan

Agent: pmr171-dev, Sonnet medium (plan docs, a mechanical job). Call budget 25, hard: about 6 for reading, 14 for the edits and commits, the rest spare. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 15:40 UTC by the coordinator. Docs lane, this repository only: worktree `~/Work/pmr171-wt/plan-potacat`, branch `plan-potacat` from `master`.

## Why

`docs/reports/potacat.md` § 4 lists eight ideas from POTACAT. The owner, 1 Dec 2026 15:38 UTC, asked whether all of them go into the plan as later items, after receive and the panels: "yes to all". The same answer made the web app GPLv3; the coordinator adds the licence file, so leave it.

## Read only

`docs/reports/potacat.md` (all of it, 72 lines). Then, by section only: `docs/roadmap.md` (the heading lines, then § 0.6 with item 55, § 0.7 with item 58, § 0.8 with item 65, and the numbering rule near the top), `docs/coverage.md` (the header row and the rows named in § 4), `docs/link-plan.md` ("One open protocol" and "Where the web app comes from"), `docs/protocol.md` (§ 2 and § 2.4), `web/README.md` (the headings).

## What to do

Each § 4 row goes into the doc and section it names, in our own words, each change pointing to `docs/reports/potacat.md`. Keep each doc's own form: the roadmap's numbering, the coverage table's columns. Nothing goes ahead of receive and the panels: a new roadmap item goes in its version's section, not earlier.

1. **Remote (roadmap 55):** carrier NAT named, with the outbound link from home (Tailscale on a Pi, or the radio dialling out to a relay the owner runs; no paid relay of ours); compressed audio (Opus) for the internet while raw PCM stays on the LAN (`link-plan.md` "One open protocol" too); guest or limited control, a power cap and an expiry per session, always inside the TX range setting and every protection (`protocol.md` § 2); the QR on the radio's screen, its LAN address first, a pairing token and certificate pin later (`link-plan.md` "Where the web app comes from" 1, `protocol.md` § 2.4). The coverage table's remote station row to match.
2. **Spots:** POTA, SOTA and WWFF from their public APIs (whether the page can reach them directly is to check, and decides page, radio or our app), DX cluster and RBN by telnet, filters, tap to tune, markers on the waterfall later. A new item in § 0.6, numbered by the roadmap's rule; the coverage rows DX cluster, RBN and activations from "not planned" to that item.
3. **Activation logging** (roadmap 65 and the coverage rows activations and logging): park reference, several parks at once, POTA export, self-spot, in the web app's log.
4. **FT2** (roadmap 58 and the coverage FT2 row, already corrected on `master` to name the open code): planned beside FT8 on the radio, with its RAM and on-air decodes to check; the status cell from "not planned (owner to decide)" to item 58.
5. **Tune links** (`web/README.md`, a short section): the web app reads `#tune=<Hz>&mode=<m>`, shows it and asks before it tunes, and never keys.
6. Commit each doc on its own, plain one-line messages, and push each.

## Leave alone

No code, no `web/*.js`, no licence files, no `STATUS.md`, no device. No copied passages from POTACAT's docs or code, no legal commentary. TX safety stays as written: nothing here keys the radio or loosens the TX range or a protection.

## Done when

Branch `plan-potacat` is pushed. Hand back at most 8 lines: each doc and section changed, with the new roadmap item's number.
