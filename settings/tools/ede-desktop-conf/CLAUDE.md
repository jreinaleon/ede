# ede-desktop-conf

Background and Icons: wallpaper and icon options of the desktop.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the code of this repo are
enough; read `docs/` only if the task crosses components.

## Depends on

- ede-core (edelib and CMake rules; `single_instance()`)
- ede-desktop

## Build

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build && cmake --install build
```

With `$PREFIX` where the patched FLTK and ede-core are installed (in the VM `~/ede-work/install`, in the package `/opt/ede`).

## Specification

- **Single instance** (`edelib::single_instance`): a second start (Background or Icons settings of the desktop with the dialog open) does not open another window; it passes its argument to the open one, which switches to that tab (`--desktop` or no argument, as Background of the desktop menu: Background; `--icons`; `--icons-behaviour`), and the compositor brings the open one to the front.

- Label font: it is saved as `label_fontname` ("face size", e.g. `Bitter Bold 18`), which is what `ede-desktop` reads, and read back with `edelib::font_find()`; the field shows face and size. It no longer writes `label_font`/`label_fontsize` (font numbers that only mean something in the process that listed the fonts).

## Pending

- Icon options as in Cinnamon (doc 06, point 7).

## Tests in the VM

- ✅ Icon options (doc 06, points 8–10; VM 2026-12-15): font and size apply at once and are kept on reopening; label width; one click.
- ✅ Single instance (doc 06, points 1 and 12; VM 2026-12-15): Background and Icons settings open a single dialog, which switches tab and comes to the front with focus.

- ⬜ Font dialog (branch `claude/font-simple`): "Browse" opens a modal list with every font drawn in its own face and a size spinner (4-96); OK applies and saves, Cancel and closing the window change nothing; the chosen font and size show in the field and on the desktop icons. Checked headless only (OK path, parsing); not clicked on a real screen.

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.

## Configuration
Migrated to `edelib::Db` (2026-12-16, no `.conf`): reads and saves the `desktop.*` and `icons.*` keys (see `ede-desktop/CLAUDE.md`); the default values are no longer in the code but in `ede-core/data/defaults.sql`. Tested: it starts and shows the colour of the user database; OK/Apply still to be tested in the VM.
