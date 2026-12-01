# ui-apps: the mockup's apps grid, SET, links, VSWR and linked screens on the radio

Agent: pmr171-dev, Opus high (code that runs on the radio, and the TX settings' rows). Call budget 55, hard (room for the checks run): about 8 for reading, 26 for code, tests and pictures, 5 for builds, the last 6 for the plan, docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 02:50 UTC by the coordinator; check it against `docs/reports/main-view.md` and `docs/reports/ui-keys.md` before starting. Building lane, both repositories. Third of four UI jobs (`docs/briefs/main-view.md` § After).

## Why

The owner, 1 Dec 2026, on the mockup (`docs/screen-mockup.html`): "I want it exactly as you showed me in the artifact. We will test from there". `main-view` and `ui-keys` give the main screen and its keys; this job adds the mockup's other screens.

## Read only

- `docs/screen-mockup.html`, by name: `vApps`, `APPS`, `APK`, `vApp`, `APPK`, `vSet`, `SETR`, `SETK`, `vLinks`, `LNK`, `vSwr`, `SWK`, `vLinked`, `C`.
- `docs/reports/ui-keys.md` (the key table by screen, the panels), `main-view.md`, `settings-fork.md`, `settings-link.md`, `oproto-fix.md` and `link-fixes.md` (who's in control, the accept and take-back), `tx-policy.md` (TX lock, TX range, region), `apps-trace.md` (the stock's apps).
- In the fork, by function: `drivers/pmr171/pmr171_menu_glue.c`, `pmr171_txpolicy_glue.[ch]`, the link glue's control state, the `ui-keys` screen table.

## What to do

1. **Apps grid:** the mockup's 14 apps in its order and layout; the arrows move, digits 1-9 and MENU open, hold MENU goes back. An app with code behind it on the radio opens it; one without opens the mockup's `vApp` page saying it isn't built yet, never a fake screen. A table in the report: each app, what's behind it (job and function) or not built.
2. **SET:** the mockup's rows (`SETR`) and keys (`SETK`), each row on the setting we already hold where there is one (screen sleep on AUTO-SLEEP, key beep, the step, TX lock, TX range, region), new config ids from `EEPROM_FIRST_UNUSED` up for the rest (key labels, linked view, apps shown, clock source). TX lock and TX range only set the values `firmware/txpolicy` reads; they open no path to TX, and every protection holds whatever they say. Host test: each row reads and sets its id, within its range.
3. **Links:** `vLinks` on the link glue's real state: each link, who holds control, accept and refuse on the radio, take back. Nothing here grants control without the press the link code already asks for.
4. **Linked view:** `vLinked` while a link holds control and the Linked view setting allows it; any key on the radio takes the screen back as the mockup does.
5. **VSWR:** `vSwr` drawn with its keys; the sweep transmits, so in this receive-only image its start does nothing and the key line says so. No TX call is reached.
6. **Pictures:** each screen, the mockup's and ours side by side as in `main-view`, every difference listed.
7. **Image H:** `tools/build-uhsdr.sh firmware-pmr171-rx`, copied to `build/flash/rx-<fork short sha>-m<main short sha>-apps.elf` in the main checkout, and a plan in `docs/device-runs.md`: the owner goes through each screen, each flash with their OK in the thread.
8. **Report** `docs/reports/ui-apps.md`, at most 40 lines: each item with its commits and tests, the app table, the new ids, the picture paths and differences, the warnings, the image, Next. Item 2's TX lock and range rows get an Opus xhigh read before image H is flashed: say so under Next.

## Leave alone

No device calls. No TX path beyond item 2's settings values, `firmware/expander/`, the band path. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!`, then wait on that pid in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). It runs `make -C firmware check test`, the panelsim check, the SWD tests, and `firmware-pmr171` then `firmware-pmr171-rx`, each build waiting its turn. If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass.

## Done when

Branch `ui-apps` is pushed in both repositories with the checks passing, and image H is in `build/flash/` (the worktrees and base commits are in the start message). Hand back at most 8 lines.
