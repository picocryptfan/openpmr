# Maintainer files

`CLAUDE.md` holds the rules for everyone. Each maintainer's own rules for their agents live here, one file per maintainer, named after their GitHub account: `picocryptfan.md` and `aramder.md`. `CLAUDE.md` imports all of them, so they load in every worktree and in cloud sessions alike.

## Which file applies

An agent follows only its own maintainer's file and ignores the others. Its maintainer is the person it's working for in the session. When that isn't clear, it's the account `gh api user --jq .login` reports, and when that doesn't settle it either, the agent asks before doing anything the files treat differently.

## Fail-safe

If an agent can't tell which maintainer it works for, or that maintainer's file didn't load, it acts as if every permission in the file were "no": in particular, it never keys TX.

## What goes in a maintainer file

Copy this and fill it in. Leave out sections that don't apply. Everything here is public, so no keys, passwords or private contact details.

```markdown
# <Name> (@<github-name>)

Applies only to agents working for <Name>.

## Identity
- Git commit identity: <name> <email>. Set it with git config before the first commit in each clone and worktree.
- Time zone for times in replies and routines: <zone>.

## Setup
- Radio: <model, board version>, connected by <probe, interface>.
- Power and antenna: <battery or supply, antenna, dummy load or not>.
- Builds: <any limit on builds at once on this machine>.

## What my agents may do without asking
- Radio tests: <receive-only runs? installs that can be undone?>
- TX key-ups: <never without me / only at the lowest power after telling me / ...>
- Merging: <may merge their own pull requests under CONTRIBUTING.md, or stop at an open pull request>

## How I work
- Status and hand-off notes: <file, or an issue>
- Agent setup: <agent types, how many at once>
- Other working guides: <path or link>
```
