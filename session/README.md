# session

> **Preview.** This layout is a proposal on the branch `claude/restructure`. Every folder below is a git submodule pinned to the `main` of its repository; nothing in the component repositories has changed.

The compositor and the services that make a session: start-up, launching programs, notifications, screen lock, shut down and crash reports.

| Component | What it is |
|---|---|
| [`ede-compositor`](ede-compositor/) | The EDE Wayland compositor on top of wlroots 0.20, written in C23 (GPL-2+) |
| [`ede-session`](ede-session/) | EDE session: startede-compositor (own compositor, ede-compositor), ede-session-autostart (the session programs) and, frozen since 2026-12-17, the labwc session  |
| [`ede-launch`](ede-launch/) | Launcher (Run Program… and EDE launches) and the D-Bus service org.equinoxproject.Launch |
| [`ede-autostart`](ede-autostart/) | XDG autostart (~/.config/autostart, /etc/xdg/autostart) |
| [`ede-shutdown`](ede-shutdown/) | Exit dialog: log out |
| [`ede-screen-lock`](ede-screen-lock/) | Screen lock |
| [`ede-notify-daemon`](ede-notify-daemon/) | Notification server org.freedesktop.Notifications |
| [`ede-bug-tools`](ede-bug-tools/) | ede-crasher (dialog shown when a program crashes, started by ede-launch) and ede-bug-report (opens a GitHub issue) |
| [`ede-dialog`](ede-dialog/) | Dialogs for scripts (messages, questions, inputs) |

The labwc session of the first versions (`startede-labwc` in `ede-session`) is frozen; see [`docs/STATUS.md`](../docs/STATUS.md).
