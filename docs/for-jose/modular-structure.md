<!--
NOT FOR CLAUDE. This document was written for Jose. Claude must not read, quote or use it
unless Jose asks for it in the current conversation.
-->

# Modular structure of EDE Desktop 3.0

> **For Jose, not for Claude.** Situation of 2026-12-18. The data of the big table are generated from `tools/modules.txt` and `.gitmodules` on that day (later, `tools/components.sh`); **the repository wins** if they differ.
> **Update 2026-12-19:** the components are now subtrees of `ede` (full history), not submodules. The tree is the source of truth; the original repositories are to be archived. See `docs/rules/structure.md`.

## 1. The idea

EDE is not one program but **42 components, each one a repository of its own** under `github.com/jreinaleon`, and a **meta-repository `ede`** that holds the documents, the scripts and, as *subtrees* (folders with their full history), every component. You asked for three things, and the structure is built around them:

1. **Each module compiles on its own.** `ede-calc` does not even need the common library; an application with two or three dependencies compiles with only those.
2. **You can work with only a part** of the project, without downloading or building everything.
3. **A release of the whole is one tag of `ede`** that fixes every component at a known commit.

Discarded alternatives: a single repository with everything (a monorepo) and git subtree. The reason is that each component has its own history, its own CI and, later, its own maintenance branches, and a fix of a released version must be able to travel on its own.

## 2. The levels

The components are arranged in folders by level, from what everything stands on to what the user sees. Each level has a `README.md` with a table of its components.

```text
ede/
  base/               ede-fltk  ede-core  ede-data
  compositor/         ede-compositor
  session/            ede-session  ede-launch  ede-autostart  ede-shutdown
                      ede-screen-lock  ede-notify-daemon  ede-bug-tools
  panel-and-desktop/  ede-panel  ede-desktop
    applets/          11 applets of the panel
  settings/           ede-conf (control centre)
    tools/            8 settings tools
  apps/               ede-about  ede-help  ede-tip  ede-calc  ede-image-view
                      ede-files  ede-dialog
  games/              this folder IS the repository ede-games (five games)
  artwork/            ede-themes
  original/           only a README: the archive of the original EDE (not created)
  docs/  tools/  .github/   documents, scripts, reusable CI
```

Rules of placement (checked by `tools/check/structure.sh`): the panel and the desktop go together; a settings tool with the category `X-EDE-Settings` goes in `settings/tools/`; a program that starts with the session goes in `session/`; a game goes in `games/`; visual material goes in `artwork/`. Folder names are in English.

## 3. The dependencies

Two kinds, declared **once** in `tools/modules.txt`:

- **BUILD:** what has to be installed to compile the module (the `find_package(ede-*)` of its `CMakeLists.txt`). Only the direct ones; the rest arrive through them.
- **RUN:** what it needs when it runs (started or read by it). Citations between modules that would make a cycle (for example `ede-launch` and `ede-bug-tools`) are RUN only.

```mermaid
flowchart TD
  fltk[ede-fltk<br/>FLTK 1.4.3 + EDE patches] --> core[ede-core<br/>edelib + CMake rules]
  core --> prog[programs of session, settings and apps<br/>23 modules, each builds alone]
  core --> data[ede-data]
  core --> panel[ede-panel<br/>+ applet SDK]
  panel --> app[11 applets]
  comp[ede-compositor<br/>C23, wlroots 0.20] -.no dependency on EDE.- core
  games[ede-games<br/>FLTK only] -.no dependency on EDE.- core
```

Consequences of this shape: there is no cycle; a program only ever needs `ede-fltk`, `ede-core` and, if it is an applet, `ede-panel`; `ede-calc` can be built with only FLTK; and the compositor and the games build without any other EDE part.

Full table (build and run dependencies of every component):

