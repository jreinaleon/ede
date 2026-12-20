ede-files
=========

File manager of Equinox Desktop Environment (EDE 3.0). Wayland only, FLTK 1.4, ede-core.

The program is `ede-files` (it was `efiler`, the name of the original program, until 2026-12-20).
EDE opens folders with it (`ede-launch` on a folder, a folder on the desktop) unless another
file manager is chosen in Preferred Applications.

Build and install
-----------------
    cmake -S . -B build
    cmake --build build
    cmake --install build

Requires ede-core (3.3 series), ede-fltk (FLTK 1.4 with the EDE Wayland patches).
See CLAUDE.md for the state of the port and the open items.
