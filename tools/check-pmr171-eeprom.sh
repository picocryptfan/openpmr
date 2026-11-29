#!/usr/bin/env bash
# Check that a PMR-171 firmware ELF can't write the serial EEPROM, which holds the
# unit's factory calibration (docs/reports/calib-format.md). With -DPMR171_BOARD the
# fork compiles out every EEPROM writer (uhsdr misc/serial_eeprom.c, config_storage.c).
# Fails unless:
# 1. the pmr171_eeprom_guard table is in the image ('EEro', then 0 write paths);
# 2. no EEPROM writer's name is anywhere in the image: not as a symbol (nm, with
#    .constprop/.isra/.part/.lto_priv cut off), not as a DW_AT_name or linkage name in
#    the debug info, which names functions that LTO inlined into their callers too,
#    and not as a whole string. Names come from nm and objdump, not a string search
#    alone: the linker shares string tails, so a writer named as the tail of a longer
#    name (X_SerialEEPROM_Detect) is stored only inside it.
# 3. the pmr171_softi2c_guard table is in the image ('SI2r', the refused range
#    0x50-0x57, at most 2 address bytes on a read), and so are the names of the
#    expander bus's calls and its refusal (firmware/softi2c: softi2c_refused, which
#    both calls run before touching the bus), so the bus the EEPROM sits on has the
#    refusal at the bus itself.
# So it needs an ELF built with debug info (the fork builds with -g3).
# Negative tests: it fails on the upstream OVI40 ELF (build/uhsdr/fw-i40h7.elf), and
# check 2 fails on tools/eeprom-negtest/tail_writer.c (a writer named as a tail).
# Usage: tools/check-pmr171-eeprom.sh <elf>
set -u
elf=${1:?usage: $0 <elf>}
[ -r "$elf" ] || { echo "eeprom: cannot read $elf"; exit 2; }
# PMR171_CHECK_NM and PMR171_CHECK_OBJDUMP: other tools, for the negative tests only
OBJDUMP=${PMR171_CHECK_OBJDUMP:-arm-none-eabi-objdump} NM=${PMR171_CHECK_NM:-arm-none-eabi-nm}
command -v $OBJDUMP >/dev/null || { echo "eeprom: $OBJDUMP not found"; exit 2; }
WRITERS="SerialEEPROM_24Cxx_Write SerialEEPROM_24Cxx_WriteBulk SerialEEPROM_WriteVariable
 SerialEEPROM_UpdateVariable SerialEEPROM_Set_UseStateInSignature SerialEEPROM_Detect
 SerialEEPROM_24Cxx_DetectProbeHardware SerialEEPROM_Clear_Variable SerialEEPROM_Clear_AllVariables
 SerialEEPROM_Clear_Signature ConfigStorage_CopyFlash2Serial ConfigStorage_CopyRAMCache2Serial
 ConfigStorage_CopyArray2Serial"
fail=0
bad() { echo "eeprom FAIL: $*"; fail=1; }

# 1. the guard table: its symbol, 8 bytes, 'EEro' and 0
g=$($NM -S "$elf" | awk '$4 == "pmr171_eeprom_guard" { print $1, $2 }')
if [ -z "$g" ]; then
  bad "no pmr171_eeprom_guard table (built without -DPMR171_BOARD?)"
else
  read -r addr sz <<<"$g"
  w=$($OBJDUMP -s --start-address=$((0x$addr)) --stop-address=$((0x$addr + 8)) "$elf" 2>/dev/null |
      awk '/^ [0-9a-f]+ / { print $2 $3 }')
  [ $((0x$sz)) -eq 8 ] && [ "$w" = "4545726f00000000" ] || bad "pmr171_eeprom_guard is not 'EEro', 0 write paths"
fi

# 2. no writer's name in the symbols or the debug info
$OBJDUMP -h "$elf" | grep -q ' \.debug_info ' || bad "no debug info: inlined writers can't be ruled out"
found=$(python3 -I - "$elf" "$NM" "$OBJDUMP" $WRITERS <<'PY'
import re, subprocess, sys
elf, nm, od, writers = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
names, dnames = set(), set()
try:
    out = subprocess.run([nm, "--defined-only", elf], capture_output=True, text=True, check=True).stdout
except (OSError, subprocess.CalledProcessError) as e:
    sys.exit("nm failed: %s" % e)
for l in out.splitlines():
    p = l.split()
    if len(p) >= 3:
        names.add(p[-1].split(".")[0])
if not names:
    sys.exit("nm gave no names")
dw = subprocess.Popen([od, "--dwarf=info", elf], stdout=subprocess.PIPE, text=True, errors="replace")
pat = re.compile(r"DW_AT_(?:name|linkage_name|MIPS_linkage_name)\s*:\s*(?:\([^)]*\):\s*)?(\S+)")
for l in dw.stdout:
    if "_name" in l:
        m = pat.search(l)
        if m:
            dnames.add(m.group(1).split(".")[0])
if dw.wait() != 0:
    sys.exit("objdump --dwarf=info failed: exit %d" % dw.returncode)
if not dnames:
    sys.exit("objdump gave no debug-info names")
names |= dnames
data = open(elf, "rb").read()
print(" ".join(n for n in writers if n in names or b"\0" + n.encode() + b"\0" in data))
PY
) || { bad "check 2 could not read the names (the tool's exit code or an empty name set)"; found=; }
[ -z "$found" ] || bad "EEPROM writers in the image: $found"

