# apps-state: where each built-in app stands, and the order to build the rest

Agent: pmr171-dev, Sonnet (docs). Call budget 25, hard: 18 for reading, 7 for the report. Never guess (a hard rule since 8 Dec 2026): a state comes from the code, a report or a test record, named; what you can't settle is said to be not known. Written 8 Dec 2026 21:31 UTC by the coordinator.

## Why

The owner, 8 Dec 2026 21:31 UTC: "Can you keep working on built in apps for now?" Before more app jobs start, one page that says where every on-radio app stands.

## Read (by search and ranges, never whole long files)

`firmware/uiapps/uiapps.c` (the Apps grid: `ua_apps`), `docs/reports/apps-trace.md` (the stock's apps: DMR, A-CALL, DIR, NETWORK, FHSS, MESSAGE, MUSIC, VSWR, APRS, RADIO, SET, ABOUT), `docs/roadmap.md` items 36-50 and 77, `docs/coverage.md` (its rows for apps), `README.md` "What works" and "Built, not yet checked", and the reports each points to (`docs/reports/broadcast-fm.md`, `fm-fixes.md`, `scan-memories.md`, `scan-fix.md`, `cw-text.md`, `ui-apps.md`). Check a report's "Next" against the code (`git log --oneline -3 -- <path>`, a grep for the glue in `uhsdr/mchf-eclipse/drivers/pmr171/`): reports go stale.

## Answer

For each stock app and each grid tile, and roadmap items 36-50 and 77: its state (not built; built and host-tested; in the image, not yet seen on the radio; seen working on the radio), whether it can be reached from the screen (which tile or key), its files, what's left, the size of the next job (small, medium, large), and what it waits on (a hardware unknown, storage, Bluetooth, the owner). A-CALL is being built beside you: list it as "in progress" only. Then a recommended order for the next built-in app jobs, by value to the owner's goal (`CLAUDE.md`'s "100% from either a phone or laptop" and the stock apps "kept and improved") and by size.

## Deliver

`docs/reports/apps-state.md`, at most 50 lines: one table, then the order with a line of reason each. Commit and push on `apps-state`. No code changes, no builds, no device. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Hand back at most 4 lines.
