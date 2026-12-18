#!/usr/bin/env bash
# Usage: tools/hooks/install.sh [REPO_DIR...]
# Points each repository (default: the current one) at these hooks. The hooks live only here,
# in the meta-repository, so a change to a rule is made once. Run it again after cloning.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
[ $# -gt 0 ] || set -- .
for r in "$@"; do
  git -C "$r" config core.hooksPath "$here"
  echo "hooks: $r -> $here"
done
