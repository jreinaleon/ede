#!/usr/bin/env bash
# Flags version numbers that were written by hand and no longer follow the rules.
#
# WHY THIS EXISTS: a version is only a reference to where it is defined, `project(... VERSION
# x.y.0)` in the CMakeLists.txt of each component (docs/rules/versions-and-headers.md). A number
# copied anywhere else goes out of date without anybody noticing. This check finds:
#   1. a project() whose x.y is not the series of the others (all components of a release share
#      x.y; only the third digit differs, and git computes it, so project() must end in .0);
#   2. in a development series (odd minor) a minimum version in find_package() of an EDE
#      package: in development the components ask for no minimum version;
#   3. in a development series, a minimum version of an EDE package written in a document
#      ("ede-core >= 3.3", "find_package(ede-core 3.0)").
# DO NOT weaken it to let a change pass: remove the number it found, or change the rule first
# (with Jose).
#
# usage: tools/check/version-traces.sh [DIR ...]
#   Without arguments it checks every component checked out under the meta repository and, if
#   none is there, the repository it runs in. With DIR it checks that repository (or those).
set -u
cd "$(git rev-parse --show-toplevel 2>/dev/null || pwd)" || exit 2
root=$PWD

dirs=("$@")
if [ ${#dirs[@]} -eq 0 ]; then
  while read -r path; do
    [ -f "$path/CMakeLists.txt" ] && dirs+=("$root/$path")
  done < <(git config -f .gitmodules --get-regexp '^submodule\..*\.path$' 2>/dev/null | awk '{print $2}')
  [ ${#dirs[@]} -eq 0 ] && dirs=("$root")
fi

fail=0
series_seen=""
for d in "${dirs[@]}"; do
  name=$(basename "$d")
  while IFS= read -r cm; do
    # the version of the first project() of the file
    line=$(grep -m1 -E '^\s*project\(' "$cm") || continue
    v=$(sed -nE 's/.*VERSION[[:space:]]+([0-9]+)\.([0-9]+)\.?([0-9]*).*/\1 \2 \3/p' <<<"$line")
    [ -n "$v" ] || continue
    read -r major minor patch <<<"$v"
    series="$major.$minor"
    rel=${cm#"$root"/}
    if [ -n "$patch" ] && [ "$patch" != 0 ]; then
      echo "version-traces: $rel: project() ends in .$patch; the third digit is computed by git, write .0"
      fail=1
    fi
    series_seen+="$series $rel"$'\n'
    if [ $((minor % 2)) -eq 1 ]; then
      # development series: no minimum version in find_package of an EDE package
      if grep -nE 'find_package\((ede-[a-z-]+)[[:space:]]+[0-9]' "$cm" >/tmp/vt.$$; then
        while IFS= read -r l; do echo "version-traces: $rel:$l  (development series $series: no minimum version)"; done </tmp/vt.$$
        fail=1
      fi
      while IFS= read -r f; do
        if grep -nE '(ede-[a-z-]+)[[:space:]]*(>=|≥)[[:space:]]*[0-9]+\.[0-9]|find_package\((ede-[a-z-]+)[[:space:]]+[0-9]' "$f" >/tmp/vt.$$ 2>/dev/null; then
          while IFS= read -r l; do echo "version-traces: ${f#"$root"/}:$l  (development series $series: no minimum version)"; done </tmp/vt.$$
          fail=1
        fi
      done < <(cd "$d" && git ls-files '*.md' '*.txt' 'CMakeLists.txt' 'cmake/*' ':!:LICENSES/*' ':!:COPYING' 2>/dev/null | sed "s,^,$d/," | grep -v "^$cm\$")
    fi
  done < <(cd "$d" && git ls-files CMakeLists.txt | sed "s,^,$d/,")
done
rm -f /tmp/vt.$$

# all the components share x.y
distinct=$(awk '{print $1}' <<<"$series_seen" | sort -u | grep -c .)
if [ "$distinct" -gt 1 ]; then
  echo "version-traces: the components are not in the same series:"
  sort <<<"$series_seen" | grep . | awk '{print "  " $1 "  " $2}'
  fail=1
fi
[ "$fail" -eq 0 ] && echo "version-traces: OK"
exit "$fail"
