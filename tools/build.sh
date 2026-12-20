#!/usr/bin/env bash
# Build and install one EDE module (or a few) together with what it needs to compile, from
# tools/modules.txt. Without that: tools/build-all.sh builds everything.
#
# Usage: tools/build.sh [--run] [--no-deps] [--list] [--deps] [--tests] [--pull] [--prefix DIR] [--src DIR] MODULE...
#   --run       also build what the module needs at run time (the RUN column of modules.txt)
#   --no-deps   build only MODULE; what it needs to compile is installed already in the prefix
#   --list      print what would be built, in build order, and stop
#   the rest    as in tools/build-all.sh (--deps, --tests, --pull, --prefix, --src)
#
# Example: tools/build.sh --prefix ~/ede-work/install ede-applet-clock
#   builds ede-fltk, ede-core, ede-panel and ede-applet-clock (the missing repositories are cloned).
# ede-games needs only FLTK 1.4: tools/build.sh ede-games builds ede-fltk and the games.
set -euo pipefail

meta=$(cd "$(dirname "$0")/.." && pwd)
run=0; nodeps=0; list=0; pass=(); modules=()
while [ $# -gt 0 ]; do
  case $1 in
    --run) run=1 ;;
    --no-deps) nodeps=1 ;;
    --list) list=1 ;;
    --deps|--tests|--pull) pass+=("$1") ;;
    --prefix|--src) pass+=("$1" "$2"); shift ;;
    -h|--help) sed -n '2,12p' "$0"; exit 0 ;;
    -*) echo "Unknown option: $1" >&2; exit 1 ;;
    *) modules+=("$1") ;;
  esac
  shift
done
[ ${#modules[@]} -gt 0 ] || { echo "Usage: tools/build.sh [options] MODULE..." >&2; exit 1; }

declare -A build_deps run_deps
while IFS= read -r line; do
  case $line in ''|\#*) continue ;; esac
  name=${line%%:*}
  rest=${line#*:}
  build_deps[$name]=$(echo "${rest%%|*}" | xargs)
  run_deps[$name]=$(echo "${rest#*|}" | xargs)
done < "$meta/tools/modules.txt"

declare -A want
add() {
  local m=$1 d
  [ -n "${want[$m]:-}" ] && return 0
  [ -n "${build_deps[$m]+x}" ] || { echo "build.sh: unknown module '$m' (see tools/modules.txt)" >&2; exit 1; }
  want[$m]=1
  [ "$nodeps" = 1 ] && [ "${#modules[@]}" -gt 0 ] && case " ${modules[*]} " in *" $m "*) ;; *) return 0 ;; esac
  if [ "$nodeps" = 0 ]; then
    for d in ${build_deps[$m]}; do add "$d"; done
    [ "$run" = 1 ] && for d in ${run_deps[$m]}; do add "$d"; done
  fi
  return 0
}
for m in "${modules[@]}"; do add "$m"; done

# the order is the one of the repository lists
ordered=()
while IFS= read -r repo; do
  [ -n "${want[$repo]:-}" ] && ordered+=("$repo")
done < <(cat "$meta/tools/repos.txt" "$meta/tools/repos-next.txt" | grep -vE '^\s*(#|$)')

if [ "$list" = 1 ]; then printf '%s\n' "${ordered[@]}"; exit 0; fi

combined=$(mktemp); trap 'rm -f "$combined"' EXIT
cat "$meta/tools/repos.txt" "$meta/tools/repos-next.txt" > "$combined"
EDE_REPOS_FILE=$combined exec "$meta/tools/build-all.sh" "${pass[@]}" --only "${ordered[@]}"
