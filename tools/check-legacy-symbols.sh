#!/usr/bin/env bash
# Fails when a symbol named in tools/legacy-symbols.txt is linked into the PMR-171 image: old UHSDR
# code we removed must not come back by any route (a merge that drops an #ifdef, a new call from
# glue, a file put back in the build), nor the C library's strtod and double pow, log and log10
# (their last part, L1). Names are matched whole, after dropping a GCC/LTO suffix
# (.lto_priv.0, .part.0, .isra.0, .constprop.0), so a static that LTO renamed is still caught.
# Usage: tools/check-legacy-symbols.sh ELF [LIST]. PMR171_CHECK_NM overrides nm (for its own test).
set -u -o pipefail
elf=${1:?usage: tools/check-legacy-symbols.sh ELF [LIST]}
list=${2:-$(dirname "$0")/legacy-symbols.txt}
nm=${PMR171_CHECK_NM:-arm-none-eabi-nm}
[ -r "$elf" ] || { echo "legacy check FAIL: cannot read $elf"; exit 1; }
want=$(grep -vE '^[[:space:]]*(#|$)' "$list" | awk '{print $1}' | sort -u) || { echo "legacy check FAIL: empty list $list"; exit 1; }
names=$($nm "$elf" | awk '{print $NF}') || { echo "legacy check FAIL: nm failed on $elf"; exit 1; }
[ -n "$names" ] || { echo "legacy check FAIL: no symbols in $elf"; exit 1; }
bad=$(awk 'NR==FNR { w[$1] = 1; next } { s = $1; sub(/(\.(lto_priv|part|isra|constprop|cold)(\.[0-9]+)?)+$/, "", s); if (s in w) print $1 }' \
      <(printf '%s\n' "$want") <(printf '%s\n' "$names") | sort -u)
n=$(printf '%s\n' "$want" | grep -c .)
if [ -n "$bad" ]; then
  echo "legacy check FAIL: $(printf '%s\n' "$bad" | grep -c .) of the $n listed symbols are linked:"
  printf '%s\n' "$bad" | head -40 | sed 's/^/  /'
  exit 1
fi
echo "legacy check ok: none of the $n listed symbols is linked"
