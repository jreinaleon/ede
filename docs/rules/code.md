# Code

- **Wayland only**: no X11 code, no XWayland. Integrate through protocols (layer-shell, foreign-toplevel, ext-workspace…) or, for what has no protocol, the compositor's IPC through `edelib/CompositorSession.h` (the frozen labwc session has `edelib/LabwcSession.h`). `tools/check/no-x11.sh` looks for X11 includes and calls.
- C++23 for the programs, C23 for the compositor. RAII; no manual `new`/`delete` in new code except FLTK widgets with an owner. Remove dead code.
- No shell with user text; privileged things through the system D-Bus (logind, timedated, polkit). D-Bus with sdbus-c++ (`sdbus::createSessionBusConnection()` and `edelib::SdbusFltk` to drive it from the FLTK loop); nothing blocking in a callback (defer with `Fl::add_timeout(0, ...)`).
- **Degrade gracefully**: without a service or protocol, hide or warn; never hang or leave holes.
- Nothing heavy in signal handlers (self-pipe and main loop).
- Every program with a window: app_id = program name (`EDE_APPLICATION`) and a `.desktop` file with that name, installed by its own repo.
- **Nothing configurable in the code** (Jose, 2026-12-16): values, keys and texts live outside; in the code only safeguards. Configuration and texts in SQLite, details in `docs/08-compositor.md` (sections 2 and 3).
- **Security to the maximum** (Jose, 2026-12-16): strict warnings, static analysis, hardened binaries, ASan/UBSan and checking of every input. Measures in `docs/08-compositor.md` (5.1).
- A version, a date of modification or a revision stamp is never written in a source file: see `versions-and-headers.md`.
- **Reuse before writing.** Before adding a helper (paths, desktop files, icons, running a program, settings, dialogs, file watching, MIME types, dates, fonts), read `docs/edelib-inventory.md`. A generic helper written inside a component is added to its section 4 in the same commit; a new or removed public edelib class updates sections 1 to 3.
- **Translatable from the start** (Jose, 2026-12-21): every text the user sees is written in English inside `_()`. The component calls `ede_translation_strings()` and `ede_translations()` in its `CMakeLists.txt`; after adding or changing texts, extract them with xgettext (`make potfile`) and update `es.po` in the same commit.
