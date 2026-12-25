# ede-web

The web browser of EDE, on the WPE WebKit engine. New (2026-12-22); Jose asked for it. The program is `ede-web` because `ede-browser` is already the script of `ede-launch` that `$BROWSER` points to.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core))
- WPE WebKit 2.54 or later, built with WPEPlatform (Debian `libwpewebkit-2.0-dev`): pkg-config `wpe-webkit-2.0` and `wpe-platform-2.0`
- At run time `ede-launch` starts it when it is the preferred browser, or when the preferred one is not installed

## Build

`tools/build.sh ede-web` from the root of `ede`; tests with `--tests`. Ubuntu 24.04 has no WPE: it has to be built from the sources of wpewebkit.org (`-DPORT=WPE -DENABLE_WPE_LEGACY_API=OFF`; about two hours on four cores). Keep `ENABLE_VIDEO` on (2.54.5 does not compile without it) and `ENABLE_SPELLCHECK=OFF` unless Enchant is installed. With `USE_GSTREAMER_GL=OFF`, 2.54.6 does not compile `VideoFrameGStreamer::getDMABuf()`: make its body return `nullptr` in that case. `/opt/...` installs of WPE need `LD_LIBRARY_PATH` to run `ede-web`.

## Specification

- `core/`, with no window and no engine (tested by `tests/test_core.cpp`): `address` (what is typed in the bar: address, file or search) and `library` (bookmarks and history).
- `engine/engine.h`: what the window needs from an engine. A page is an FLTK widget; what a page asks of the user comes back through `web::Host`, always answered later, so no engine callback waits for a dialog. Another engine only needs another `engine_*.cpp`.
- `engine/engine_wpe.cpp`: a WPEPlatform of our own. WebKit draws into shared memory (no EGL or DRM is offered), the widget shows the pixels and turns FLTK events into WPE events; the GLib main loop runs from an FLTK check, fd watches and a timeout, so it keeps running inside FLTK dialogs and menus.
- `ede-web.cpp`: tabs (middle click closes; Ctrl+Tab), address bar, back, forward, reload, home, bookmarks, history, downloads (never over an existing file), search in the page, zoom, full screen, context menu, `<select>` lists, dialogs of the page, file chooser, HTTP authentication, permissions (asked each time; what cannot be explained is denied), preferences.
- Settings in EDE's `Db`, edited in Preferences: `web.homepage`, `web.search` (`%s` is replaced by the words), `web.download_dir`, `web.history_size`, `web.zoom`.
- User data in `$XDG_DATA_HOME/ede/web/`: `bookmarks.tsv`, `history.tsv`, `cookies.sqlite` (no third party cookies) and the data of the sites; cache in `$XDG_CACHE_HOME/ede/web/`.

## Pending

- The picture is copied by the CPU for every frame: video and large animations cost more than in other browsers. Graphics acceleration (DMA-BUF) is not used.
- No icons of the sites, no private window, no saved passwords, no printing, no ad blocking, no spell checking.
- Input methods (ibus, fcitx) are not connected; dead keys and compose work through FLTK.
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.
- Not tried on Debian sid or on a real screen: only headless, with WPE built from source (the last time 2.54.6 on Ubuntu 26.10, on the own compositor).
- Signing in to Google or Microsoft (ede-mail's OAuth) with this browser is not tried: providers may refuse browsers they do not know.

## Tests in the VM

Tried on a headless sway (2026-12-23), all passed: pages with accents, typing, dead keys and the n with tilde (Spanish keymap), `<select>`, alert and confirm, file chooser, permission asked and denied, `window.open`, links and history back, context menu, download, tabs, search in the page, bookmarks, history window, zoom, full screen, preferences, an HTTPS site.

- ⬜ On the own compositor with the real screen: cases 6.18 of `docs/pending-tests.md`.

`tools/test/web.sh PREFIX` (from the root of `ede`) repeats on the own compositor: loading, scripts, typing in a form, links, a download, a bookmark, back, history and a video (2026-12-25, all passed; an HTTPS page too). The video is VP8 without sound. The WPE it needs is kept built in the branch `claude/wpe-binary` (`tools/test/wpe-restore.sh`).

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Toolbar and icons (2026-12-23)
Buttons use icons of the theme through `edelib/ToolBar.h` (`ToolBar`, `button_icon`); without the icon the text stays. Rebuild `ede-core` first. Built with no warnings and run on 2026-12-24 (WPE 2.54.6 from source, headless sway): back, forward, reload and stop, home, bookmark, tooltips and the find bar work.
