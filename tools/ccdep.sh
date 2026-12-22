#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Compiler wrapper for firmware/Makefile: runs the compile it is given, then writes
# <output>.d, the headers and sources that compile read, in Make's format, so the
# Makefile's -include of the .d files rebuilds the output when one of them changes.
# gcc's own -MMD keeps only the last source when one command compiles and links several,
# so the list comes from a second, preprocess-only run of the same command.
#   usage: ccdep.sh CC ARGS...   (ARGS as for CC, with -o OUTPUT)
# Each listed file also gets an empty rule, so a deleted header or source doesn't stop Make.
# Make passes the .d files' headers in $^ too: they are dependencies, never compiler inputs.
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
"$@" -MM -MT "$out" > "$out.tmp" || { rm -f "$out.tmp"; exit 1; }
awk '{print} {for(i=1;i<=NF;i++) if($i!="\\" && $i!~/:$/) p[$i]=1} END{for(f in p) print f ":"}' "$out.tmp" > "$out.d" && rm -f "$out.tmp"
