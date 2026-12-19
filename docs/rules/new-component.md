# New component

- Own repository `ede-<name>` (or `ede-applet-<name>`), created from the `CLAUDE.md` template of any repository, with CI that calls the reusable workflow `jreinaleon/ede/.github/workflows/component.yml@main`.
- Put it in its level (see `structure.md`) as a subtree (`git subtree add`, full history), and add it to `tools/repos.txt` and `docs/01-repositories.md`.
- If it only needs an FLTK window, without edelib (like `ede-calc`), keep it that way so it works on any desktop.
- Licence `COPYING` and SPDX headers from the first commit (`versions-and-headers.md`).
