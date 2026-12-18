#!/usr/bin/env bash
# Checks that the level tree of the meta-repository is consistent.
#
# WHY THIS EXISTS: the tree is made of git submodules, and four places have to agree whenever
# a component is added, moved or renamed: the submodule itself (gitlink), .gitmodules, the
# README.md of its level and tools/repos.txt. A mismatch is silent until someone clones the
# project, so it is checked here and in CI (see docs/rules/structure.md).
#
# It only reads the index and tracked files: submodules do not need to be checked out.
# DO NOT relax a check to make a change pass; fix the change, or change the rule in
# docs/rules/structure.md first (with Jose).
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
fail=0
err() { echo "structure: $*"; fail=1; }

mapfile -t links < <(git ls-files -s | awk '$1 == "160000" { print $4 }' | sort)
mapfile -t mpaths < <(git config -f .gitmodules --get-regexp '^submodule\..*\.path$' | awk '{ print $2 }' | sort)

# 1. gitlinks and .gitmodules list the same paths
for p in "${links[@]}"; do
  printf '%s\n' "${mpaths[@]}" | grep -qx -- "$p" || err "$p is a submodule but has no entry in .gitmodules"
done
for p in "${mpaths[@]}"; do
  printf '%s\n' "${links[@]}" | grep -qx -- "$p" || err "$p is in .gitmodules but is not a submodule in the index"
done

# 2. url = https://github.com/jreinaleon/<name>.git, where <name> is the folder name.
#    The only exception is games/, which is the ede-games repository itself.
while read -r key path; do
  name=${key#submodule.}; name=${name%.path}
  url=$(git config -f .gitmodules --get "submodule.$name.url")
  want=$(basename "$path"); [ "$path" = games ] && want=ede-games
  [ "$url" = "https://github.com/jreinaleon/$want.git" ] || err "$path: url is '$url', expected https://github.com/jreinaleon/$want.git"
done < <(git config -f .gitmodules --get-regexp '^submodule\..*\.path$')

# 3. every component has a row in the README.md of its level (games/ is the repository itself
#    and has no README of the meta-repository)
for p in "${links[@]}"; do
  [ "$p" = games ] && continue
  dir=$(dirname "$p"); name=$(basename "$p")
  [ -f "$dir/README.md" ] || { err "$dir has no README.md"; continue; }
  grep -qF "[\`$name\`]($name/)" "$dir/README.md" || err "$dir/README.md has no row for $name"
done

# 4. every level that holds components is named in the layout section of the root README
for lvl in $(printf '%s\n' "${links[@]}" | cut -d/ -f1 | sort -u); do
  grep -qE "^  $lvl/" README || err "level $lvl/ is not in the layout section of README"
done

# 5. repository lists: every name must be a component (one name per line, comments allowed)
names=$(printf '%s\n' "${links[@]}" | while read -r p; do [ "$p" = games ] && echo ede-games || basename "$p"; done)
for list in tools/repos.txt tools/repos-next.txt; do
  while read -r n; do
    echo "$names" | grep -qx -- "$n" || err "$list: '$n' is not a component of the tree"
  done < <(grep -vE '^\s*(#|$)' "$list")
done

[ "$fail" -eq 0 ] && echo "structure: OK (${#links[@]} components)"
exit "$fail"
