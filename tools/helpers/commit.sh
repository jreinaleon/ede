#!/bin/bash
# usage: commit.sh repo "message"
# Helper of Claude's cloud session: the paths (/home/claude/...) are the ones of that workspace.
# Commits everything in /home/claude/<repo> as Jose and pushes the CURRENT branch.
#
# Rules this script keeps (docs/rules/workflow.md in the ede repository):
#  - it never pushes to main or master (the pre-push hook would refuse anyway);
#  - the identity and the attribution line are always set;
#  - in a repository with submodules, `git add -A` drops every submodule whose folder is empty,
#    so the submodules that HEAD has are registered again afterwards. The meta-repository `ede`
#    has no submodules any more (its components are subtrees), so this only matters for the
#    component repositories that still have some.
cd /home/claude/$1 || exit 1
branch=$(git branch --show-current)
case "$branch" in
  main|master|"") echo "commit.sh: refusing to commit and push on '${branch:-detached HEAD}'; use a claude/<topic> branch" >&2; exit 1 ;;
esac
git config core.hooksPath /home/claude/ede/tools/hooks
git ls-tree -r HEAD 2>/dev/null | awk '$1 == "160000" { print $3, $4 }' > /tmp/gitlinks.$$
git add -A
while read -r sha path; do
  [ -n "$(git ls-files -s -- "$path")" ] || git update-index --add --cacheinfo "160000,$sha,$path"
done < /tmp/gitlinks.$$
rm -f /tmp/gitlinks.$$
git -c user.name="Jose Reina Leon" -c user.email=46574852+jreinaleon@users.noreply.github.com commit -q -m "$2

Co-Authored-By: Claude <noreply@anthropic.com>" && git -c push.negotiate=true push -q -u origin HEAD 2>&1 | grep -v '^remote' ; git --no-pager log --oneline -1
