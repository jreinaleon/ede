# Accessibility

Status (2026-12-19): the visual part is done on branch `claude/accessibility`; the rest is
a plan, with what was checked and what was not. Nothing below was tested on a real screen.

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

## Summary

| Item | Effort | Needs | Depends on |
|---|---|---|---|
| High contrast, large text and cursor | done | test on screen | Jose |
| Sticky, slow and bounce keys | medium | compositor work and test | go-ahead |
| Screen zoom in `ede-appearance` | small | output names | check |
| Magnifier | medium to large | prototype | go-ahead |
| Screen reader | unknown | Orca test first | Jose's test |
