#!/bin/sh
# Makes the connector's folder for Dashboard: the program, connector.json and the page, which is web/ of this commit.
#   app/connector/pack.sh FOLDER [PROGRAM]    PROGRAM: app/target/release/openpmr-connector (cargo build --release -p openpmr-connector)
# page/from.txt says which commit it is. With changes in web/ or app/ that are in no commit it stops; OPENPMR_CHANGED=yes
# packs them all the same, and from.txt says so. It stops too when the program was built from other sources than this commit's:
# the program is read, not run, as it may be for another computer. The list of what it is made of is build.rs's MADE_OF.
set -eu
top=$(cd "$(dirname "$0")/../.." && pwd)
to=${1:?the folder to make}
program=${2:-$top/app/target/release/openpmr-connector}
from=$(git -C "$top" rev-parse HEAD)
if [ -n "$(git -C "$top" status --porcelain -- web app)" ]; then
  [ "${OPENPMR_CHANGED:-}" = yes ] || { echo "pack.sh: web/ or app/ has changes that are in no commit" >&2; exit 1; }
  from="$from, with changes"
fi
[ -x "$program" ] || { echo "pack.sh: there is no program at $program" >&2; exit 1; }
built=$(grep -aoE 'openpmr-connector [0-9.]+ from [0-9a-f]{40}(, with changes)?' "$program" | head -n 1 | sed 's/.* from //')
if [ "${OPENPMR_CHANGED:-}" != yes ]; then
  case "$built" in
    '') echo "pack.sh: $program doesn't say which commit it was built from: build it again" >&2; exit 1 ;;
    *changes) echo "pack.sh: $program was built with changes that were in no commit: build it again" >&2; exit 1 ;;
  esac
  git -C "$top" diff --quiet "$built" HEAD -- app/connector/src app/connector/build.rs app/connector/Cargo.toml app/link app/Cargo.toml app/Cargo.lock web/settings-table.js web/stockimage.js || {
    echo "pack.sh: $program is of $built, and the sources have changed since: build it again" >&2; exit 1; }
fi
mkdir -p "$to"
to=$(cd "$to" && pwd)
if [ -e "$to/page" ]; then
  [ -f "$to/page/from.txt" ] || { echo "pack.sh: $to/page wasn't made here" >&2; exit 1; }
  rm -r "${to:?}/page"
fi
mkdir "$to/page"
(cd "$top/web" && git ls-files | grep -v -e '^test/' -e '^README' | tar -cf - -T -) | tar -xf - -C "$to/page"
printf '%s\nprogram: %s\n' "$from" "${built:-not known}" > "$to/page/from.txt"
cp "$top/app/connector/connector.json" "$top/LICENSE" "$to/"
cp "$program" "$to/openpmr-connector.new"
mv "$to/openpmr-connector.new" "$to/openpmr-connector"
echo "$to: the page of $from, $(find "$to/page" -type f | wc -l) files"
