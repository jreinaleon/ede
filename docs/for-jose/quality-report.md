<!--
NOT FOR CLAUDE. This report was written for Jose. Claude must not read, quote or use it
unless Jose asks for it in the current conversation.
-->

> **Update 2026-12-19:** the components are now subtrees of `ede`, not submodules. The checks in this report (`structure.sh`, `version-traces.sh`, `new-series.sh`, `build-all.sh`) now read `tools/components.sh`; the code shown below is the state of 2026-12-18.


# Quality report for Jose

> **For Jose, not for Claude.** Claude does not read this folder unless you ask it to in the conversation. The rules Claude does follow are in [`../rules/`](../rules/README.md), starting with [`../rules/quality.md`](../rules/quality.md).
>
> Situation described: 2026-12-18. The scripts in the appendix are copies of that day; **if a copy and the file in the repository differ, the repository wins.**

## 1. What this report covers

It covers only what keeps the quality of EDE under control: which decisions were taken, why, how each one is carried out, where it is enforced, and what it does **not** cover yet. It leaves out the reorganisation of the repositories (the tree of levels, the renames), which you said does not interest you here, except where a check depends on it.

The idea behind all of it: **a rule that only lives in someone's memory gets forgotten, so every rule that a script can check is checked by a script**, and every script says in its first lines why it exists and that it must not be weakened to make a change pass. The rest is written down in short documents that Claude reads only when it is about to do the thing they cover.

## 2. The layers, at a glance

| # | Layer | Where it lives | When it acts | Who it protects against |
|---|---|---|---|---|
| 1 | Written rules | root `CLAUDE.md` (10 core rules, always loaded) and `docs/rules/*.md` (one per topic, read before doing that thing) | when Claude plans | forgetting |
| 2 | Local hooks | `tools/hooks/` (`pre-commit`, `commit-msg`, `pre-push`) | at `git commit` and `git push` | wrong identity, missing attribution, Spanish in messages, an unapproved push to `main` |
| 3 | Repository checks | `tools/check/*.sh` | in the CI of `ede`, or by hand | a tree that disagrees with itself, Spanish text, X11 code, hand-written versions, wrong dependency declarations |
| 4 | Component CI | `.github/workflows/component.yml`, used by every component | at each push to a component | a component that does not build, fails its tests, has no `--version`, or has files without a licence |
| 5 | Compositor CI | `ede-compositor/.github/workflows/ci.yml` | at each push | memory errors, warnings, analyser findings, protocol regressions |
| 6 | Per-component test lists | "Tests in the VM" / "Tests on the real screen" in each `CLAUDE.md` | when you test | anything only a real screen shows |
| 7 | You, on the real screen | `ede-sid` | before a merge that matters | everything above cannot see |

Claude's memory is not a layer of quality: it keeps only your decisions and pointers (where things are), in Spanish, so that you do not have to repeat yourself. The rules and their reasons live in this repository, never only in memory.

What "done" means (rule 7 of the core): it builds with no new warnings, the tests pass (also with the sanitizers where they exist), it was tested for real, the commit explains the cause and how it was tested, the component's `CLAUDE.md` is up to date, and the branch is on GitHub.

## 3. Decisions: what, why, how

Each entry says who decided it and when, so that it can be reopened by the right person.

### 3.1 Nothing reaches `main` without your explicit OK for that push

- **Decision** (you, long-standing; hardened 2026-12-18): work happens on `claude/<topic>` branches; `main` moves only after you say so, with `--ff-only`, and the remote is checked afterwards. Deleting branches and pushing tags stay yours.
- **Why:** `main` is what the CI, the pins in `ede` and your tests assume to be good. A wrong merge is the most expensive mistake to undo.
- **How:** the `pre-push` hook refuses any push to `main` or `master` unless the variable `EDE_ALLOW_MAIN=1` is set **for that one command**, and refuses it if it is not a fast-forward. The rule says the variable is never exported and never put in a script or profile. In this session the hook stopped the first push to `main` until you said "fusiona".
- **Update 2026-12-18 20:02:** you gave a standing permission for the rest of that conversation to merge without asking. It applies to that conversation only; the hook and the rule stay as they are.
- **Limit:** the hook is local (see section 5, gap 1).

### 3.2 Every commit is yours, with Claude's attribution

- **Decision** (you): identity `Jose Reina Leon <jreinaleon@gmail.com>` and a last line `Co-Authored-By: Claude <noreply@anthropic.com>`.
- **Why:** one author in the history, and it stays visible that Claude took part. A wrong identity is hard to fix after the push.
- **How:** `pre-commit` compares `git var GIT_AUTHOR_IDENT` with the expected identity; `commit-msg` requires the exact attribution line (except for the messages git writes itself: merges and reverts). The helper `tools/helpers/commit.sh` sets both every time and pushes only the current branch, never `main` or `master`.

