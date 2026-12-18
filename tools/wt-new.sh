#!/usr/bin/env bash
# Make a job's worktree as docs/working.md says: the worktree and its branch, the
# commit identity, the submodules and the reference ELFs, so no step is skipped.
# uhsdr/ is part of this repository (issue #2), so one worktree holds it all.
# Usage: tools/wt-new.sh <job> [base]
set -euo pipefail
job=${1:?usage: tools/wt-new.sh <job> [base]}
[ $# -le 2 ] || { echo "usage: tools/wt-new.sh <job> [base] (one repository since issue #2: no fork base)" >&2; exit 2; }
mb=${2:-origin/master}
main=$(dirname "$(git -C "$(dirname "$0")" rev-parse --path-format=absolute --git-common-dir)")
W=${OPENPMR_WT_DIR:-$HOME/Work/pmr171-wt}/$job
cd "$main"
git fetch -q origin
git worktree add -q "$W" --no-track -b "$job" "$mb"
# the identity comes from the main checkout's own git config, so no address is written here
name=$(git -C "$main" config user.name); email=$(git -C "$main" config user.email)
[ -n "$name" ] && [ -n "$email" ] || { echo "wt-new: set user.name and user.email in $main first" >&2; exit 2; }
git -C "$W" config user.name "$name"
git -C "$W" config user.email "$email"
git -C "$W" -c protocol.file.allow=always submodule update --init -q
mkdir -p "$W/build/uhsdr"
cp build/uhsdr/fw-i40h7.elf build/uhsdr/fw-i40h7-pmr171.elf "$W/build/uhsdr/"
echo "$job: $(git -C "$W" rev-parse --short=8 HEAD)," \
  "submodules in $(git -C "$W" submodule status | grep -c '^ ')/2, ELFs $(ls "$W/build/uhsdr" | wc -l)"
