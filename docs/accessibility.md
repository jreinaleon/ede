# Accessibility

Status (2026-12-23): everything listed here is implemented. It has been tested headless only;
nothing has been tried on a real screen or with sound.

| Need | What EDE does | Where |
|---|---|---|
| Screen reader | FLTK programs publish their widgets (AccessKit); Orca gets the keyboard through `org.freedesktop.a11y.Manager`; Super+Alt+S | `ede-fltk` patch 0010, compositor `a11y_bus.c` |
| Keyboard only | Ctrl+Alt+Tab to panel and desktop, icons with arrows, applets with Tab, login screen with Tab | desktop, panel, applets, greeter |
| Sticky, slow, bounce keys; mouse keys; lock notices | in the compositor | `a11y.c` |
| Magnifier | in the compositor; Super+plus, Super+minus, Super+0 | `magnifier.c` |
| Contrast, large text and cursor | themes `high-contrast-dark` and `high-contrast-light`, cursor size | `ede-data`, `ede-appearance` |
| Settings | one tool for all of it | `ede-accessibility-conf` |
| Login screen | accessibility menu and keys | `ede-greeter` |

## Screen reader support in FLTK

- Developed on the branch `ede-1.4.3` of `jreinaleon/fltk`; how it works, what it publishes,
  its API (`FL/fl_accessibility.H`) and its limits are in `accessibility/README.md` there.
- Built on AccessKit through `accesskit-c` 0.24.0. `FLTK_ACCESSIBILITY=0` turns it off for a
  program. Until a screen reader is running no tree is built.
- Patch 0011 makes sticky keys and the Super key count in FLTK programs.

## Screen reader: decisions

Decided by Jose (2026-12-21 and 22): AT-SPI support goes inside FLTK using AccessKit (through
`accesskit-c`); Newton was dropped because it is stalled. Orca is used with the EDE look: an
accessibility tab in the EDE settings with an "Advanced" button that opens the Orca window; an
own full window comes later. The settings part is `ede-accessibility-conf`. On 2026-12-23: all of it on
FLTK 1.4.3, none on 1.5.

## Limits

- The battery, CPU and memory monitors only inform: a screen reader reads them, the keyboard
  does not stop on them.
- The volume popup takes no keys; + and - on the applet change the level.
- Orca at the login screen needs speech for the `_greetd` user: not tried.
- The magnifier follows the pointer, not the keyboard focus or the text cursor.
- Programs not built with FLTK depend on their own toolkit.
