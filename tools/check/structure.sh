#!/usr/bin/env bash
# Checks that the level tree of the meta-repository is consistent.
#
# WHY THIS EXISTS: the components are subtrees of this repository (tools/components.sh lists them).
# Four places have to agree whenever a component is added, moved or renamed: its folder, the
# README.md of its level, the layout section of the root README and tools/repos.txt. A mismatch
# is silent until someone builds the project, so it is checked here and in CI
# (see docs/rules/structure.md).
#
# DO NOT relax a check to make a change pass; fix the change, or change the rule in
# docs/rules/structure.md first (with Jose).
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
fail=0
err() { echo "structure: $*"; fail=1; }

# 0. no submodules left: the components are plain folders of this repository
git ls-files -s | awk '$1 == "160000" { found = 1; print "structure: submodule left in the index: " $4 }' | grep . && fail=1
[ -e .gitmodules ] && err ".gitmodules exists: the components are subtrees, not submodules"

mapfile -t comps < <(tools/components.sh)
[ ${#comps[@]} -gt 0 ] || { echo "structure: no components found"; exit 2; }
paths=(); for c in "${comps[@]}"; do paths+=("${c#*$'\t'}"); done

# 1. every component folder has a README.md in its level, with a row for it (games/ is the
#    repository itself and has no README of the meta-repository)
for p in "${paths[@]}"; do
  [ "$p" = games ] && continue
  dir=$(dirname "$p"); name=$(basename "$p")
  [ -f "$dir/README.md" ] || { err "$dir has no README.md"; continue; }
  grep -qF "[\`$name\`]($name/)" "$dir/README.md" || err "$dir/README.md has no row for $name"
done

# 2. every level that holds components is named in the layout section of the root README
for lvl in $(printf '%s\n' "${paths[@]}" | cut -d/ -f1 | sort -u); do
  grep -qE "^  $lvl/" README || err "level $lvl/ is not in the layout section of README"
done

# 3. repository lists: every name must be a component (one name per line, comments allowed)
names=$(printf '%s\n' "${comps[@]}" | cut -f1)
for list in tools/repos.txt tools/repos-next.txt; do
  while read -r n; do
    echo "$names" | grep -qx -- "$n" || err "$list: '$n' is not a component of the tree"
  done < <(grep -vE '^\s*(#|$)' "$list")
done

[ "$fail" -eq 0 ] && echo "structure: OK (${#paths[@]} components)"
exit "$fail"
