# Report: app-replug (#95), carry onto base 3155ab50 (22 Dec 2026, brief `carry-g.md`)

- `10be754c` merges base 3155ab50 (clean). `525e7725` merges #78's approved head 117d8eab: `closed()` keeps #78's TX
  ends and its `had` (control held as the link dropped) with #95's `again`; #95's rejoin call now passes `had` and
  says "Control asked for again" when it was.
- `ff2d5e96` merges #290's approved head 9e14e772. relink.js: #95's rejoin (comeBack, then a new try on each replug,
  until Disconnect) with the chain's rule: back, it asks for control again only when it was held ('asked'), and after
  a stock write (`hold()`) it tries nothing ('none'). The api keeps both sides: `hold`, `free`, `isHeld`, `once`,
  `userTakes`. app.js: the buttons go through `userTakes`; Connect calls `R.free()` first.
- `4ab3a4fa` (#291's 12abf367) and `4470e522` (#66's 145b00eb) merge clean.
- `2763a099`: relink.test.js takes the chain's two tests for the kept rule (held control: 'asked', asked once;
  control already given: 'asked', not asked twice) in place of #95's "control not asked" pair.
- publish-firmware.sh's unsigned note is kept from #95.
- Web tests on `2763a099`: 527 tests, 525 pass, 2 fail (relink 18 pass): nav's
  "fw-notice in exactly one view" (passes on the chain head b7bdb8ac, so a member not merged here places it) and
  settings-table up to date (fails on the chain head too; #77's carry makes the table again).
