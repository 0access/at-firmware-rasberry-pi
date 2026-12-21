#!/usr/bin/env bash
# Check the name of a branch and the title of its pull request, which becomes the commit message on main (squash merge).
#
#   tests/names.sh <branch> <title>
#
# Branch: <type>/<what>, such as feat/emmc-of-the-cm5, in lower case. Title: Conventional Commits, such as
# "feat(rpi5): eMMC of the CM5" or "fix!: ...", at most 72 characters. Dependabot makes its own branches.
# shellcheck source=../scripts/lib.sh
. "$(dirname "$0")/../scripts/lib.sh"
[ $# -eq 2 ] || usage 1
types='feat|fix|docs|test|ci|build|refactor|perf|chore|revert'
failed=0
[[ $1 =~ ^(($types|feature)/[a-z0-9]+([._-][a-z0-9]+)*|dependabot/.+)$ ]] ||
  { echo "ERROR branch '$1': use <type>/<what>, such as feat/emmc-of-the-cm5 ($types)" >&2; failed=1; }
[[ $2 =~ ^($types)(\([a-z0-9-]+\))?!?:\ [^\ ].*$ ]] ||
  { echo "ERROR title '$2': use <type>(<scope>): <what>, such as 'feat(rpi5): eMMC of the CM5' ($types)" >&2; failed=1; }
[ ${#2} -le 72 ] || { echo "ERROR title: ${#2} characters, at most 72" >&2; failed=1; }
[ $failed = 0 ] && ok "branch and title"
