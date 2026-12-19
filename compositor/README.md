# compositor

Every folder below is a component: a folder of this repository (a subtree with its full history) that is also a repository of its own on GitHub.

The window manager and display server of EDE, on wlroots 0.20 (C23). It has a level of its own because it is the largest component and the one the rest of the session depends on.

| Component | What it is |
|---|---|
| [`ede-compositor`](ede-compositor/) | The EDE Wayland compositor on top of wlroots 0.20, written in C23 (GPL-2+) |

Its plan and decision log are in [`docs/08-compositor.md`](../docs/08-compositor.md).
