# ede-themes

The 17 window-manager themes of EDE 1.x (EdeAirlock, EdeBox, EdeDetroit, EdeOpus3, EdeOpusBlue, EdeSmoke, WrongCrack, brux, classic, classic2, eflat, eflat-dark, google, microGUI, oOX, stx, xp), with the history of the original repository. **Parked** (Jose, 2026-12-17): nothing uses them, and nothing builds from this repository.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules (guidelines, list of repositories, test order) are in the `jreinaleon/ede`
repository, folder `docs/`. To work on this component this file and the data of this repo are
enough; read `docs/` only if the task crosses components.

## State

- A theme is a folder with a `default.theme` (the frame colour and which pixmap goes where) and **20×20 XPM** pixmaps for the title bar and the buttons (close, maximise, minimise). They were made for the window manager of EDE 1, not for FLTK widgets: they cannot be applied to FLTK. `EdeBox` and `oOX` have no `default.theme`.
- The own compositor (`ede-compositor`) draws its frames itself, from `decoration.*` in the database (colours, height, border, font; set from `ede-appearance`). There is no plan yet to read these themes from the compositor. Catalogue no. 49 (`ede/docs/02-application-catalog.md`) is parked for the same reason; what to do with the themes will be decided when the compositor is in daily use.
- There is no code and no CMake here, so the CI only checks the structure of the data (every theme folder with a `default.theme`, except the two above, which are known).

## Rules

- Code comments and commit messages in English.
- Wayland only: no X11. Platform: Debian sid.
- If anything in this file (state, pending) changes, update it in the same commit.