### 3.3 Everything on GitHub is in English

- **Decision** (you, 2026-12-17): code, comments, commit messages, branch names, `CLAUDE.md` files and documents are English. The exception is the translations of the desktop and of the compositor. Spanish documents are translated whole the next time they are touched.
- **Why:** the project is meant to be integrated into git history that others can read, and the conversation with you is in Spanish, so a Spanish sentence is the easiest thing to push by accident.
- **How:** `commit-msg` rejects accented letters and Spanish punctuation in the message; `tools/check/english.sh` does the same for every tracked file of `ede` in its CI (translation catalogues and images exempt). The pattern is written as byte escapes so the script does not match itself.
- **Limit:** it is a heuristic. Spanish written without accents is invisible to it (section 5, gap 2).

### 3.4 Wayland only: no X11 code

- **Decision** (you, 2026-12-16): no X11, no XWayland; the old EDE 1.x/2.x code is ported, not wrapped.
- **Why:** one display stack means fewer code paths to test and secure, and it is the premise of the own compositor.
- **How:** `tools/check/no-x11.sh [DIR]` looks for X11 includes and calls (`X11/`, `FL/x.H`, `XOpenDisplay`, `fl_xid`, `XInternAtom`, ...) in C, C++ and FLUID sources, skipping `build/`, `original/` and `legacy/`. After the port of the games it reported nothing in `ede-games`; `ede-files` still has X11 code because it is not ported yet (its CI is expected to fail until then, and you accepted that).

### 3.5 Versions are computed, never typed

- **Decision** (you, 2026-12-18): one series for all components (`2.99`, odd minor = development, even = release with a maintenance branch). The third digit is the number of commits since the tag `v2.99.0`, counted by git. A version is a reference to where it is defined (`project(VERSION)`), never written by hand in code or documents. No minimum versions between components while in development.
- **Why:** a number copied by hand goes stale without anyone noticing; `$Id$` stamps and dates in sources were 173 such cases. Minimum versions between components of the same series only create false conflicts.
- **How:** `ede-core` computes the third digit (`cmake/EdeVersion.cmake`, from `git describe --tags --long --match 'v*.*.0'`; `.ede-version` for tarballs). `ede_program()` passes `EDE_PROGRAM_VERSION` to the compiler, and `EDE_APPLICATION` makes every program answer `--version` with `<name> x.y.z` before opening anything. Programs without that macro (`ede-calc`, `ede-shutdown`, `ede-output-power`, `ede-tip-compiler`, `ede-compositor` and the five games) do it themselves. About and bug reports show only `x.y`.
- **Checked by:** `component.yml` runs `--version` on every installed binary of every component and requires `^name [0-9]+\.[0-9]+\.[0-9]+$`; `ede-core` has a `ctest` for it (`version-arg`); `ede-compositor` too; `ede-games` checks its five games. `tools/check/version-traces.sh` finds a `project()` outside the common series or not ending in `.0`, and a minimum version of an EDE package in a development series, in CMake files and in documents. The tags `v2.99.0` were created on 2026-12-18 and the real count already shows (for example `ede-calc 2.99.1`).
- **Limit:** `ede-compositor` and `ede-games` do not use `ede-core`, so their third digit stays 0 (your decision).

### 3.6 Every file has a copyright and a licence

- **Decision** (you, 2026-12-18): programs and the compositor `GPL-2.0-or-later`; `ede-core` (edelib) `LGPL-2.0-or-later`; no move to GPL 3. Our own files carry `SPDX-FileCopyrightText: <year> Jose Reina Leon` (a single year, no ranges); files that already name an author keep it. Code from other projects keeps its own notice and is **not** given our header.
- **Why:** the licence of each file is machine-readable, the reused code stays attributed, and nobody has to guess.
- **How:** `COPYING` and `LICENSES/<id>.txt` in each repository; an SPDX header in each C/C++ file; a `REUSE.toml` for everything else (data, docs, build files). The helper `tools/helpers/spdx.py` did this once per repository: it leaves a file alone if it already has an identifier, mirrors existing holders, and *lists without touching* any file whose notice names another origin (FLTK, IceWM, Red Hat, ...) so that you decide. The `reuse` job of `component.yml` runs `reuse lint`.
- **Open:** licences of `ede-data`, `ede-fltk`, `ede-themes` and `ede-files`; the 13 FLTK-copyright files of `ede-core`; `flCalc` in `ede-calc`; `CpuMonitor.cpp`; the xdgmime headers; FLU in `ede-files`; the Mersenne Twister in `equbix` (all in your pending list).
- **Limit:** `reuse-strict: false` (the job runs and shows findings but does not fail) is used in four repositories that wait for a licence to be clarified (`ede-calc`, `ede-applet-cpu-monitor`, `ede-data`, `ede-files`). The rule is that it is never used to hide a new file without a header. `ede-core`, `ede-games`, `ede-compositor`, `ede-fltk` and `ede-themes` have their own CI and no `reuse lint` job yet.

