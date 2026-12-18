# base

> **Preview.** This layout is a proposal on the branch `claude/restructure`. Every folder below is a git submodule pinned to the `main` of its repository; nothing in the component repositories has changed.

What the rest of EDE is built on. Build these first; the order for everything is in [`tools/repos.txt`](../tools/repos.txt).

| Component | What it is |
|---|---|
| [`ede-core`](ede-core/) | edelib, the common library of EDE Desktop 3.0 (core, GUI and D-Bus), as shared libraries (libedelib, libedelib_gui, libedelib_dbus, SONAME 3), and the CMake pac |
| [`ede-fltk`](ede-fltk/) | FLTK 1.4.3, Wayland only, with the EDE patches |
| [`ede-data`](ede-data/) | Common data: icon themes edeneu and edeneu-svg, wallpapers, MIME types and ede-settings.conf (default appearance) |

`ede-fltk` carries EDE's patches on FLTK 1.4.3 (see its `CLAUDE.md` for the list). `ede-core` provides the CMake rules (`ede_program`, `ede_manual`) that most components use.
