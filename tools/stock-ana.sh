#!/bin/bash
# stock-ana.sh CMDS...: runs ~/Work/pmr171-re/tools/ana.py (its header lists the commands: func, around, callers,
# callees, xref, const, jt, str, who; ';'-joined or one per argument) on the stock app from the SWD backup: the
# flash dump from offset 0x20000, linked at 0x08020000. Not on vendor/.../FW-NEW.bin, which differs from the radio.
# ana.py reads vendor/PMR-171/FW-NEW.bin and work/fw_cache.pkl under its working folder, so the app copy and the
# cache live in $STOCK_ANA_DIR (default ~/Work/pmr171-ana), outside every repository: never commit or quote them.
# The first run builds the cache (about 25 s). One job at a time per folder: a second job sets its own STOCK_ANA_DIR.
set -euo pipefail
D=${STOCK_ANA_DIR:-$HOME/Work/pmr171-ana}
dump=$(ls "$HOME"/Work/pmr171-re/swd/dump-*/flash_2M.bin | head -1)
mkdir -p "$D/vendor/PMR-171" "$D/work"
app="$D/vendor/PMR-171/FW-NEW.bin"
if [ ! -s "$app" ] || [ "$dump" -nt "$app" ]; then
  dd if="$dump" of="$app" bs=4096 skip=32 status=none
  rm -f "$D/work/fw_cache.pkl"
fi
cd "$D"
exec "$HOME/Work/.venv/bin/python" -I "$HOME/Work/pmr171-re/tools/ana.py" "$@"
