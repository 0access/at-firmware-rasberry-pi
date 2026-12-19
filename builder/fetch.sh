#!/bin/bash
# fetch <dir> <repository@commit> [--submodules | <path>...]
# Get one commit from GitHub, without history; with paths only those. Git checks the content against the commit.
set -euo pipefail
dir=$1 repo=${2%@*} commit=${2#*@}; shift 2

git init -q "$dir"
cd "$dir"
git config advice.detachedHead false
git remote add origin "https://github.com/$repo.git"
filter=()
if [ $# -gt 0 ] && [ "$1" != --submodules ]; then
  filter=(--filter=blob:none)
  git sparse-checkout set --no-cone "${@/#//}"
fi
for try in 1 2 3; do
  git fetch -q --depth 1 "${filter[@]}" origin "$commit" && break
  [ "$try" -lt 3 ] || exit 1
  sleep 5
done
git checkout -q "$commit"
# one level: the submodules of the submodules are only for their own tests
[ "${1:-}" != --submodules ] || git submodule --quiet update --init --depth 1 --jobs 8
