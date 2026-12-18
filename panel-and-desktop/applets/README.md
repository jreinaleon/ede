# applets

> **Preview.** This layout is a proposal on the branch `claude/restructure`. Every folder below is a git submodule pinned to the `main` of its repository; nothing in the component repositories has changed.

Applets of the panel. An applet is built against the `ede-panel` SDK (`find_package(ede-panel-sdk)`), so `ede-panel` has to be installed first.

| Component | What it is |
|---|---|
| [`ede-applet-battery-monitor`](ede-applet-battery-monitor/) | Battery through UPower (EnumerateDevices, PropertiesChanged) |
| [`ede-applet-clock`](ede-applet-clock/) | Clock; a click opens ede-timedate |
| [`ede-applet-cpu-monitor`](ede-applet-cpu-monitor/) | CPU usage from /proc/stat |
| [`ede-applet-keyboard-layout`](ede-applet-keyboard-layout/) | Keyboard layout of the session with a flag (kbflags icons) |
| [`ede-applet-mem-monitor`](ede-applet-mem-monitor/) | Memory (MemAvailable) and swap, with the percentage as text |
| [`ede-applet-pager`](ede-applet-pager/) | Virtual desktops with ext-workspace-v1 (served by ede-compositor) |
| [`ede-applet-quick-launch`](ede-applet-quick-launch/) | Quick-run field of the panel |
| [`ede-applet-start-menu`](ede-applet-start-menu/) | XDG start menu (and the ede-applications.menu menu with its .directory files and the xterm entry) |
| [`ede-applet-system-tray`](ede-applet-system-tray/) | StatusNotifierItem tray |
| [`ede-applet-taskbar`](ede-applet-taskbar/) | Taskbar with wlr-foreign-toplevel |
| [`ede-applet-volume`](ede-applet-volume/) | Volume with wpctl or pactl |
