#!/bin/sh
# Makes the connector's folder for Dashboard: the program, connector.json and the page, which is web/ of this commit.
#   app/connector/pack.sh FOLDER [PROGRAM]    PROGRAM: app/target/release/openpmr-connector (cargo build --release -p openpmr-connector)
# page/from.txt says which commit it is. With changes in web/ or app/ that are in no commit it stops; OPENPMR_CHANGED=yes
# packs them all the same, and from.txt says so.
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
mkdir -p "$to"
to=$(cd "$to" && pwd)
if [ -e "$to/page" ]; then
  [ -f "$to/page/from.txt" ] || { echo "pack.sh: $to/page wasn't made here" >&2; exit 1; }
  rm -r "${to:?}/page"
fi
mkdir "$to/page"
(cd "$top/web" && git ls-files | grep -v -e '^test/' -e '^README' | tar -cf - -T -) | tar -xf - -C "$to/page"
echo "$from" > "$to/page/from.txt"
cp "$top/app/connector/connector.json" "$top/LICENSE" "$to/"
# what the program reaches on the internet, in its own words; none while the line from away is off
net=$("$program" --internet)
[ "$net" = "[]" ] || sed -i "s|^  \"licence\"|  \"internet\": $net,\n&|" "$to/connector.json"
cp "$program" "$to/openpmr-connector.new"
mv "$to/openpmr-connector.new" "$to/openpmr-connector"
echo "$to: the page of $from, $(find "$to/page" -type f | wc -l) files"
