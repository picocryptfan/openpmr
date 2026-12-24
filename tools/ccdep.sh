#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Compiler wrapper for firmware/Makefile: runs the compile it is given, then writes
# <output>.d, the headers and sources that compile read, in Make's format, so the
# Makefile's -include of the .d files rebuilds the output when one of them changes.
# The output depends only on <output>.deps.h, an empty file that Make touches when one of
# the files read changes. So a .c file that a test includes never lands in the recipe's $^,
# where the next make would compile it by itself as well ("defined twice" at the link).
# gcc's own -MMD keeps only the last source when one command compiles and links several,
# so the list comes from a second, preprocess-only run of the same command.
#   usage: ccdep.sh CC ARGS...   (ARGS as for CC, with -o OUTPUT)
# Each listed file also gets an empty rule, so a deleted header or source doesn't stop Make.
# Headers in $^, <output>.deps.h too, are dependencies, never compiler inputs: dropped here.
n=$#
while [ "$n" -gt 0 ]; do
  a=$1; shift; n=$((n - 1))
  case $a in *.h) ;; *) set -- "$@" "$a";; esac
done
"$@" || exit $?
out=; prev=
for a in "$@"; do [ "$prev" = -o ] && out=$a; prev=$a; done
[ -n "$out" ] || exit 0
case " $* " in *" -fsyntax-only "*) exit 0;; esac
n=$#; prev=
while [ "$n" -gt 0 ]; do
  a=$1; shift; n=$((n - 1))
  if [ "$prev" = -o ]; then :
  else case $a in -o|-l*|*.o) ;; *) set -- "$@" "$a";; esac
  fi
  prev=$a
done
"$@" -MM -MT "$out.deps.h" > "$out.tmp" || { rm -f "$out.tmp"; exit 1; }
awk -v o="$out" 'BEGIN{print o ": " o ".deps.h"} {print} {for(i=1;i<=NF;i++) if($i!="\\" && $i!~/:$/) p[$i]=1} END{print "\t@touch $@"; for(f in p) print f ":"}' "$out.tmp" > "$out.d" &&
  : > "$out.deps.h" && touch -r "$out" "$out.deps.h" && rm -f "$out.tmp"
