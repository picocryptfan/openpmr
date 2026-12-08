# nor-photos: is the SPI NOR flash fitted on the board? From the photos

Agent: pmr171-dev, Sonnet. Call budget 22, hard. Never guess (a hard rule since 8 Dec 2026): what a photo can't show is written as not known, with what would settle it.

Worktree `/home/user/Work/pmr171-wt/hw-unknowns`, branch `hw-unknowns` (main 354bec60).

Why: our firmware's read of the 25-series NOR flash (SPI2, select PG3) got 00 from every read command at two speeds on 8 Dec 2026 (05:47 UTC), with no failed transfer; the data-in line PI2 has a pull-down, so nothing drove it. The stock's own NOR read routine skips any real read (`docs/reports/nor-flash.md` Part 3), and the chip is known only from the stock's code (`docs/reports/board-chips.md`: strings `W25Q`, `GD25Q`). So the chip may not be fitted.

Look at every photo in `~/Work/pmr171-re/vendor/board-photos/` and `~/Work/pmr171-re/vendor/board-photos/online/` (read `online/sources.txt` first; one Read per photo, no more). For each: which board and side it shows, and whether an 8-pin SOIC, WSON or USON part is visible with a marking like 25Q, W25, GD25, XM25, BY25, or an empty 8-pin footprint near the MCU or the SPI2 lines. Name each candidate by photo file and where in the photo, with its marking as legible or "not legible".

Add row 46 to `docs/hardware-unknowns.md` (table A or C, whichever fits; same columns): what the device read and the photos show, what's not known, and the cheapest way to settle it (an owner's close photo of a named spot, or a stock sitting). Never copy a photo into the repository. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Commit and push. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
