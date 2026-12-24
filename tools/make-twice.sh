#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds every host test binary of firmware/Makefile twice in one folder and fails on any
# difference: a build that fails, a binary the second make didn't rebuild, or one that isn't
# byte for byte the same. The second make is told (make -W, nothing in the tree is touched)
# that every file only the dependency files name has changed: the headers, and the .c files
# a test includes. A later make with nothing changed must then have nothing to compile.
# --lines builds nothing (seconds, not minutes): once the tests are built, it compares every
# compile command Make would run with the dependency files read and without them. They must be
# the same: what only a dependency file names never reaches the compiler. tools/merge-check.sh
# runs this one after the firmware tests, as the full check costs a second build of every test.
#   usage: tools/make-twice.sh [--lines | -j N] [build/test_x ...]   (default: -j3, every build/test_*)
# Prints counts and the failing names; the logs are firmware/build/twice-1.log to -3.log.
set -uo pipefail
lines=0; [ "${1:-}" = --lines ] && { lines=1; shift; }
j=3; [ "${1:-}" = -j ] && { j=$2; shift 2; }
cd "$(dirname "$0")/../firmware" || exit 2
if [ $# -gt 0 ]; then t=("$@")
else
  mapfile -t t < <(make -pnrR test 2>/dev/null | grep -oE '^build/test_[A-Za-z0-9_]+:' | tr -d : | sort -u)
fi
[ ${#t[@]} -gt 0 ] || { echo "make-twice: FAIL, no test targets found"; exit 1; }
mkdir -p build; bad=0
fail() { bad=1; echo "make-twice: FAIL, $1"; }
errs() { grep -aE 'error:|multiple definition|\*\*\*' "$1" | head -8 | cut -c1-200; }

if [ $lines -eq 1 ]; then
  all=${#t[@]}; have=(); nod=(); for b in "${t[@]}"; do [ -e "$b" ] || continue; have+=("$b"); [ -s "$b.d" ] || nod+=("$b"); done
  t=("${have[@]}"); [ ${#t[@]} -gt 0 ] || { fail "no test binary is built: make test first"; exit 1; }
  [ ${#nod[@]} -eq 0 ] || { fail "no dependency file: ${nod[*]}"; exit 1; }
  # headers in $^ are dropped by tools/ccdep.sh, so they don't count here
  cmds() { make -n -B "$@" "${t[@]}" 2>build/twice-n.log | grep -F tools/ccdep.sh | sed -E 's/ [^ ]+\.h( |$)/ /g; s/ [^ ]+\.h( |$)/ /g; s/ +/ /g; s/ $//' | sort -u; }
  with=$(cmds) || { fail "make -n"; errs build/twice-n.log; exit 1; }
  without=$(cmds DEP_D=) || { fail "make -n without the dependency files"; errs build/twice-n.log; exit 1; }
  c=$(grep -c . <<<"$without")
  [ "$c" -ge ${#t[@]} ] || { fail "$c compile commands for ${#t[@]} test binaries"; exit 1; }
  d=$(comm -23 <(echo "$with") <(echo "$without") | grep -oE -- '-o [^ ]+' | cut -c4- | sort -u | tr '\n' ' ')
  [ "$with" = "$without" ] || { fail "a dependency file changes the compile command of: $d"; exit 1; }
  echo "make-twice: OK, $c compile commands, the same with and without the dependency files (${#t[@]} of $all test binaries built here)"; exit 0
fi

make -k -s -j"$j" "${t[@]}" >build/twice-1.log 2>&1 || { fail "the first make"; errs build/twice-1.log; exit 1; }
one=$(sha256sum "${t[@]}") || { fail "a binary is missing after the first make"; exit 1; }

nod=(); w=()
for b in "${t[@]}"; do [ -s "$b.d" ] || nod+=("$b"); done
[ ${#nod[@]} -eq 0 ] || fail "no dependency file: ${nod[*]}"
# the empty rules at the end of each .d name every file its compile read
mapfile -t w < <(for b in "${t[@]}"; do cat "$b.d" 2>/dev/null; done | sed -n 's/^\([^ :]*\):$/-W\n\1/p' | awk '$0=="-W"{next} !s[$0]++{print "-W"; print}')
touch build/twice.stamp
make -k -s -j"$j" "${w[@]}" "${t[@]}" >build/twice-2.log 2>&1 || { fail "the second make"; errs build/twice-2.log; }
old=(); for b in "${t[@]}"; do [ "$b" -nt build/twice.stamp ] || old+=("$b"); done
[ ${#old[@]} -eq 0 ] || fail "not rebuilt by the second make: ${old[*]}"
diff=$(diff <(echo "$one") <(sha256sum "${t[@]}" 2>/dev/null) | sed -n 's/^< [0-9a-f]*  //p' | tr '\n' ' ')
[ -z "$diff" ] || fail "different after the second make: $diff"

touch build/twice.stamp
make -k -s -j"$j" "${t[@]}" >build/twice-3.log 2>&1 || { fail "the third make"; errs build/twice-3.log; }
new=(); for b in "${t[@]}"; do [ "$b" -nt build/twice.stamp ] && new+=("$b"); done
[ ${#new[@]} -eq 0 ] || fail "rebuilt with nothing changed: ${new[*]}"
[ $bad -eq 0 ] && echo "make-twice: OK, ${#t[@]} test binaries built twice, the same both times"
exit $bad
