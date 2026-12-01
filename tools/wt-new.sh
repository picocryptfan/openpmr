#!/usr/bin/env bash
# Make a job's worktrees as docs/working.md says: both repositories, the
# commit identity, the submodules and the reference ELFs, so no step is skipped.
# Usage: tools/wt-new.sh <job> [main base] [fork base]
set -euo pipefail
job=${1:?usage: tools/wt-new.sh <job> [main base] [fork base]}
mb=${2:-origin/master}
fb=${3:-origin/pmr171}
main=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
W=$HOME/Work/pmr171-wt/$job
cd "$main"
git fetch -q origin
git -C uhsdr fetch -q origin
git worktree add -q "$W" -b "$job" "$mb"
git -C uhsdr worktree add -q "$W/uhsdr" -b "$job" "$fb"
for d in "$W" "$W/uhsdr"; do
  git -C "$d" config user.name trashphyer
  git -C "$d" config user.email trashphyer@pm.me
done
git -C "$W" -c protocol.file.allow=always submodule update --init -q
mkdir -p "$W/build/uhsdr"
cp build/uhsdr/fw-i40h7.elf build/uhsdr/fw-i40h7-pmr171.elf "$W/build/uhsdr/"
echo "$job: main $(git -C "$W" rev-parse --short HEAD), fork $(git -C "$W/uhsdr" rev-parse --short=8 HEAD)," \
  "submodules in $(git -C "$W" submodule status | grep -c '^ ')/2, ELFs $(ls "$W/build/uhsdr" | wc -l)"
