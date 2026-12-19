# Quality: what is checked, where, and what to do when a check fails

This file is the map of the quality measures. The rules themselves are in the other files of this folder; here is where each one is enforced, so you know what will stop you and what will not.

## Where each thing is checked

| Layer | What it catches | Runs |
|---|---|---|
| `tools/hooks/` (`pre-commit`, `commit-msg`, `pre-push`) | wrong identity, missing attribution line, Spanish in a commit message, a push to `main` or `master` without Jose's OK or that is not fast-forward | on your machine; install once per clone with `tools/hooks/install.sh` |
| `tools/check/structure.sh` | a submodule is left, level READMEs and repository lists disagree with the component folders | CI of `ede` |
| `tools/check/english.sh` | accented letters or Spanish punctuation in tracked files (heuristic) | CI of `ede` |
| `tools/check/modules.sh` | `tools/modules.txt` disagrees with the repository lists, has a cycle, or (with clones) with each `find_package()` and "Depends on" | CI of `ede` |
| `tools/check/no-x11.sh` | X11 includes and calls in C and C++ | by hand in a component or over the tree |
| `tools/check/version-traces.sh` | a `project()` outside the series or ending in a number other than `.0`; a minimum version of an EDE package in a development series | by hand, over the clones |
| `component.yml` (every component) | the build on Debian sid, `ctest`, install, `--version` of every installed binary, `reuse lint` | CI of each component |
| CI of `ede-compositor` | `-Werror`, ASan/UBSan, `-fanalyzer`, clang-tidy, the headless test suite | CI of that repository |
| The real screen of `ede-sid` | what no script can see | Jose |

Nothing here replaces testing the behaviour: "done" is in [`build-and-test.md`](build-and-test.md).

## When a check fails

- Fix the change, not the check. Do not add an exemption, widen a pattern, relax a threshold, skip a hook with `--no-verify`, or set `reuse-strict: false` to make something pass. If the rule is wrong, change the rule file first, with Jose, then the script.
- `EDE_ALLOW_MAIN=1` is only for the single push to `main` that Jose has just approved in this conversation: never exported, never in a script.
- The checks are heuristics in places (`english.sh` does not see Spanish without accents; `no-x11.sh` is a pattern search). A clean result is not proof: read what you wrote.
- No FLTK is installed in the cloud session, so the compiled code is verified by the CI on GitHub: look at the run, do not assume it passed.

## Adding a check

1. Write it in `tools/check/`, with a header comment that says **why it exists** and that it must not be weakened; exit non-zero on failure and print one line per finding.
2. Test it with a case that must fail as well as one that must pass.
3. Run it in `.github/workflows/ci.yml` (or `component.yml` if it concerns every component).
4. Add its row to the table of [`README.md`](README.md) and, if it is a new rule, to the topic file.

## Reports for Jose

`docs/for-jose/` holds documents written for Jose, not for you. Do not read, quote or use them unless Jose asks you to in the current conversation.
