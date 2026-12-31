# session

Every folder below is a component: a folder of this repository (a subtree with its full history) that is also a repository of its own on GitHub.

The services that make a session: start-up, launching programs, notifications, screen lock, shut down and crash reports. The compositor has its own level, [`compositor/`](../compositor/).

| Component | What it is |
|---|---|
| [`ede-session`](ede-session/) | EDE session: startede-compositor (own compositor, ede-compositor), ede-session-autostart (the session programs) and, frozen since 2026-12-17, the labwc session  |
| [`ede-launch`](ede-launch/) | Launcher (Run Program… and EDE launches) and the D-Bus service org.equinoxproject.Launch |
| [`ede-autostart`](ede-autostart/) | XDG autostart (~/.config/autostart, /etc/xdg/autostart) |
| [`ede-greeter`](ede-greeter/) | Graphical login for greetd (ede-greeter), its settings (ede-login-conf) and their root helper |
| [`ede-polkit-agent`](ede-polkit-agent/) | Authentication agent: the password dialog of polkit |
| [`ede-keyring-prompt`](ede-keyring-prompt/) | The password dialog of the keyrings (create, unlock), in place of GNOME's |
| [`ede-shutdown`](ede-shutdown/) | Exit dialog: log out |
| [`ede-screen-lock`](ede-screen-lock/) | Screen lock |
| [`ede-removable-media`](ede-removable-media/) | Removable devices through udisks2: mounts and announces them; panel applet to open, unlock and eject |
| [`ede-updates`](ede-updates/) | Software updates and installation through PackageKit: window, background check and panel applet |
| [`ede-notify-daemon`](ede-notify-daemon/) | Notification server org.freedesktop.Notifications |
| [`ede-bug-tools`](ede-bug-tools/) | ede-crasher (dialog shown when a program crashes, started by ede-launch) and ede-bug-report (opens a GitHub issue) |

The labwc session of the first versions (`startede-labwc` in `ede-session`) is frozen; see [`docs/STATUS.md`](../docs/STATUS.md).