| Component | Level | Needs to build | Needs to run | Note |
|---|---|---|---|---|
| `ede-core` | `base/` | `ede-fltk` | — | |
| `ede-data` | `base/` | `ede-core` | — | |
| `ede-fltk` | `base/` | — | — | |
| `ede-compositor` | `compositor/` | — | — | |
| `ede-autostart` | `session/` | `ede-core` | — | |
| `ede-bug-tools` | `session/` | `ede-core` | `ede-launch` | |
| `ede-launch` | `session/` | `ede-core` | `ede-bug-tools` | |
| `ede-notify-daemon` | `session/` | `ede-core` | — | |
| `ede-screen-lock` | `session/` | `ede-core` | — | |
| `ede-session` | `session/` | `ede-core` | `ede-desktop`, `ede-panel`, `ede-notify-daemon`, `ede-autostart` | |
| `ede-shutdown` | `session/` | `ede-core` | — | |
| `ede-desktop` | `panel-and-desktop/` | `ede-core` | `ede-data` | |
| `ede-panel` | `panel-and-desktop/` | `ede-core` | `ede-data` | |
| `ede-applet-battery-monitor` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-applet-clock` | `panel-and-desktop/applets/` | `ede-panel` | `ede-timedate` | |
| `ede-applet-cpu-monitor` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-applet-keyboard-layout` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-applet-mem-monitor` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-applet-pager` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-applet-quick-launch` | `panel-and-desktop/applets/` | `ede-panel` | `ede-launch` | |
| `ede-applet-start-menu` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-applet-system-tray` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-applet-taskbar` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-applet-volume` | `panel-and-desktop/applets/` | `ede-panel` | — | |
| `ede-conf` | `settings/` | `ede-core` | — | |
| `ede-appearance` | `settings/tools/` | `ede-core` | `ede-data` | |
| `ede-desktop-conf` | `settings/tools/` | `ede-core` | `ede-desktop` | |
| `ede-input-conf` | `settings/tools/` | `ede-core` | — | |
| `ede-keyboard-conf` | `settings/tools/` | `ede-core` | `ede-session` | |
| `ede-preferred-applications` | `settings/tools/` | `ede-core` | `ede-launch` | |
| `ede-screensaver-conf` | `settings/tools/` | `ede-core` | `ede-screen-lock` | |
| `ede-shortcuts-conf` | `settings/tools/` | `ede-core` | — | |
| `ede-timedate` | `settings/tools/` | `ede-core` | — | |
| `ede-about` | `apps/` | `ede-core` | — | |
| `ede-calc` | `apps/` | `ede-core` | — | |
| `ede-dialog` | `apps/` | `ede-core` | — | |
| `ede-files` | `apps/` | — | — | not a module yet |
| `ede-help` | `apps/` | `ede-core` | `ede-launch` | |
| `ede-image-view` | `apps/` | `ede-core` | — | |
| `ede-tip` | `apps/` | `ede-core` | — | |
| `ede-games` | `games/` | — | — | not a module yet |
| `ede-themes` | `artwork/` | — | — | not a module yet |

## 4. How to work with only a part

- **One module and what it needs:** `tools/build.sh --prefix DIR MODULE`. For example `ede-applet-clock` builds `ede-fltk`, `ede-core`, `ede-panel` and the applet, in that order. Options: `--list` shows the chain without building, `--run` adds what the module needs at run time, `--no-deps` builds only the module, `--tests` runs its tests, `--pull` updates the clones.
- **Everything:** `tools/build-all.sh --deps --prefix DIR` (installs the system packages and builds in the order of `tools/repos.txt`; the compositor is in a second list, `tools/repos-next.txt`, because it needs wlroots 0.20).
- **Without the meta-repository:** each component repository has its own `CLAUDE.md` with its dependencies and its build command, so you can clone just that one.
- **A component by hand:** `cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX`, then `cmake --build build` and `cmake --install build`.

## 5. How the parts are kept together

- **Pins:** the meta-repository `ede` records, for every component, the exact commit of its `main`. On 2026-12-18 all 42 pins matched the `main` of their repositories. A pin is moved by a small branch in `ede` after the component is merged.
- **Release:** a tag of `ede` that pins every component. The start tag of a series (`v2.99.0`) is also set in every component repository, and it is what makes the third digit of each version count commits.
- **Versions:** every component is in the same series (`2.99`); only the third digit differs, and git computes it. `ede-compositor` and `ede-games` do not use `ede-core`, so their third digit stays 0.
- **CI:** a component's `ci.yml` only calls the shared workflow `ede/.github/workflows/component.yml`, which builds on Debian sid, tests, installs, checks `--version` and `reuse lint`. A change to what every component must pass is made once, there. The compositor, `ede-core`, `ede-games`, `ede-fltk` and `ede-themes` have their own CI.
- **Consistency of the tree:** `tools/check/structure.sh` (no submodule is left, level READMEs and repository lists agree with the component folders) and `tools/check/modules.sh` (`modules.txt` agrees with the lists and with the real dependencies of the code) run in the CI of `ede`.

## 6. Adding, moving or renaming a component

All of this changes together, and `structure.sh` fails if the first four disagree:

1. the component folder (added with `git subtree add`, full history; `tools/components.sh` lists it);
2. the row in the `README.md` of its level;
3. the layout section of the root `README`, if a level is new;
4. `tools/repos.txt` (or `repos-next.txt`, or the commented block for those that do not build yet);
5. `tools/modules.txt` (its build and run dependencies);
6. `docs/01-repositories.md` and the component's own `CLAUDE.md`.

Renaming a repository on GitHub is something you do (`gh api -X PATCH repos/jreinaleon/OLD -f name=NEW`); then the folder, the lists and the documents follow.

## 7. What is still open in the structure

- `ede-fltk`, `ede-themes` and `ede-files` have no CMake project of their own yet, so they have no `v2.99.0` tag and are not in `modules.txt`. `ede-files` is not ported (its CI fails until it is) and `ede-themes` is parked.
- `ede-original` (the archive of EDE 1.x, 2.0 and 2.1) does not exist: it needs the listing of your tarballs.
- Wallpapers and icon themes live inside `ede-data`; splitting them into repositories under `artwork/` is proposed, not decided.
- Working with only some components (sparse checkout) is not set up; `ede` holds all of them now, and `build-all.sh` builds the ones you name with `--only`.
- The control centre (`ede-conf`) shows only EDE tools; its grouping and whether it is a list or a grid are not decided.
- The number of Debian packages is not decided.
