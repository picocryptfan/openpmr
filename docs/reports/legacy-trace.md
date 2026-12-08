# legacy-trace: what the last purge jobs need (read only)

Plan: `docs/legacy-purge-next.md`. Main b14c0d13, fork 252f2c12; no code change, no build, no radio.

- H3: the PA temperature is already ours (`firmware/meters`, `firmware/txprotect`, fan, app); only its 80 ms read call sits in UHSDR's `STATE_VOLTAGE`. UHSDR's part is the LO temperature (MCP9801, SoftTcxo), absent on the PMR-171; its boot probe uses `hi2c1`, whose pins PB6/PB7 are the Bluetooth USART here (guess: before the BT glue takes them back). Four steps, each with a test.
- N1: 243 menu items still reachable; not yet in the settings table: groups 7 (8 ids), 8 (3), 9 (8), 10 (16), 11 (info). Three move jobs, then `menu-out`.
- D7: brief and code differ: `rxpanel` is the receive controls table, not a renderer; a new `firmware/scope` is needed. Three jobs.
- D4: seven `GL_Font*` tables; the font job comes after `menu-out` and `scope-out`, starting from an `nm` list.
