# tools

Every folder below is a component: a folder of this repository (a subtree with its full history) that is also a repository of its own on GitHub.

Settings tools of EDE. Each one is a separate program that `ede-conf` shows as an icon.

| Component | What it is |
|---|---|
| [`ede-appearance`](ede-appearance/) | Colours, FLTK style, font size and icon theme in the `theme.*` keys of the database, and (with the EDE compositor) the window frames |
| [`ede-desktop-conf`](ede-desktop-conf/) | Background and Icons |
| [`ede-panel-conf`](ede-panel-conf/) | Applets of the panel, their order, screen edge, width and automatic hiding |
| [`ede-accessibility-conf`](ede-accessibility-conf/) | Screen reader, accessibility keys, magnifier and focus frame |
| [`ede-input-conf`](ede-input-conf/) | Mouse, touchpad and cursor of the EDE compositor (what labwc-tweaks did under labwc) |
| [`ede-display-conf`](ede-display-conf/) | Resolution, position and scale of the screens |
| [`ede-network-conf`](ede-network-conf/) | Wi-Fi, wired and VPN connections (NetworkManager) |
| [`ede-bluetooth-conf`](ede-bluetooth-conf/) | Bluetooth devices: pairing, connecting and forgetting (BlueZ) |
| [`ede-mixer`](ede-mixer/) | Audio mixer: outputs, inputs and the volume of each program (pactl) |
| [`ede-sysinfo`](ede-sysinfo/) | System information: computer, processor, memory, disks, devices, network |
| [`ede-printers`](ede-printers/) | Printers and print jobs (CUPS) |
| [`ede-users`](ede-users/) | User accounts: add, delete, passwords, administrators (accountsservice) |
| [`ede-keyboard-conf`](ede-keyboard-conf/) | Keyboard layout. It saves keyboard.layout in the database and sends it to the EDE compositor (edelib::compositor_setting_set) |
| [`ede-shortcuts-conf`](ede-shortcuts-conf/) | Keyboard shortcuts of the EDE compositor (what the keybinds of rc.xml and labwc-tweaks were under labwc) |
| [`ede-screensaver-conf`](ede-screensaver-conf/) | Screen Lock and Power Saving |
| [`ede-timedate`](ede-timedate/) | Date, time, zone and NTP through org.freedesktop.timedate1 |
| [`ede-preferred-applications`](ede-preferred-applications/) | Preferred applications |

**Proposed contract for a tool** (decided in principle, not yet applied to every tool): a `.desktop` file with the categories `Settings` and `X-EDE-Settings`; a single instance (`edelib::single_instance`); settings saved in the EDE database and, when they concern the compositor, sent to it; a clear message and exit when the compositor it configures is not running.
