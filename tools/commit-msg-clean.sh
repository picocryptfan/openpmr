#!/bin/sh
# commit-msg hook: drops Co-Authored-By and Claude-Session trailers and the blank lines left at the end, so every
# commit message stays one plain line however an agent was told to sign it (CORE §3.2). Installed as
# .git/hooks/commit-msg in both repositories (docs/working.md); worktrees share their repository's hooks.
f=$1
sed -i -E '/^(co-authored-by|claude-session):/Id' "$f" && sed -i -e ':a' -e '/^\n*$/{$d;N;ba' -e '}' "$f"
