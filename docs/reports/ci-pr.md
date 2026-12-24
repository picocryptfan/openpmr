# ci-pr: GitHub Actions checks on every pull request (issue #9)

Brief: `ci-pr` (22 Dec 2026). Branch `ci-pr`, worktree `~/Work/pmr171-wt/ci-pr`, from master 9dbee000. Draft PR #303.

## What it adds
- `.github/workflows/pr-checks.yml` (a6db2fb84; panelsim fix in the commit after it), on `pull_request`,
  `permissions: contents: read`, four parallel jobs: host-tests, panelsim, firmware-image (Arch Linux container,
  every package from the Arch Linux Archive of 2026/09/10, image `archlinux:base-20260906.0.587075`) and
  public-tree (the runner itself).
- `tools/ci-step.sh`: runs one step, full log in `build/ci/`, one summary line plus failing lines on the job page.
- `tools/capped.sh`: when `systemctl --user` doesn't answer, `ulimit -v` and no core files; otherwise unchanged
  (checked here: the systemd path still runs; with the bus hidden, the fallback set v=1536000 c=0 for 1500M).
- CODEOWNERS (f54b81568): `/.github/workflows/` and `/tools/ci-step.sh` for @picocryptfan only, as the brief says.

## Defaults chosen
- Archive day 2026/09/10: this machine installed arm-none-eabi-gcc 16.2.0-1 on 10 Sep 2026; the archive
  holds gcc, binutils 2.47-1 and newlib 4.6.0.20260123-1 on that day (HTTP 200 each, checked 22 Dec 2026).
- The toolchain check fails the panelsim and firmware-image jobs on any difference from the pin.
- Browser checks and panelsim run under `timeout` only: a 4G `ulimit -v` stops Chromium at its start (it dumped
  core once on this machine, 22 Dec 2026) and stops qemu-arm-static ("Unable to find a guest_base", run 1).
  Chromium runs as root in the container through a `--no-sandbox` wrapper.
- Not in CI: the cargo tests, the other images (both, boot, negtest, rx), the ELF lane's host checks and the
  app-size comparison: the brief's list is host tests, firmware-pmr171 and the public-tree check.

## Results on GitHub, run 1 (51012882699, on 8d5aa0eae merged with master)
- firmware-image: green. `toolchain: ok (19 entries)`: a clean install from the archive matches every hash in
  tools/toolchain.txt. `firmware-pmr171 rc=0`, bool order 208 files 0 failing; warnings 36 (baseline 37).
- public-tree: green.
- panelsim: failed, 0 of 10 main scenes: qemu under the capped.sh address-space cap (fixed in the next commit).
- host-tests: failed. Green: firmware hamlib (33 of 33), txtick check, txtick tests (53), pmr171 tests (130),
  web tests, web page load, mockup render. Failed:
  - firmware check and test: `Makefile:530: build/codec2-host/src/libcodec2.a] Error 127`, a command not found;
    cmake added to the packages in the last commit (not yet seen to pass).
  - swd tests: 1 failed, 365 passed, 24 skipped: `test_run.py::test_watch_encoder_reversals_and_short_detents`,
    "the watch loop didn't start: no error line from openocd" (cause not known; openocd isn't installed there).
  - web layout: 40 new failures in 160 cases of 20 views (cause not known; fonts on the runner not checked).
  - web smoke: 1 failed, "the radio's menu reads into the Settings view" (cause not known).

## Run 2 (51014695681, on 25c04e303) and fixes (ci-pr-2)
- panelsim green (3 min); firmware-image green (2 min); public-tree green. host-tests failed (11 min):
  firmware check and test now green (cmake); swd 1 failed, 365 passed, 24 skipped; web tests 348 passed;
  web layout 40 new failures, as run 1; web smoke 1 failed, as run 1.
- swd: the failing test lacked `@need_jimsh`: the stand-in openocd runs watch's Tcl in jimsh, which the
  runner lacks, so it printed no error line. It now skips like the 16 other jimsh tests (fd90a1591). The
  dependency is jimsh, not openocd: the test never calls a real openocd.
- web layout: all 40 are 1366x768 at 16 px, "strip 132 px tall, over 90": the strip's text wraps. The
  runner had ttf-liberation and adwaita-fonts only; the merge-check machine maps system-ui and sans-serif
  to Liberation Sans and monospace and ui-monospace to JetBrainsMono Nerd Font (its fontconfig). CI now
  installs ttf-jetbrains-mono-nerd 3.5.1-2, noto-fonts and noto-fonts-emoji, and the same mapping
  (`tools/ci-fonts.conf`), printing what fc-match resolves (8a0710218). Not yet seen to pass.
  Chromium: the runner has 152.0.7977.82 (the 2026/09/10 archive); this machine has 155.0.8059.84 since
  26 Oct 2026. Left at 152 until the fonts are seen to settle it or not.
- web smoke: left out of CI (`if: false`) until #250 (batch 3) regenerates `web/settings-table.js`; its
  Settings read fails on master too, 68 settings against 48 expected (8a0710218).

## Run 3 (51016847639, on 42cebf6e2)
- All four jobs green: host-tests 10.8 min, panelsim 3.4 min, firmware-image 2.4 min, public-tree
  11 s. The runner resolved system-ui and sans-serif to Liberation Sans and ui-monospace to JetBrainsMono
  Nerd Font, and the layout check passed with Chromium 152, so the fonts were the cause.

## Pins (Aram's notes on #303, 22 Dec)
- The container is pinned by tag and digest: `archlinux:base-20260906.0.587075@sha256:b944cc65c5f28665dfd5fdbf5ed2997c88f5bb4a0aefac7ee8a7ef01893e5ed9`,
  the digest the "Initialize containers" step of run 3 printed. How to update it is in the workflow's header.
- Every package but one comes from the dated Arch Linux Archive snapshot. The exception, the JetBrains Mono
  Nerd font, is now downloaded by exact file name and checked against a SHA-256 (501bc632...376edd) before
  `pacman -U`; the hash is from the archive's file, not from a run.
- Left to the owners: a second code owner on workflows. After #250: web smoke back on.

## Next
The coordinator: review and merge #303. Turn web smoke back on (`if: ${{ !cancelled() }}`) when #250 merges.
