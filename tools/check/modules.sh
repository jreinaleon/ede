#!/usr/bin/env bash
# Checks tools/modules.txt, where the dependencies of every module are declared once.
#
# WHY THIS EXISTS: tools/build.sh builds a module and what it needs from that file. If the file
# says less than the CMakeLists.txt, a build from a clean prefix fails; if it says more, people
# build what they do not need. Do not weaken it: change docs/rules/build-and-test.md first.
#
# Always: every module of modules.txt is in repos.txt or repos-next.txt (and the other way round),
# every dependency is a module, the build dependencies have no cycle, and the order of the
# repository lists builds each module after its build dependencies.
# With directories (the clones of the components): the ede-* packages of the find_package() of
# each CMakeLists.txt are its BUILD column (ede-panel-sdk counts as ede-panel; what a dependency
# already brings is not repeated), and the "Depends on" of its CLAUDE.md is BUILD plus RUN.
#
# Usage: tools/check/modules.sh [CLONE_PARENT_DIR]
cd "$(git rev-parse --show-toplevel 2>/dev/null || pwd)" || exit 2
fail=0
err() { echo "modules: $*" >&2; fail=1; }

declare -A build run
mods=()
while IFS= read -r line; do
  case $line in ''|\#*) continue ;; esac
  case $line in *:*'|'*) ;; *) err "bad line: $line"; continue ;; esac
  n=${line%%:*}; rest=${line#*:}
  mods+=("$n")
  build[$n]=$(echo "${rest%%|*}" | xargs); run[$n]=$(echo "${rest#*|}" | xargs)
done < tools/modules.txt

listed=$(cat tools/repos.txt tools/repos-next.txt | grep -vE '^\s*(#|$)')
for m in "${mods[@]}"; do
  echo "$listed" | grep -qx "$m" || err "$m is in modules.txt but in no repository list"
done
for r in $listed; do
  printf '%s\n' "${mods[@]}" | grep -qx "$r" || err "$r is in a repository list but not in modules.txt"
done
for m in "${mods[@]}"; do
  for d in ${build[$m]} ${run[$m]}; do
    printf '%s\n' "${mods[@]}" | grep -qx "$d" || err "$m: '$d' is not a module"
  done
done

# order: the build dependencies come before the module in the lists
declare -A pos; i=0
for r in $listed; do pos[$r]=$i; i=$((i+1)); done
for m in "${mods[@]}"; do
  for d in ${build[$m]}; do
    [ "${pos[$d]:-999}" -lt "${pos[$m]:-0}" ] || err "$m builds before its build dependency $d in the repository lists"
  done
done

# a cycle would also break the order above, but say it plainly
visit() { # name stack
  local n=$1 s=$2 d
  case " $s " in *" $n "*) err "cycle in the build dependencies: $s $n"; return ;; esac
  for d in ${build[$n]:-}; do visit "$d" "$s $n"; done
}
for m in "${mods[@]}"; do visit "$m" ""; done

if [ -n "${1:-}" ]; then
  parent=$1
  for m in "${mods[@]}"; do
    dir=$parent/$m
    [ -f "$dir/CMakeLists.txt" ] || continue
    found=$(grep -ohE 'find_package\(ede-[a-z-]+' "$dir/CMakeLists.txt" | sed 's/find_package(//; s/ede-panel-sdk/ede-panel/' | sort -u | grep -vx "$m" | tr '\n' ' ')
    # direct build dependencies, plus what each of them already brings (ede-core brings ede-fltk)
    declared=" ${build[$m]} "
    for d in ${build[$m]}; do declared+=" ${build[$d]} "; done
    for d in $found; do
      case "$declared" in *" $d "*) ;; *) err "$m: its CMakeLists.txt needs $d, which modules.txt does not give it" ;; esac
    done
    [ "$m" = ede-core ] || for d in ${build[$m]}; do
      case " $found " in *" $d "*) ;; *) [ -z "$found" ] || err "$m: modules.txt gives it the build dependency $d, but its CMakeLists.txt has no find_package for it" ;; esac
    done
    if [ -f "$dir/CLAUDE.md" ]; then
      doc=$(awk '/^## Depends on/{f=1;next} /^## /{f=0} f' "$dir/CLAUDE.md" | grep -oE '(^|[^a-z-])ede-[a-z-]+' | sed -E 's/^[^e]*//; s/ede-panel-sdk/ede-panel/' | sort -u | grep -vx "$m")
      for d in $doc; do
        case " ${build[$m]} ${run[$m]} ede-core ede-fltk " in *" $d "*) ;; *) err "$m: its CLAUDE.md lists $d under \"Depends on\", modules.txt does not" ;; esac
      done
      for d in ${run[$m]}; do
        echo "$doc" | grep -qx "$d" || err "$m: modules.txt has the run dependency $d, its CLAUDE.md does not list it"
      done
    fi
  done
fi
[ "$fail" = 0 ] && echo "modules: OK (${#mods[@]} modules)"
exit $fail