### 3.7 Dependencies are declared once and checked against the code

- **Decision** (you, 2026-12-18): each module must build on its own with only what it needs, and you can work with a part of the project (`tools/build.sh MODULE`).
- **Why:** if the declared dependencies say less than the `CMakeLists.txt`, a build from a clean prefix fails; if they say more, people build what they do not need.
- **How:** `tools/modules.txt` has one line per module (`module: BUILD | RUN`). `tools/build.sh` computes the closure and calls `build-all.sh` with only those modules, in the order of the repository lists. `tools/check/modules.sh` checks that the file agrees with the repository lists, that the build dependencies have no cycle and that the order builds each module after its dependencies; with clones it also compares the `find_package(ede-*)` of each `CMakeLists.txt` (the BUILD column) and the "Depends on" of each `CLAUDE.md` (BUILD plus RUN). It was tested with five injected faults (unknown module, cycle, wrong order, missing build dependency, dropped run dependency) and caught all of them.
- **Limit:** `build.sh` was tested for the chains and the final call, but not by a real full compilation in the cloud session (no FLTK there); the CI of each component is what compiles.

### 3.8 The CI builds on the platform that counts

- **Decision** (you, 2026-12-17): Debian sid only; Debian 13 is out of the plan and of the CI.
- **How:** `component.yml` runs in a `debian:sid` container: it builds FLTK with EDE's patches (`ede-fltk`), installs `ede-core` (and `ede-panel`, for applets), then configures, builds, runs `ctest` if the component has tests, installs into a staging directory and runs the `--version` check on every installed binary. Each component's `ci.yml` is only a call to it, so a change to the quality bar is made once, in `ede`. The workflow checks out with `fetch-depth: 0`, which the version count needs.
- **Compositor:** `ede-compositor` has its own CI because it needs wlroots 0.20: a release build, a sanitizers build (ASan and UBSan), an analyser build (`-fanalyzer`), all with `-Werror`, and a separate clang-tidy job. The measures (section 5.1 of `08-compositor.md`) are: `-Wall -Wextra -Wshadow -Wconversion -Wformat=2 -Wstrict-prototypes`; `_FORTIFY_SOURCE=3`, stack protector, stack-clash protection, CET, zero-initialisation of automatic variables, PIE and full RELRO; every allocation and system call checked; strings always with a length; everything that arrives through the socket treated as untrusted. The headless suite had 11 tests when this was written.
- **Your rule behind it:** "security to the maximum" (2026-12-16), which also holds for the C++ of the rest of EDE.

### 3.9 The real screen is the test that counts

- **Decision** (you): a change is not accepted because the CI is green; it is accepted when it was tried on the real screen of `ede-sid`. The CI proves that it builds and that the headless tests pass; only the screen shows how it looks and feels.
- **How:** each `CLAUDE.md` has a list of tests with a state mark (not tried, partly, done), and `docs/03-test-order.md` gives the order, from most to least important. `STATUS.md` records what was tested and when.
- **Open:** the tests of 8.1.6 and 8.1.7 are still waiting for you (they are in your pending list).

### 3.10 Documents record what is merged, not what is planned

- **Decision** (you, after the audit of 2026-12-17): `docs/STATUS.md` is updated **after** a merge, never before; the component's `CLAUDE.md` is updated in the same commit as the change.
- **Why:** the audit found the state written before the merges of 8.1.7 had never been corrected, so the restart point was wrong.
- **How:** it is a rule (rules 6 and 7 of the core) and it is part of "done". No script checks it (gap 5).

## 4. What the checks have caught, and what went wrong

Real events of 2026-12-17 and 2026-12-18, so you can see the system working and where it did not:

- **The `pre-push` hook stopped a push to `main`.** That is what it is for; it was released only with your explicit "fusiona".
- **A bug in my own tool:** `new-series.sh` first rewrote the `cmake_minimum_required` line too. Found by testing it before using it; now it changes only the first `project()` line, and `--tags` skips folders that are not checked out.
- **`version-traces.sh` failed outside a repository** and, when run with no arguments, checked nothing because the submodule folders were empty. Fixed with a fallback and by passing the clones explicitly.
- **The CI of `ede-games` failed twice** for missing build packages (`fluid`, then the EGL/GL development packages). It could only be seen in CI because the cloud session has no FLTK, which is exactly why CI is the arbiter of compiled code.
- **`english.sh` run inside `ede-core`** flags `test/test.desktop`, a translated test fixture that predates the rule. It is not run in `ede-core`'s CI, so it did not show; before enabling it there, that file has to be handled.
- **My mistake today:** the script that deleted merged branches also deleted three `ede-core` branches that `STATUS.md` said to keep (`claude/C01-deps`, `claude/C15-wayland`, `claude/split-prep`). They were ancestors of `main`, so no commit was lost, and I recreated them at the same commits. The cause: I built the list from my own stale remote references and did not cross-check it with the "keep" list. Lesson, now my practice: build a deletion list from `git ls-remote`, subtract every branch that a document says to keep, and only then ship the script.
- **A confusion with file names on your phone:** two downloads with the same name made you run an old, empty script. Scripts I send you now carry a new name each time (`-v2`).

## 5. What is not covered yet (honest list)

