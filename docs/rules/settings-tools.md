# Settings tools and the control centre

**Status:** the contract below is a **proposal** to confirm with Jose; the tools do not all follow it yet.

- `ede-conf` (the control centre) shows only the EDE tools, those whose `.desktop` carries the category `X-EDE-Settings`. Tools of other desktops stay as ordinary applications in the Settings category of the start menu.
- Each EDE settings tool is its own repository in `settings/tools/` and has a `.desktop` file with both categories, `Settings` and `X-EDE-Settings`.
- A tool is a single instance (`edelib::single_instance`): a second start passes its argument to the open one and the compositor brings it to the front.
- Settings are saved in the EDE database; those that concern the compositor are also sent to it (`edelib::compositor_setting_set`). Without the EDE compositor the tool says so and exits.
- Open: how the centre groups the tools (by `.desktop` category or its own list), list or grid, and whether it reloads when a tool is installed (not checked).
