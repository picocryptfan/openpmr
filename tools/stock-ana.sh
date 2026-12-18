#!/bin/bash
# stock-ana.sh CMDS...: runs $STOCK_RE_DIR/tools/ana.py (default ~/Work/pmr171-re; the venv is $OPENPMR_VENV, default ~/Work/.venv) (its header lists the commands: func, around, callers,
# callees, xref, const, jt, str, who; ';'-joined or one per argument) on the stock app from the SWD backup: the
# flash dump from offset 0x20000, linked at 0x08020000. Not on vendor/.../FW-NEW.bin, which differs from the radio.
# STOCK_ANA_PART=boot reads the bootloader instead: the dump's first 128 KB (sector 0), linked at 0x08000000.
# ana.py reads vendor/PMR-171/FW-NEW.bin and work/fw_cache.pkl under its working folder, so the image copy and the
# cache live in $STOCK_ANA_DIR (default ~/Work/pmr171-ana, or ~/Work/pmr171-ana-boot for the bootloader), outside
# every repository: never commit or quote them. The first run builds the cache (about 25 s for the app). One job
# at a time per folder: a second job sets its own STOCK_ANA_DIR.
# Call-graph queries (tools/stockana/graph.py, its header says more): `stock-ana.sh reach ROOT... [--fn ADDR...]`,
# `stock-ana.sh path ROOT TARGET...`, `stock-ana.sh listing OUT` (OUT outside every repository), `stock-ana.sh cases
# ADDR...` (a switch in table order: read case and row numbers from it, never from jt, which sorts the targets).
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
re=${STOCK_RE_DIR:-$HOME/Work/pmr171-re}
py=${OPENPMR_VENV:-$HOME/Work/.venv}/bin/python
part=${STOCK_ANA_PART:-app}
case "$part" in
  app)  D=${STOCK_ANA_DIR:-$HOME/Work/pmr171-ana};      dd_args=(skip=32);  base=0x08020000 ;;
  boot) D=${STOCK_ANA_DIR:-$HOME/Work/pmr171-ana-boot}; dd_args=(count=32); base=0x08000000 ;;
  *) echo "STOCK_ANA_PART is app or boot" >&2; exit 2 ;;
esac
dump=$(ls "$re"/swd/dump-*/flash_2M.bin | head -1)
mkdir -p "$D/vendor/PMR-171" "$D/work"
img="$D/vendor/PMR-171/FW-NEW.bin"
if [ ! -s "$img" ] || [ "$dump" -nt "$img" ]; then
  dd if="$dump" of="$img" bs=4096 "${dd_args[@]}" status=none
  rm -f "$D/work/fw_cache.pkl"
fi
cd "$D"
tools="$re/tools"
case "${1:-}" in
  reach|path|listing|cases)
    [ -s work/fw_cache.pkl ] || "$here/stock-ana.sh" "func $base" >/dev/null
    exec "$py" -I "$here/stockana/graph.py" "$tools" "$D/work/fw_cache.pkl" "$img" "$base" "$@" ;;
esac
exec "$py" -I -c '
import sys, runpy
tools, base = sys.argv[1], int(sys.argv[2], 16)
sys.path.insert(0, tools)
import fw_disasm as FD
FD.BASE = base
FD.FW.__init__.__defaults__ = (FD.IMG, base)
sys.argv = [tools + "/ana.py"] + sys.argv[3:]
runpy.run_path(tools + "/ana.py", run_name="__main__")
' "$tools" "$base" "$@"
