# apps

> **Preview.** This layout is a proposal on the branch `claude/restructure`. Every folder below is a git submodule pinned to the `main` of its repository; nothing in the component repositories has changed.

Applications and data of EDE that are neither session services nor settings tools.

| Component | What it is |
|---|---|
| [`ede-about`](ede-about/) | The "About EDE" window |
| [`ede-help`](ede-help/) | Opens the EDE help in the preferred browser (script) |
| [`ede-tip`](ede-tip/) | Tips of the day (ede-tip-compiler and tips/) |
| [`ede-calc`](ede-calc/) | Scientific calculator |
| [`ede-image-view`](ede-image-view/) | Image viewer |
| [`ede-games`](ede-games/) | Small games for EDE. main holds the original ede-games 1.0 sources (eFLTK, autotools, GPL-2+), unmodified except that the CVS metadata directories were left out |
| [`efiler`](efiler/) | File manager of EDE Desktop 3.0 |
| [`ede-themes`](ede-themes/) | The 17 window-manager themes of EDE 1.x |
| [`ede-dialog`](ede-dialog/) | Dialogs for scripts (messages, questions, inputs) |
| [`ede-bug-tools`](ede-bug-tools/) | ede-crasher (dialog shown when a program crashes, started by ede-launch) and ede-bug-report (opens a GitHub issue) |

`efiler` is not ported yet and `ede-themes` is parked; see their `CLAUDE.md`.