1. **The hooks are advisory.** They run on the machine where they are installed (`tools/hooks/install.sh`) and `git push --no-verify` skips them. GitHub's own branch protection on `main` would make the rule binding for every clone; I have not checked whether it is enabled. Your decision whether to turn it on.
2. **`english.sh` is a heuristic** (no Spanish without accents) and runs only in the CI of `ede`; the components are not checked for English by CI, only their commit messages by the local hook.
3. **`no-x11.sh` and `version-traces.sh` run by hand**, not in CI. Putting them in `component.yml` would make them binding for every component (a small change, to decide).
4. **`reuse lint` is not strict in four repositories** and absent from five (section 3.6).
5. **Nothing checks that a `CLAUDE.md` was updated in the same commit** or that `STATUS.md` was updated after a merge; they are conventions.
6. **No compiled-code verification in the cloud session** (no FLTK): every claim that something builds rests on the CI.
7. **Real-screen tests pending:** 8.1.6 and 8.1.7.
8. **The rules by topic depend on Claude consulting the table.** Only the 10 core rules are always loaded; the others (`docs/rules/*.md`) are read when Claude is about to do that kind of thing. If it acts without looking at `docs/rules/README.md`, that rule is not in play, unless a script also enforces it (hooks and checks do not depend on Claude's attention; the rest of the rules do). Core rule 10 exists to reduce this risk, but nothing checks that it was followed.
9. **`ede-files` CI fails by design** until it is ported, and `ede-fltk`, `ede-themes` and `ede-files` have no CMake project of their own yet.

## 6. Running the checks by hand

From a clone of `ede` (in the VM: `~/ede-work/repos/ede`):

```sh
bash tools/check/structure.sh      # needs no submodule checked out
bash tools/check/english.sh
bash tools/check/modules.sh        # with a folder of clones: bash tools/check/modules.sh ~/ede-work/repos
bash tools/hooks/install.sh        # activate the hooks in this clone
```

From inside a component:

```sh
bash ~/ede-work/repos/ede/tools/check/no-x11.sh .
bash ~/ede-work/repos/ede/tools/check/version-traces.sh .
reuse lint
```

To build a component with only what it needs: `bash tools/build.sh --prefix ~/ede-work/install MODULE` (add `--list` to see the chain first).

## 7. Adding or changing a rule

1. Say it to Claude, or change the file in `docs/rules/` yourself: the rule comes first.
2. If a script can check it, it goes in `tools/check/` (header: why it exists and that it must not be weakened; one line per finding; non-zero exit on failure), tested with a case that must fail and one that must pass.
3. Run it in `ede`'s `ci.yml` or in `component.yml`.
4. Add its row to the table of `docs/rules/README.md`.

---

# Appendix: the scripts

Copies of 2026-12-18. `tools/helpers/commit.sh` and `tools/helpers/spdx.py` are helpers of Claude's cloud session: their paths (`/home/claude/...`) are those of that workspace.

### `tools/hooks/install.sh`

```bash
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
```

### `tools/hooks/pre-commit`

```bash
#!/usr/bin/env bash
# Checks the identity of the commit.
#
# WHY THIS EXISTS: every commit is made as Jose Reina Leon <jreinaleon@gmail.com>
# (docs/rules/workflow.md); a wrong identity is hard to fix once it is pushed.
# DO NOT remove this hook; set the identity (git -c user.name=... -c user.email=...).
ident=$(git var GIT_AUTHOR_IDENT)
case "$ident" in
  "Jose Reina Leon <jreinaleon@gmail.com> "*) exit 0 ;;
esac
echo "pre-commit: the identity must be 'Jose Reina Leon <jreinaleon@gmail.com>', not: ${ident% * *}" >&2
exit 1
```

### `tools/hooks/commit-msg`

```bash
#!/usr/bin/env bash
# Checks a commit message: attribution line present and no Spanish text.
#
# WHY THIS EXISTS: Jose's rules (docs/rules/workflow.md and language.md): commit messages are
# in English, and the session's attribution line ends every commit made with Claude.
# DO NOT remove this hook to make a commit pass; fix the message.
msg=$(cat "$1")
case "$msg" in Merge\ *|Revert\ *) exit 0 ;; esac   # messages that git writes itself
if ! grep -q '^Co-Authored-By: Claude <noreply@anthropic.com>$' "$1"; then
  echo "commit-msg: the message must end with the line 'Co-Authored-By: Claude <noreply@anthropic.com>'." >&2
  exit 1
fi
if LC_ALL=C grep -qE $'(\xc3\xa1|\xc3\xa9|\xc3\xad|\xc3\xb3|\xc3\xba|\xc3\xb1|\xc3\x81|\xc3\x89|\xc3\x8d|\xc3\x93|\xc3\x9a|\xc3\x91|\xc2\xbf|\xc2\xa1)' "$1"; then
  echo "commit-msg: commit messages are in English (accented letters found)." >&2
  exit 1
fi
exit 0
```

### `tools/hooks/pre-push`

```bash
#!/usr/bin/env bash
# Refuses to push to main or master unless EDE_ALLOW_MAIN=1 is set for that push.
#
# WHY THIS EXISTS: Jose's rule (docs/rules/workflow.md): nobody pushes to main without his
# explicit OK for that push. Work goes to claude/<topic> branches; main is merged with
# --ff-only after his OK, and the remote is checked afterwards.
# The variable is not a convenience: set it ONLY for the one command that Jose has just
# approved in this conversation (EDE_ALLOW_MAIN=1 git push ...). Never export it, never put
# it in a script or a profile. DO NOT remove this hook or edit the refs it protects.
zero=0000000000000000000000000000000000000000
while read -r local_ref local_sha remote_ref remote_sha; do
  case "$remote_ref" in
    refs/heads/main|refs/heads/master)
      if [ "${EDE_ALLOW_MAIN:-}" != 1 ]; then
        echo "pre-push: refusing to push to ${remote_ref#refs/heads/} without Jose's explicit OK." >&2
        echo "pre-push: push a claude/<topic> branch instead (docs/rules/workflow.md)." >&2
        exit 1
      fi
      if [ "$local_sha" != "$zero" ] && [ "$remote_sha" != "$zero" ] && \
         ! git merge-base --is-ancestor "$remote_sha" "$local_sha" 2>/dev/null; then
        echo "pre-push: this push to ${remote_ref#refs/heads/} is not a fast-forward; main is only moved with --ff-only." >&2
        exit 1
      fi
      ;;
  esac
done
exit 0
```

### `tools/check/structure.sh`

```bash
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
```

### `tools/check/english.sh`

```bash
#!/usr/bin/env bash
# Flags Spanish text in the tracked files of this repository.
#
# WHY THIS EXISTS: everything pushed to GitHub is in English (Jose, 2026-12-17); the only
# exception is the translations of the desktop and of the compositor. A Spanish sentence is
# the easiest thing to push by accident, because the conversation with Jose is in Spanish.
#
# It is a HEURISTIC: it looks for letters and marks that English does not use (accented
# vowels, n with tilde, inverted ? and !). It cannot see Spanish written without them, so it
# does not replace reading what you write. Translation catalogues and binary files are exempt.
# DO NOT add a file to the exemptions to make a change pass: translate it. If a file really
# must contain such characters (a name, a quotation), say why in docs/rules/language.md.
# Whole UTF-8 sequences are matched with an alternation, not a bracket expression: in a locale
# that is not UTF-8 a bracket compares single bytes and would also match symbols such as the
# plus-minus sign or arrows, which share bytes with the accented letters.
export LC_ALL=C
# Written as UTF-8 byte escapes so that this file does not match its own check.
pat=$'(\xc3\xa1|\xc3\xa9|\xc3\xad|\xc3\xb3|\xc3\xba|\xc3\xb1|\xc3\x81|\xc3\x89|\xc3\x8d|\xc3\x93|\xc3\x9a|\xc3\x91|\xc2\xbf|\xc2\xa1)'
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
fail=0
while IFS= read -r f; do
  [ -f "$f" ] || continue
  case "$f" in
    *.po|*.pot|*.png|*.jpg|*.jpeg|*.xpm|*.svg|*.gif|*.ico|*.tar|*.gz|*.xz|*.zip|*.ttf|*.otf) continue ;;
  esac
  if grep -IqE "$pat" -- "$f"; then
    n=$(grep -cE "$pat" -- "$f")
    echo "english: $f has $n line(s) with Spanish characters"
    fail=1
  fi
done < <(git ls-files)
[ "$fail" -eq 0 ] && echo "english: OK"
exit "$fail"
```

### `tools/check/no-x11.sh`

```bash
#!/usr/bin/env bash
# Usage: no-x11.sh [DIR]   (default: the current directory)
# Looks for X11 code in the sources under DIR. Run it inside a component, or over the whole
# tree after `git submodule update --init`.
#
# WHY THIS EXISTS: EDE 3.0 is Wayland only (Jose, 2026-12-16): no X11 code and no XWayland.
# Old code recovered from EDE 1.x and 2.x is full of it (X11/Xlib.h, FL/x.H, XOpenDisplay...).
# DO NOT add exemptions to make a change pass; port the code. The original sources kept for
# history under original/ and tools/legacy/ are not checked.
set -u
dir=${1:-.}
cd "$dir" || exit 2
pat='#\s*include\s*[<"](X11/|FL/x\.H|GL/glx\.h|xcb/)|XOpenDisplay|fl_display|fl_xid|fl_window\b|XInternAtom'
hits=$(grep -rnIE --include='*.c' --include='*.cpp' --include='*.cc' --include='*.h' --include='*.hpp' \
        --include='*.cxx' --include='*.H' --include='*.fl' --exclude-dir=.git --exclude-dir=build \
        --exclude-dir=original --exclude-dir=legacy -e "$pat" . || true)
if [ -n "$hits" ]; then
  echo "no-x11: X11 code found:"
  echo "$hits" | head -40
  n=$(echo "$hits" | wc -l); [ "$n" -gt 40 ] && echo "no-x11: ... and $((n - 40)) more"
  exit 1
fi
echo "no-x11: OK"
```

### `tools/check/version-traces.sh`

```bash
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
```

### `tools/check/modules.sh`

```bash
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
```

### `tools/helpers/commit.sh`

```bash
#!/bin/bash
# usage: commit.sh repo "message"
# Helper of Claude's cloud session: the paths (/home/claude/...) are the ones of that workspace.
# Commits everything in /home/claude/<repo> as Jose and pushes the CURRENT branch.
#
# Rules this script keeps (docs/rules/workflow.md in the ede repository):
#  - it never pushes to main or master (the pre-push hook would refuse anyway);
#  - the identity and the attribution line are always set;
#  - in a repository with submodules, `git add -A` drops every submodule whose folder is empty,
#    so the submodules that HEAD has are registered again afterwards. If a submodule was moved
#    or removed on purpose, commit by hand with `git update-index` instead of using this script.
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
git -c user.name="Jose Reina Leon" -c user.email=jreinaleon@gmail.com commit -q -m "$2

Co-Authored-By: Claude <noreply@anthropic.com>" && git -c push.negotiate=true push -q -u origin HEAD 2>&1 | grep -v '^remote' ; git --no-pager log --oneline -1
```

### `tools/helpers/spdx.py`

```python
#!/usr/bin/env python3
"""Helper of Claude's cloud session (run once per repository, already applied to all of them).
Adds SPDX headers to the C/C++ sources of one repository and a REUSE.toml for the rest.

usage: spdx.py REPO_DIR LICENSE_ID [--skip PATH ...]

Rules (decided with Jose, 2026-12-18):
 - a file that already has SPDX-License-Identifier is left alone;
 - the existing copyright holders are mirrored as SPDX-FileCopyrightText, never replaced;
 - a file with no copyright notice gets "2026 Jose Reina Leon";
 - a file whose notice names another licence or origin (FLTK, Red Hat, IceWM, ...) is NOT touched
   and is listed, so that Jose decides.
"""
import re, subprocess, sys, pathlib

repo = pathlib.Path(sys.argv[1])
lic = sys.argv[2]
skip = set(sys.argv[sys.argv.index('--skip') + 1:]) if '--skip' in sys.argv else set()

SRC = ('.cpp', '.h', '.c', '.cxx', '.hpp', '.cc')
FOREIGN = re.compile(r'Lesser|Library General|Academic Free|Spitzak|\bFLTK\b|Fast Light|Red Hat|IceWM|LeFebvre|'
                     r'Ohio|Matsumoto|Marko Macek|Blandford|Clasen|Psychosoft|MIT License|\bBSD\b', re.I)
COPY = re.compile(r'Copyright\s*(?:\(c\)|\(C\)|©)?\s*((?:\d{4}\s*[-,]\s*)*\d{4})\s*(?:by\s+)?([^\n*]*?)\s*\.?\s*(?:\*/)?\s*$',
                  re.I)

files = subprocess.run(['git', '-C', str(repo), 'ls-files'], capture_output=True, text=True, check=True).stdout.split('\n')
touched, foreign, other = [], [], []
for rel in filter(None, files):
    if rel in skip or rel.startswith('LICENSES/'):
        continue
    p = repo / rel
    if not rel.endswith(SRC):
        other.append(rel)
        continue
    raw = p.read_bytes()
    try:
        text, enc = raw.decode('utf-8'), 'utf-8'
    except UnicodeDecodeError:
        text, enc = raw.decode('latin-1'), 'latin-1'
    head = '\n'.join(text.split('\n')[:60])
    if 'SPDX-License-Identifier' in head:
        continue
    notice = [l for l in head.split('\n') if re.search(r'copyright|licen[cs]e|\(c\)|©|based on|derived|imported from', l, re.I)]
    if any(FOREIGN.search(l) for l in notice):
        foreign.append(rel)
        continue
    holders = []
    for line in head.split('\n'):
        line = re.sub(r'^[\s*/#]+', '', line)
        m = COPY.match(line)
        if m and m.group(2):
            yrs = re.sub(r'\s+', '', m.group(1)).replace(',', ', ')
            holders.append(f'{yrs} {m.group(2).strip()}')
    if not holders:
        holders = ['2026 Jose Reina Leon']
    hdr = ''.join(f'// SPDX-FileCopyrightText: {h}\n' for h in dict.fromkeys(holders))
    hdr += f'// SPDX-License-Identifier: {lic}\n\n'
    p.write_bytes((hdr + text).encode(enc))
    touched.append(rel)

# Everything that is not a C/C++ source is covered by REUSE.toml (data, docs, build files).
globs = sorted({rel for rel in other if not rel.startswith('COPYING')})
if globs:
    body = 'version = 1\n\n[[annotations]]\npath = [\n' + ''.join(f'  "{g}",\n' for g in globs) + ']\n'
    body += f'precedence = "aggregate"\nSPDX-FileCopyrightText = "2026 Jose Reina Leon"\nSPDX-License-Identifier = "{lic}"\n'
    (repo / 'REUSE.toml').write_text(body)
print(f'{repo.name}: annotated={len(touched)} foreign(skipped)={foreign} covered-by-toml={len(globs)}')
```

### `.github/workflows/component.yml`

```yaml
# Reusable workflow for the EDE component repositories (one repository per component).
# A component calls it from its own .github/workflows/ci.yml:
#
#   jobs:
#     build:
#       uses: jreinaleon/ede/.github/workflows/component.yml@main
#       with:
#         panel-sdk: false   # true for ede-applet-* repositories
#         reuse-strict: true # false only while a repository has files without a licence header
#
# Besides the build there is a `reuse lint` job: every file must carry its copyright and licence
# (SPDX headers or REUSE.toml, see docs/rules/versions-and-headers.md). With `reuse-strict: false`
# the job still runs and shows its findings, but a failure does not fail the workflow. Do not use
# that to hide a new file without a header: fix the file. It is meant for the few repositories
# that wait for a licence to be clarified (their CLAUDE.md says which file and why).
#
# On Debian sid it builds FLTK with EDE's patches (ede-fltk), installs ede-core (edelib)
# and, for applets, ede-panel (its SDK), then configures, builds, tests (if the component
# has tests) and installs the component.
name: EDE component

on:
  workflow_call:
    inputs:
      panel-sdk:
        description: Also build and install ede-panel, for its applet SDK
        type: boolean
        default: false
      reuse-strict:
        description: Fail the workflow when `reuse lint` finds a file without copyright or licence
        type: boolean
        default: true

jobs:
  reuse:
    runs-on: ubuntu-latest
    container: debian:sid
    continue-on-error: ${{ !inputs.reuse-strict }}
    steps:
      - name: Install git and reuse
        run: |
          apt-get update
          apt-get install -y --no-install-recommends git ca-certificates reuse

      - uses: actions/checkout@v4

      - name: reuse lint
        run: reuse lint

  build:
    runs-on: ubuntu-latest
    container: debian:sid
    env:
      PREFIX: /opt/ede
    steps:
      - name: Install git
        run: |
          apt-get update
          apt-get install -y --no-install-recommends git ca-certificates

      - uses: actions/checkout@v4
        with:
          path: component
          fetch-depth: 0   # the third digit of the version is the number of commits since the tag

      - name: Get the EDE build scripts and dependencies
        run: |
          git clone --depth 1 https://github.com/${{ github.repository_owner }}/ede.git ede
          git clone --depth 1 https://github.com/${{ github.repository_owner }}/ede-fltk.git ede-fltk
          git clone --depth 1 https://github.com/${{ github.repository_owner }}/ede-core.git ede-core
          apt-get install -y --no-install-recommends $(grep -hvE '^\s*(#|$)' ede/tools/deps-build.txt)

      - name: FLTK with EDE's patches
        run: |
          ede-fltk/build-fltk.sh "$PWD/build" "$PREFIX"
          cmake --install build/fltk

      - name: ede-core
        run: |
          cmake -S ede-core -B build/ede-core -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_PREFIX_PATH="$PREFIX" \
            -DEDELIB_BUILD_TESTS=OFF -DEDELIB_BUILD_EXAMPLES=OFF
          cmake --build build/ede-core
          cmake --install build/ede-core

      - name: ede-panel (applet SDK)
        if: inputs.panel-sdk
        run: |
          git clone --depth 1 https://github.com/${{ github.repository_owner }}/ede-panel.git ede-panel
          cmake -S ede-panel -B build/ede-panel -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_PREFIX_PATH="$PREFIX"
          cmake --build build/ede-panel
          cmake --install build/ede-panel

      - name: Build the component
        run: |
          cmake -S component -B build/component -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_PREFIX_PATH="$PREFIX"
          cmake --build build/component

      - name: Test
        run: |
          if [ -f build/component/CTestTestfile.cmake ]; then
            ctest --test-dir build/component --output-on-failure
          else
            echo "no tests"
          fi

      - name: Install
        run: DESTDIR="$PWD/stage" cmake --install build/component

      # Every program answers "--version" with "<name> x.y.z" before it starts anything (no display
      # needed). Scripts are skipped: only compiled programs are checked.
      - name: Programs answer --version
        run: |
          export LD_LIBRARY_PATH="$PREFIX/lib:$PREFIX/lib/x86_64-linux-gnu:$PWD/stage$PREFIX/lib:$PWD/stage$PREFIX/lib/x86_64-linux-gnu"
          bad=0
          for f in "$PWD/stage$PREFIX"/bin/*; do
            [ -f "$f" ] && [ -x "$f" ] || continue
            [ "$(head -c4 "$f" | tail -c3)" = ELF ] || continue
            name=$(basename "$f")
            out=$("$f" --version 2>&1) || true
            if printf '%s\n' "$out" | grep -Eqx "$name [0-9]+\.[0-9]+\.[0-9]+"; then
              echo "ok: $out"
            else
              echo "FAIL: $name --version printed: $out"
              bad=1
            fi
          done
          exit $bad
```

### `.github/workflows/ci.yml`

```yaml
# The meta repository has no program of its own: it holds the documents and the scripts that
# build and package the others. This checks that the scripts are well formed and that the lists
# of repositories have no duplicates. Each component builds in its own repository
# (component.yml, which this repository also publishes).
name: CI

on:
  push:
  pull_request:
  workflow_dispatch:

jobs:
  scripts:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4

      - name: Shell syntax
        run: |
          for f in tools/*.sh tools/cloud/*.sh tools/check/*.sh tools/hooks/* tools/helpers/*.sh; do
            echo "bash -n $f"
            bash -n "$f"
          done

      - name: Python helpers compile
        run: python3 -m py_compile tools/helpers/spdx.py

      - name: Repository lists
        run: |
          for list in tools/repos.txt tools/repos-next.txt; do
            dup=$(grep -vE '^\s*(#|$)' "$list" | sort | uniq -d)
            if [ -n "$dup" ]; then echo "duplicates in $list: $dup"; exit 1; fi
          done
          both=$(grep -vE '^\s*(#|$)' tools/repos.txt tools/repos-next.txt | cut -d: -f2 | sort | uniq -d)
          if [ -n "$both" ]; then echo "in both lists: $both"; exit 1; fi

      # The rules that a script can check (docs/rules/README.md says which). They read only the
      # index and the tracked files, so the submodules are not needed.
      - name: Structure of the tree
        run: bash tools/check/structure.sh

      - name: Language of the repository
        run: bash tools/check/english.sh

      - name: Dependencies of the modules
        run: bash tools/check/modules.sh
```

