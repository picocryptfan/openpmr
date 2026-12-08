# dev-folder (8 Dec 2026)

Moved
- docs/hidden-settings.md -> development/hidden-settings.md. References fixed: firmware/Makefile 547-548, tools/settings-rows-check.py 204-206, CLAUDE.md 25 (own commit). docs/hardware-unknowns.md:31 names it without a path; left.
- tools/hw-dump -> development/hw-dump; CONTRIBUTING-HARDWARE.md -> development/hw-dump/README.md; docs/hw-dump-design.md -> development/hw-dump/design.md. Paths fixed in hw_dump.py (docstring, one message), test_hw_dump.py (stand-in and run.py paths, README path), design.md, the guide, the issue template and a comment in tools/swd/standin_openocd.py. design.md said the guide is "at the top of the repository"; now "in this folder".
- New development/README.md (27 lines); one line added to README.md under "Recovery and development: SWD".
- Left as history: docs/reports/, docs/briefs/, and STATUS.md mentions.

Checks (before -> after)
- pytest -q development/hw-dump + tools/swd/test_run.py: 273 passed -> 273 passed. No Makefile or script runs it; I ran it by hand (about 6 min).
- tools/settings-rows-check.py: rc 0, "110 rows of §1, 248 table rows, 270 UHSDR menu entries left, 0 failing" -> same.
- make check-rows (firmware): rc 0, both negatives print -> same; its messages name the new path.
- git grep for the old paths outside reports, briefs and STATUS.md: none left.
- Not run: the full merge check (coordinator).

Next: coordinator merge check; STATUS.md still names old paths (left alone as told).
