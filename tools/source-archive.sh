#!/usr/bin/env bash
# Usage: tools/source-archive.sh REF_MAIN REF_FORK OUTDIR
# Source archives for a release (GPLv3): `git archive` of this repository at REF_MAIN and of the UHSDR
# fork (uhsdr/) at REF_FORK, as OUTDIR/pmr171-open-source-<short>.tar.gz and OUTDIR/pmr171-uhsdr-<short>.tar.gz,
# and OUTDIR/SHA256SUMS for both. OUTDIR must be outside every repository. `git archive` leaves out
# everything gitignored; the script still fails if a file list holds a top-level vendor/ or swd/ path
# (tools/swd/ is our own committed tooling and is not that).
set -eu
[ $# -eq 3 ] || { echo "usage: $0 REF_MAIN REF_FORK OUTDIR" >&2; exit 2; }
ref_main=$1; ref_fork=$2; out=$3
ROOT=$(cd "$(dirname "$0")/.." && pwd)
FORK="$ROOT/uhsdr"
git -C "$ROOT" rev-parse --git-dir >/dev/null 2>&1 || { echo "not a repository: $ROOT" >&2; exit 2; }
git -C "$FORK" rev-parse --git-dir >/dev/null 2>&1 || { echo "the fork is missing at $FORK" >&2; exit 2; }
# OUTDIR is checked before it is made, at its nearest existing parent: no repository (worktree, fork
# or any other) may contain it.
case "$out" in /*) ;; *) out="$PWD/$out";; esac
up=$out; while [ ! -d "$up" ]; do up=$(dirname "$up"); done
up=$(cd "$up" && pwd -P)
if git -C "$up" rev-parse --git-dir >/dev/null 2>&1; then
  echo "refused: $out is inside a repository" >&2; exit 2
fi
mkdir -p "$out"
out=$(cd "$out" && pwd)
h_main=$(git -C "$ROOT" rev-parse --verify --short=10 "$ref_main^{commit}") || { echo "no such ref in this repository: $ref_main" >&2; exit 2; }
h_fork=$(git -C "$FORK" rev-parse --verify --short=10 "$ref_fork^{commit}") || { echo "no such ref in the fork: $ref_fork" >&2; exit 2; }
a_main="pmr171-open-source-$h_main"
a_fork="pmr171-uhsdr-$h_fork"
git -C "$ROOT" archive --format=tar.gz --prefix="$a_main/" -o "$out/$a_main.tar.gz" "$ref_main"
git -C "$FORK" archive --format=tar.gz --prefix="$a_fork/" -o "$out/$a_fork.tar.gz" "$ref_fork"
for f in "$a_main" "$a_fork"; do
  if tar -tzf "$out/$f.tar.gz" | grep -E '^[^/]+/(vendor|swd)/' >/dev/null; then
    echo "FAIL: $f.tar.gz holds a top-level vendor/ or swd/ path; archives removed" >&2
    rm -f "$out/$a_main.tar.gz" "$out/$a_fork.tar.gz"; exit 1
  fi
done
(cd "$out" && sha256sum "$a_main.tar.gz" "$a_fork.tar.gz" > SHA256SUMS)
echo "main $ref_main = $h_main, fork $ref_fork = $h_fork"
ls -l "$out"/*.tar.gz | awk '{print $5, $NF}'
cat "$out/SHA256SUMS"
