# EDE Desktop 3.0 — Common guidelines

These rules apply to every repository. Each repo has its own `CLAUDE.md` with the specifics; if it contradicts this document, this document wins unless the `CLAUDE.md` says the opposite explicitly.

**How the rules are organised.** The rules that apply to every action are the *core rules* in the root `CLAUDE.md`, which is always loaded. The rest live in `docs/rules/`, one file per topic, and are read only when you do that thing (the table in [`rules/README.md`](rules/README.md) says which). Whatever a script can check is also checked by `tools/check/` and `tools/hooks/`. The numbered sections below keep their old numbers so that existing references still resolve.

## 1. Project
- Modernised Equinox Desktop Environment: **Wayland only** (no X11 code), own compositor **`ede-compositor`** on wlroots 0.20 (see `08-compositor.md`), patched **FLTK 1.4** (repo `ede-fltk`), **C++23** for the programs and **C23** for the compositor. The labwc session (`startede-labwc`) is **frozen** (Jose, 2026-12-17): it is not maintained, only kept until it is decided whether to delete it.
- **One repository per component** (Jose's decision, 2026-12-10), all public under `jreinaleon`. List, dependencies and build order in `01-repositories.md`.
- Long-term goal: **every component depends only on edelib** (`ede-core`); applets also on the panel SDK. Whatever is still coupled is written down in the component's `CLAUDE.md` as pending.
- **Platform: Debian sid** (wlroots 0.20 from the distribution; Jose, 2026-12-17: everything on sid, Debian 13 is out of the plan, CI included). Targets: the sid VM `ede-sid`, real hardware with sid, and Debian 14 when it arrives. Other distributions only if they ship wlroots 0.20.
- Reference for behaviour: **Cinnamon** (the desktop Jose uses).


## 2. Way of working
Moved to [`rules/workflow.md`](rules/workflow.md) (core: branches, merging into `main` needs no approval, `CLAUDE.md` in the same commit).

## 3. Language
Moved to [`rules/language.md`](rules/language.md) (core: everything on GitHub in English).

## 4. Talking with Jose
Moved to [`rules/talking-with-jose.md`](rules/talking-with-jose.md) (core: one thing to run per answer, `git --no-pager`).

## 5. Code
Moved to [`rules/code.md`](rules/code.md) (core: Wayland only, nothing configurable in the code).

## 6. Commits
Moved to [`rules/workflow.md`](rules/workflow.md), item 7.

## 7. Building
Moved to [`rules/build-and-test.md`](rules/build-and-test.md).

## 8. Testing (before calling something done)
Moved to [`rules/build-and-test.md`](rules/build-and-test.md). The cloud test environment is described there.

## 9. Done
Moved to [`rules/build-and-test.md`](rules/build-and-test.md).

## 10. New component
Moved to [`rules/new-component.md`](rules/new-component.md); where a component goes is in [`rules/structure.md`](rules/structure.md).
