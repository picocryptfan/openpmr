# legacy-guard: the guard against old UHSDR code, and the first deletions

Brief `docs/briefs/legacy-guard.md`. Main `legacy-guard`, fork `legacy-guard` (base main feec6d8e, fork 04e75e15).

- Guard (4121e62f): `tools/check-legacy-symbols.sh` + `tools/legacy-symbols.txt`, run by `build-uhsdr.sh` after the layout check (firmware-pmr171 and -rx); `legacyneg` checks it names a listed global and static in `tools/legacy-negtest/listed.c` and fails when nm fails. On the image built before the deletions it fails: 26 of 40 listed symbols linked.
- Fork deletions: M1 fcc94949, K4 a262866e, H1 fbae3e36, H2 532f869a, D5 e4f7ed1b.

Next: the build with the new check, panelsim, `make -C firmware check test`.