# 3. the soft I2C refusal: its table and its names
g=$($NM -S "$elf" | awk '$4 == "pmr171_softi2c_guard" { print $1, $2 }')
if [ -z "$g" ]; then
  bad "no pmr171_softi2c_guard table (no expander bus?)"
else
  read -r addr sz <<<"$g"
  w=$($OBJDUMP -s --start-address=$((0x$addr)) --stop-address=$((0x$addr + 8)) "$elf" 2>/dev/null |
      awk '/^ [0-9a-f]+ / { print $2 $3 }')
  [ $((0x$sz)) -eq 8 ] && [ "$w" = "5349327250570200" ] || bad "pmr171_softi2c_guard is not 'SI2r', 0x50-0x57, 2"
fi
BUSCALLS="softi2c_refused softi2c_write softi2c_write_read"
missing=$(python3 -I - "$elf" $BUSCALLS <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
print(" ".join(n for n in sys.argv[2:] if b"\0" + n.encode() + b"\0" not in data))
PY
)
[ -z "$missing" ] || bad "soft I2C refusal not in the image: $missing"

# 4. the calibration import's read path: every function reachable by direct calls
# from Pmr171EepromCal_Import must include the EEPROM read and none of the writers
# or softi2c_write (the bus's only write call). Indirect calls (the bus's pin
# hooks, the flash driver's) are counted, not followed. A data-dependent
# softi2c_write added to Pmr171I2c_EepromRead makes it fail (run once, not kept).
walk=$(python3 -I - "$elf" "$NM" "$OBJDUMP" softi2c_write $WRITERS <<'PY'
import re, subprocess, sys
elf, nm, od, forbidden = sys.argv[1], sys.argv[2], sys.argv[3], set(sys.argv[4:])
syms = {}
for l in subprocess.run([nm, "-S", "--defined-only", elf], capture_output=True, text=True).stdout.splitlines():
    p = l.split()
    if len(p) == 4 and p[2] in "tTwW":
        syms[int(p[0], 16) & ~1] = (int(p[1], 16), p[3].split(".")[0])
names = {n: a for a, (s, n) in syms.items()}
if "Pmr171EepromCal_Import" not in names:
    print("FAIL no Pmr171EepromCal_Import"); sys.exit()
todo, seen, ind = [names["Pmr171EepromCal_Import"]], set(), 0
while todo and len(seen) < 400:
    a = todo.pop()
    if a in seen or a not in syms:
        continue
    seen.add(a)
    out = subprocess.run([od, "-d", "--no-show-raw-insn", "--start-address=%d" % a,
                          "--stop-address=%d" % (a + syms[a][0]), elf], capture_output=True, text=True).stdout
    for m in re.finditer(r"\t(bl|b\.w|blx|b)(?:\.n)?\s+([0-9a-f]+) <", out):
        t = int(m.group(2), 16) & ~1
        if t in syms and t != a:
            todo.append(t)
    ind += len(re.findall(r"\tblx\s+r", out))
reached = {syms[a][1] for a in seen}
bad = sorted(reached & forbidden)
if bad:
    print("FAIL writes reachable: " + " ".join(bad))
elif "Pmr171I2c_EepromRead" not in reached:
    print("FAIL Pmr171I2c_EepromRead not reached")
else:
    print("ok %d functions, %d indirect calls" % (len(seen), ind))
PY
)
case "$walk" in
  ok*) walkmsg=", import read path ${walk#ok } with no write call" ;;
  *) bad "calibration import: ${walk#FAIL }"; walkmsg= ;;
esac

[ $fail -eq 0 ] && echo "eeprom ok: guard table in place, none of $(echo $WRITERS | wc -w) EEPROM writers in the symbols or debug info, soft I2C refusal in place$walkmsg"
exit $fail
