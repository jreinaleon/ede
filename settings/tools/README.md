# tools

> **Preview.** This layout is a proposal on the branch `claude/restructure`. Every folder below is a git submodule pinned to the `main` of its repository; nothing in the component repositories has changed.

Settings tools of EDE. Each one is a separate program that `ede-conf` shows as an icon.

| Component | What it is |
|---|---|
| [`ede-appearance`](ede-appearance/) | Colours, FLTK style, font size and icon theme in ~/.config/ede/ede-settings.conf, and (with the EDE compositor) the window frames |
| [`ede-desktop-conf`](ede-desktop-conf/) | Background and Icons |
| [`ede-input-conf`](ede-input-conf/) | Mouse, touchpad and cursor of the EDE compositor (what labwc-tweaks did under labwc) |
| [`ede-keyboard-conf`](ede-keyboard-conf/) | Keyboard layout. It saves keyboard.layout in the database and sends it to the EDE compositor (edelib::compositor_setting_set) |
| [`ede-shortcuts-conf`](ede-shortcuts-conf/) | Keyboard shortcuts of the EDE compositor (what the keybinds of rc.xml and labwc-tweaks were under labwc) |
| [`ede-screensaver-conf`](ede-screensaver-conf/) | Screen Lock and Power Saving |
| [`ede-timedate`](ede-timedate/) | Date, time, zone and NTP through org.freedesktop.timedate1 |
| [`ede-preferred-applications`](ede-preferred-applications/) | Preferred applications |

**Proposed contract for a tool** (decided in principle, not yet applied to every tool): a `.desktop` file with the categories `Settings` and `X-EDE-Settings`; a single instance (`edelib::single_instance`); settings saved in the EDE database and, when they concern the compositor, sent to it; a clear message and exit when the compositor it configures is not running.
