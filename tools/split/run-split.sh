#!/usr/bin/env bash
# Split EDE into one public repository per component (run once, in the VM, with gh logged in).
#
# Usage: tools/split/run-split.sh [--dry-run]
#
# 1. Clones jreinaleon/ede (full history) at claude/split-prep into a temporary directory
#    and runs split-repos.py: one new public repository per component, with its history,
#    CLAUDE.md, README.md and CI (pushed as main).
# 2. Renames jreinaleon/edelib to jreinaleon/ede-core, pushes claude/split-prep as its
#    main branch, makes it the default branch and the repository public.
# 3. jreinaleon/ede becomes the meta repository: main = claude/split-prep without the
#    component directories (they live in their own repositories now); default branch main,
#    public.
# The old branches (cmake, master, claude/*) stay in ede-core and ede untouched.
#
# --dry-run: only step 1 without pushing (repositories written to ./ede-split).
set -euo pipefail

OWNER=jreinaleon
BRANCH=claude/split-prep
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d /tmp/ede-split.XXXXXX)
dry=0
[ "${1:-}" = "--dry-run" ] && dry=1

command -v git-filter-repo >/dev/null || { echo "Install git-filter-repo: sudo apt-get install git-filter-repo" >&2; exit 1; }
[ "$dry" = 1 ] || gh auth status >/dev/null 2>&1 || { echo "gh is not logged in (BROWSER=echo gh auth login)" >&2; exit 1; }

echo ">>> Cloning $OWNER/ede ($BRANCH, full history)"
git clone -q -b "$BRANCH" "https://github.com/$OWNER/ede.git" "$work/ede"

echo ">>> Component repositories"
if [ "$dry" = 1 ]; then
  python3 -u "$here/split-repos.py" --src "$work/ede" --work ./ede-split
  echo ">>> Dry run done: see ./ede-split"
  exit 0
fi
python3 -u "$here/split-repos.py" --src "$work/ede" --work "$work/split" --push --owner "$OWNER"

echo ">>> ede-core (was edelib)"
# resumable: the rename may be done already
gh api "repos/$OWNER/ede-core" >/dev/null 2>&1 || gh repo rename ede-core -R "$OWNER/edelib" --yes
git clone -q -b "$BRANCH" "https://github.com/$OWNER/ede-core.git" "$work/ede-core"
git -C "$work/ede-core" push -q origin "$BRANCH:refs/heads/main" || true  # main may exist already
# the REST API works with any gh version (gh repo edit flags changed between versions)
gh api -X PATCH "repos/$OWNER/ede-core" -f default_branch=main -f visibility=public \
  -f description="edelib, the common library of EDE Desktop 3.0, and the ede-core CMake package" --jq '.full_name + " " + .visibility + " " + .default_branch'

echo ">>> ede (meta)"
cd "$work/ede"
if git ls-remote --exit-code --heads origin main >/dev/null 2>&1; then
  echo "ede already has main: meta step skipped"
else
git checkout -q -b main
grep -vE '^\s*(#|$)' tools/repos.txt | while read -r r; do
  [ -d "$r" ] && git rm -q -r "$r"
done
git rm -q CMakeLists.txt
git -c user.name="Jose Reina Leon" -c user.email=jreinaleon@gmail.com commit -q -m \
  "Make ede the meta repository of EDE Desktop 3.0

Every component is now its own repository (see docs/01-repositorios.md and
tools/repos.txt); this one keeps the general documents, build-all.sh,
make-deb.sh, the reusable CI workflow and the general manual."
git push -q origin main
fi
gh api -X PATCH "repos/$OWNER/ede" -f default_branch=main -f visibility=public \
  -f description="EDE Desktop 3.0: documents, build scripts and CI for the component repositories" --jq '.full_name + " " + .visibility + " " + .default_branch'

echo ">>> Done. Repositories:"
grep -vE '^\s*(#|$)' "$here/../repos.txt" | while read -r r; do
  git ls-remote --exit-code --heads "https://github.com/$OWNER/$r.git" main >/dev/null 2>&1 && echo -n "$r " || echo -n "[MISSING $r] "
done
echo
rm -rf "$work"
