#!/usr/bin/env bash
# Lists the components of the tree: one line per component, "NAME<TAB>PATH".
#
# WHY THIS EXISTS: since the components are subtrees (not submodules) the tree is the only source
# of truth. A component is a folder of the tree with its own CLAUDE.md; its repository on GitHub
# has the name of the folder, except games/, which is ede-games. Every tool reads the list from here.
#
# usage: tools/components.sh            (prints the list)
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
git ls-files | grep -E '^[^/]+/.*CLAUDE\.md$' | grep -v '^CLAUDE\.md$' | sed 's#/CLAUDE\.md$##' | sort -u |
while read -r path; do
  name=$(basename "$path"); [ "$path" = games ] && name=ede-games
  printf '%s\t%s\n' "$name" "$path"
done
