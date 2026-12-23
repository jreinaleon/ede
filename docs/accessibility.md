# Accessibility

Status (2026-12-22): the visual part is done and merged. A prototype of a screen-reader
interface for FLTK exists in the fork (see "AT-SPI prototype" below); the rest is a plan.
Nothing has been tested on a real screen or with Orca.

## AT-SPI prototype (2026-12-22)

- Branch `claude/accesskit-prototype` of `jreinaleon/fltk` (on FLTK master, not 1.4.3).
  CMake option `FLTK_OPTION_ACCESSKIT` (off by default, needs `cargo`). It publishes the
  shown windows to AT-SPI through the Rust crates `accesskit` and `accesskit_unix`, with a
  small C bridge in `accessibility/` that stands in for accesskit-c (not available when it
  was written). The FLTK side (`src/Fl_Accessibility.cxx`) only uses the public API and is
  started from `Fl_Window::show()`; the only change to existing code is that call.
- What it publishes: windows, groups, buttons (check and radio state), `Fl_Box` labels and the
  keyboard focus. Missing: actions from the reader, text fields, menus, tooltips, lists,
  sliders, tabs, tables, window positions, incremental updates. Its README lists them.
- Checked on 2026-12-22 (headless `ede-compositor`, private session bus, at-spi2-core 2.62):
  the demo program shows up as an application with its frame, label, buttons and check box,
  and the focused button is marked. The build needs `cargo`, `orca` and `python3-pyatspi`
  (installed on `ede-sid`).
- Orca (checked 2026-12-22, headless `ede-compositor`, private session bus, Orca's debug log
  and `vinput` Tab presses): Orca sees the program, activates its window and speaks the
  window title and each focused widget in turn: "Rename botón", "Cancel botón", "Remember
  casilla de verificación no marcada", "Inside botón". The speech went to speech-dispatcher; what
  was checked is Orca's log of what it speaks, not the sound.
- Not checked: Orca's keyboard commands on this compositor (A.3), sound on the real screen,
  text fields and menus (not published yet), the cost of keeping the tree up to date in a big
  program, FLTK 1.4.3 (the prototype is on master).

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

## Plan: screen reader

**Decided by Jose** (2026-12-21 and 22): AT-SPI support goes inside FLTK using AccessKit (through `accesskit-c`); Newton was dropped because it is stalled. Orca is used with the EDE look: an accessibility tab in the EDE settings with an "Advanced" button that opens the Orca window; an own full window comes after AccessKit. None of the settings part is written.

**Prototype (2026-12-22):** branch `claude/accesskit-prototype` of `jreinaleon/fltk`, on FLTK 1.5 (since 2026-12-23 the same code is also on 1.4.3 with EDE's patches, branch `claude/accesskit-1.4.3`, compiled only), option `FLTK_OPTION_ACCESSKIT` (off by default). It publishes windows, groups, buttons, box labels and the keyboard focus. Its C bridge is a temporary one in Rust (`accesskit_unix`), because `accesskit-c` could not be obtained. Seen headless through AT-SPI; not tried with Orca nor run on 1.4.3. Details in `accessibility/README.md` of that branch.

The points below were written before that decision.

- Orca speaks to applications through AT-SPI. FLTK 1.4.3 does not implement it (no
  accessible objects in its headers), so Orca cannot read EDE programs or any FLTK program.
  GTK and Qt programs do implement it. Not checked: whether Orca works at all on this
  compositor (on Wayland it needs the compositor to cooperate with its keyboard handling).
- Cheap test for Jose, before anything is written: run Orca with a GTK program on the own
  compositor and see whether it reads.
- Alternative for the EDE programs only: self-voicing in edelib, speaking the label of the
  widget that gets the focus and the title of a window through speech-dispatcher
  (`libspeechd-dev`, `speech-dispatcher` and `espeak-ng` are in Debian). It is small (about
  150 lines in edelib) but it has no tree and no text navigation, and it adds a dependency,
  which is a decision for Jose.

## What AT-SPI support in FLTK would mean

Checked: FLTK 1.4.3 has no AT-SPI code (no `atspi` or `at-spi` anywhere in its source), so
a screen reader sees nothing of an FLTK program. Not measured: the real size of the work.

- AT-SPI is a D-Bus service (`at-spi2-core`). A program publishes a tree of objects, each
  with a role (button), a name, a state (focused, checked) and sometimes actions or text.
  The screen reader asks that tree; it does not look at the screen.
- In FLTK it means: a layer that maps every widget class to a role (about 50 classes, and
  the EDE widgets), keeping the tree up to date (focus, value and label changes), talking
  D-Bus to the AT-SPI registry (a new dependency for FLTK), exposing the cursor and the
  selection of text fields (the hardest part), and covering popup menus and dialogs.
- Two ways: a patch to `ede-fltk` (every FLTK program benefits; one more patch to carry on
  each FLTK version) or a layer in edelib only (less code; only EDE programs).
- Probably weeks of work, with Orca as the continuous test. Not verified.
- A blocker to check first: on Wayland, Orca needs the compositor to let it listen to the
  keyboard. How the own compositor would do it is not known.
- What FLTK has now: keyboard navigation (Tab, arrows), a visible focus indicator
  (`Fl::visible_focus()`) and, with the Wayland patches, fractional scale.

## Pending

Legend: **I** = to investigate, **D** = to implement.

| No. | Item | Kind | State | Depends on |
|---|---|---|---|---|
| A.1 | Test Orca with a GTK program on the own compositor | I | pending (Jose) | Jose's test on screen |
| A.2 | Search whether an AT-SPI patch for FLTK exists outside this tree | I | pending | none |
| A.3 | How the compositor would let Orca listen to the keyboard on Wayland | I | pending | A.1 |
| A.4 | AT-SPI for FLTK with AccessKit, inside FLTK | D | prototype only (2026-12-22); not in `ede-fltk` | A.1, A.3, a decision by Jose |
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
| Screen reader | unknown | Orca test first (A.1) | Jose's test |
