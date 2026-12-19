ede-files
=========

File manager of Equinox Desktop Environment (EDE 3.0). Wayland only, FLTK 1.4, ede-core.

The program is called `efiler` in this version; its final name is still to be decided.

Build and install
-----------------
    cmake -S . -B build
    cmake --build build
    cmake --install build

Requires ede-core (3.3 series), ede-fltk (FLTK 1.4 with the EDE Wayland patches).
See CLAUDE.md for the state of the port and the open items.
