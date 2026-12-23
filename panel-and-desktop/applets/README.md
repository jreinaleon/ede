# applets

Every folder below is a component: a folder of this repository (a subtree with its full history) that is also a repository of its own on GitHub.

Applets of the panel. An applet is built against the `ede-panel` SDK (`find_package(ede-panel-sdk)`), so `ede-panel` has to be installed first.

| Component | What it is |
|---|---|
| [`ede-applet-battery-monitor`](ede-applet-battery-monitor/) | Battery through UPower (EnumerateDevices, PropertiesChanged) |
| [`ede-applet-clock`](ede-applet-clock/) | Clock; a click opens ede-timedate |
| [`ede-applet-cpu-monitor`](ede-applet-cpu-monitor/) | CPU usage from /proc/stat |
| [`ede-applet-keyboard-layout`](ede-applet-keyboard-layout/) | Keyboard layout of the session with a flag (kbflags icons) |
| [`ede-applet-mem-monitor`](ede-applet-mem-monitor/) | Memory (MemAvailable) and swap, with the percentage as text |
| [`ede-applet-network`](ede-applet-network/) | Network state and a menu of Wi-Fi, wired and VPN connections (NetworkManager) |
| [`ede-applet-bluetooth`](ede-applet-bluetooth/) | Bluetooth switch and paired devices (BlueZ) |
| [`ede-applet-pager`](ede-applet-pager/) | Virtual desktops with ext-workspace-v1 (served by ede-compositor) |
| [`ede-applet-quick-launch`](ede-applet-quick-launch/) | Quick-run field of the panel |
| [`ede-applet-start-menu`](ede-applet-start-menu/) | XDG start menu (and the ede-applications.menu menu with its .directory files and the xterm entry) |
| [`ede-applet-system-tray`](ede-applet-system-tray/) | StatusNotifierItem tray |
| [`ede-applet-taskbar`](ede-applet-taskbar/) | Taskbar with wlr-foreign-toplevel |
| [`ede-applet-volume`](ede-applet-volume/) | Volume with wpctl or pactl |
| [`ede-applet-brightness`](ede-applet-brightness/) | Screen brightness (brightnessctl) |
| [`ede-applet-clipboard`](ede-applet-clipboard/) | Clipboard history (wl-clipboard, cliphist) |
| [`ede-applet-weather`](ede-applet-weather/) | Weather of one place (Open-Meteo, curl) and its dialog |
