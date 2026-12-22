#!/usr/bin/env bash
# Check records, one file per checked tree and kind, sourced by tools/merge-check.sh, tools/pr-merge.sh and
# tools/merge-push-guard.sh. A record is <dir>/<tree>.<kind> (kind merge-check or docs-check) holding the lines
# "kind K", "commit C", "tree T", "result pass" (or "result FAIL: ..."), "time ..." and "where <checkout>". A check
# of a two-parent commit (tools/pr-check-prep.sh's merge of master and a pull request's head) also has "base B" and
# "head H" lines, its first and second parents, between the tree and result lines: tools/pr-merge.sh finds it by H.
# <dir> is $OPENPMR_CHECKS, or openpmr-checks/ in the repository's common git dir, so every worktree of a clone
# shares it. A later run on the same tree replaces the record: the last verdict counts.
rec_dir() {
  if [ -n "${OPENPMR_CHECKS:-}" ]; then echo "$OPENPMR_CHECKS"; return 0; fi
  local g; g=$(git rev-parse --path-format=absolute --git-common-dir) || return 1
  echo "$g/openpmr-checks"
}
rec_write() { # kind commit tree result...; with REC_BASE and REC_HEAD set (both or neither), their lines as well
  local d k=$1 c=$2 t=$3 bh=; shift 3
  if [ -n "${REC_BASE:-}${REC_HEAD:-}" ]; then
    [[ ${REC_BASE:-} =~ ^[0-9a-f]{40}$ && ${REC_HEAD:-} =~ ^[0-9a-f]{40}$ ]] || return 1
    bh="base $REC_BASE"$'\n'"head $REC_HEAD"$'\n'
  fi
  d=$(rec_dir) && mkdir -p "$d" || return 1
  printf 'kind %s\ncommit %s\ntree %s\n%sresult %s\ntime %s\nwhere %s\n' "$k" "$c" "$t" "$bh" "$*" "$(date -u +%Y-%m-%dT%H:%M:%SZ)" "$(pwd -P)" >"$d/$t.$k.tmp" &&
    mv -f "$d/$t.$k.tmp" "$d/$t.$k"
}
rec_by_head() { # kind commit...: the record files of that kind whose head line names one of the commits
  local d f h; d=$(rec_dir) || return 1
  for f in "$d"/*."$1"; do
    [ -f "$f" ] || continue
    h=$(awk '$1 == "head" { print $2; exit }' "$f")
    [ -n "$h" ] && case " ${*:2} " in *" $h "*) echo "$f" ;; esac
  done
  return 0
}
rec_pass() { # kind tree: 0 when a passing record of that kind is there for that tree
  local f; f="$(rec_dir)/$2.$1"
  [ -f "$f" ] && grep -qx "result pass" "$f" && grep -qx "tree $2" "$f" && grep -qx "kind $1" "$f"
}
rec_pass_commits() { # kind: the commit of each passing record of that kind
  local d f; d=$(rec_dir) || return 1
  for f in "$d"/*."$1"; do
    [ -f "$f" ] && grep -qx 'result pass' "$f" && awk '$1 == "commit" { print $2 }' "$f"
  done
  return 0
}
# docs_only PATH: 0 when PATH is on the docs-only list: files people and agents read, that no build, test or tool
# reads (docs/working.md, Pull requests and merges, says how that was checked), so a change to them can't change
# an image or a check's verdict. Rules files are on it too: CODEOWNERS review still applies to them.
docs_only() {
  case $1 in
    STATUS.md | README.md | CLAUDE.md | CONTRIBUTING.md | docs/status-archive.md | docs/working.md | docs/project-rules.md) return 0 ;;
    docs/hardware-unknowns.md | docs/stock-firmware.md | docs/work-plan.md) return 0 ;;
    docs/briefs/*.md | docs/reports/*.md | docs/maintainers/*.md | .claude/agents/*.md) return 0 ;;
    .github/pull_request_template.md | .github/ISSUE_TEMPLATE/*) return 0 ;;
  esac
  return 1
}
# docs_delta A B: 0 when trees (or commits) A and B differ, and only in docs-only paths (docs_only) that are plain
# files, mode 100644 or absent, on both sides; prints the paths that differ. A mode change, a symlink, a submodule or
# any other path makes it 1. Submodules are compared whatever .gitmodules says (an "ignore" there would hide a move). tools/pr-merge.sh uses it to let a merge-check record of an earlier tree stand.
docs_delta() {
  local n=0 meta p om nm
  while IFS= read -r -d '' meta && IFS= read -r -d '' p; do
    om=${meta%% *}; om=${om#:}; nm=${meta#* }; nm=${nm%% *}
    docs_only "$p" || return 1
    case $om in 000000 | 100644) ;; *) return 1 ;; esac
    case $nm in 000000 | 100644) ;; *) return 1 ;; esac
    printf '%s\n' "$p"; n=$((n + 1))
  done < <(git -c core.quotePath=false diff-tree -r -z --no-renames --ignore-submodules=none "$1" "$2")
  [ $n -gt 0 ]
}
