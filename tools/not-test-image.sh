#!/usr/bin/env bash
# Usage: tools/not-test-image.sh IMAGE
# 0 when the firmware image holds none of the texts in tools/test-images.txt; else says which test image it is and ends 1.
# A development image (its mark, PMR171_DEV_PEEK) is refused here alone: the app and the computer's program may install one.
# An image or a list it can't read, or an empty list, is refused too.
set -uo pipefail
[ $# -eq 1 ] || { echo "usage: $0 IMAGE" >&2; exit 2; }
list="$(dirname "$0")/test-images.txt" n=0
[ -r "$1" ] && [ -r "$list" ] || { echo "can't read $1 or $list" >&2; exit 2; }
while IFS=$'\t' read -r text what || [ -n "$text" ]; do
  case $text in ''|'#'*) continue ;; esac
  n=$((n + 1))
  LC_ALL=C grep -qaF -e "$text" -- "$1"
  case $? in 0) echo "${1##*/} is $what" >&2; exit 1 ;; 1) ;; *) echo "can't search $1" >&2; exit 2 ;; esac
done < "$list"
LC_ALL=C grep -qaF -e PMR171_DEV_PEEK -- "$1"
case $? in 0) echo "${1##*/} is a development image: its RAM can be read over USB, for our own bench only, never a release" >&2; exit 1 ;;
  1) ;; *) echo "can't search $1" >&2; exit 2 ;; esac
[ "$n" -gt 0 ] || { echo "no test image in $list" >&2; exit 2; }
