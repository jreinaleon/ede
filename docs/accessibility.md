# Accessibility

Status (2026-12-23): the visual part is done, and FLTK 1.4.3 with EDE's patches now publishes
its widgets to screen readers (patch 0010 of `base/ede-fltk`, built into the desktop). Nothing
has been tested on a real screen.

## Screen reader support in FLTK (2026-12-23)

- Developed on the branch `ede-1.4.3` of `jreinaleon/fltk`; how it works, what it publishes,
  its API (`FL/fl_accessibility.H`) and its limits are in `accessibility/README.md` there.
- Built on AccessKit through `accesskit-c` 0.24.0. `FLTK_ACCESSIBILITY=0` turns it off for a
  program. Until a screen reader is running no tree is built.
- Checked headless (Ubuntu 24.04, sway, at-spi2-core 2.52): its test drives a program with
  most widgets through AT-SPI (also with ASan and UBSan), and Orca 46 spoke the focused
  controls, menus, lists, trees and the editor (its debug log; the sound was not heard).
- Open: Orca on the real screen with `ede-compositor`; names for what EDE draws itself (panel,
  applets, desktop icons); Orca's own keyboard commands (A.3, the compositor's part); an
  accessibility tab in the EDE settings.

## Done: visual

- Two themes in `ede-data` (`high-contrast-dark`, `high-contrast-light`): black and white,
  contrast of at least 7:1 (WCAG AAA), plain style, text 16, title bar 32, cursor 48.
- `theme.conf` can now carry `FontSize`, `Frame/TitleHeight` and `Cursor/Size`.
- `ede-appearance` has a "Cursor size" control (own compositor only; the compositor already
  applied `cursor.size` at once, range 8 to 128) and a theme fills it with the other values.

## Plan: sticky, slow and bounce keys

- All the keyboard goes through one function, `keyboard_key()` in
  `compositor/ede-compositor/src/input.c`, so the filter can live there.
- Slow keys: a press is delivered only after it has been held for N ms (a timer per key; a
  release before that drops it). Bounce keys: a second press of the same key within N ms of
  its release is dropped. Sticky keys: a modifier stays latched until the next other key; a
  second press locks it.
- Settings through the same path as the others: `keyboard.slow_keys_ms`,
  `keyboard.bounce_keys_ms`, `keyboard.sticky_keys`, with a group in `ede-keyboard-conf`.
- Test: the compositor accepts a virtual keyboard (`wlr_virtual_keyboard`), so it can be
  tested headless like `tests/applier.sh`.
- Effort: about 300 lines of C plus the settings and the test. Risks: the existing
  `consumed[]` bookkeeping and the safeguard keys must keep working, and a mistake here can
  make the keyboard unusable. Not checked: how wlroots 0.20 exposes latched modifiers
  (needs `xkb_state_update_mask` and a modifiers notification to the seat; to be read in
  the wlroots source before starting).

## Plan: magnifier and screen zoom

- Quick win, not done: the compositor already scales an output (`output.NAME.scale`, 1 to
  4, fractional). A "screen zoom" control in `ede-appearance` that writes it makes text and
  widgets larger everywhere. Needs the names of the outputs; not checked how a client gets
  them.
- A real magnifier (an area under the pointer, enlarged): the compositor already offers
  screen capture (`wlr_screencopy_v1`), so a client could capture the output and show it
  enlarged on a layer-shell surface. Known problem, not tested: the capture includes the
  magnifier's own surface. The alternative is to zoom inside the compositor, which the
  scene graph of wlroots does not do by itself and means a custom render step.
- Catalogue no. 47 (`02-application-catalog.md`) is the same item.

## Screen reader: decisions

Decided by Jose (2026-12-21 and 22): AT-SPI support goes inside FLTK using AccessKit (through
`accesskit-c`); Newton was dropped because it is stalled. Orca is used with the EDE look: an
accessibility tab in the EDE settings with an "Advanced" button that opens the Orca window; an
own full window comes later. The settings part is not written. On 2026-12-23: all of it on
FLTK 1.4.3, none on 1.5.

## Pending

Legend: **I** = to investigate, **D** = to implement.

| No. | Item | Kind | State | Depends on |
|---|---|---|---|---|
| A.1 | Test Orca with a GTK program on the own compositor | I | pending (Jose) | Jose's test on screen |
| A.2 | Search whether an AT-SPI patch for FLTK exists outside this tree | I | pending | none |
| A.3 | How the compositor would let Orca listen to the keyboard on Wayland | I | pending | A.1 |
| A.4 | AT-SPI for FLTK with AccessKit, inside FLTK | D | done, headless only (2026-12-23, `ede-fltk` patch 0010) | test 9.3 |
| A.6 | Accessible names for what EDE draws itself (panel, applets, desktop icons) | D | pending | test 9.3 |
| A.5 | Self-voicing in edelib with speech-dispatcher (focused widget, window title) | D | set aside: AccessKit was chosen | a decision by Jose on the dependency |
| B.1 | Read how wlroots 0.20 exposes latched modifiers | I | pending | none |
| B.2 | Sticky, slow and bounce keys in the compositor (`keyboard_key()`) | D | pending | B.1, go-ahead |
| B.3 | Group for them in `ede-keyboard-conf` and a headless test with a virtual keyboard | D | pending | B.2 |
| C.1 | How a client gets the output names, for `output.NAME.scale` | I | pending | none |
| C.2 | Screen zoom control in `ede-appearance` (writes `output.NAME.scale`) | D | pending | C.1 |
| C.3 | Magnifier: prototype with `wlr_screencopy_v1` and check the self-capture problem | I | pending | none |
| C.4 | Magnifier (client or inside the compositor) | D | pending | C.3 |
| D.1 | Test of the high-contrast themes and the cursor size control on screen | I | pending (Jose) | merging the branch |
| D.2 | Visible focus indicator in all EDE programs (`Fl::visible_focus()`) | I | pending | none |
| D.3 | `IconTheme` in the dark and high-contrast themes (a dark Papirus, if installed) | I | pending | D.1 |

## Summary

| Item | Effort | Needs | Depends on |
|---|---|---|---|
| High contrast, large text and cursor | done | test on screen | Jose |
| Sticky, slow and bounce keys | medium | compositor work and test | go-ahead |
| Screen zoom in `ede-appearance` | small | output names | check |
| Magnifier | medium to large | prototype | go-ahead |
| Screen reader | done in FLTK | test on screen | Jose |
