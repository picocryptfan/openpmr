# js8-host: JS8 on the radio alone, host-tested

Brief `docs/briefs/js8-host.md`, branch `js8-host` from master d879a81. Host only. Running record.

## Commits

- Submodule `firmware/third_party/js8call`: see below.

## Submodule

`https://github.com/js8call/js8call.git`, tag `v2.3.1` (fd721e8b, 27 Jun 2025), the newest of its tags (v2.3.0, v2.3.1 after v2.2.0-ga; the old bitbucket repository stops at v2.2.0-ga). Licence: GPLv3 (`COPYING`), the same as ours. Nothing changed inside it; the tables are generated from it at build time by `tools/js8/gen_tables.py` into `firmware/build/`.

Next: the modem in `firmware/js8/`.
