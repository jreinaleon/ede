# Prompt for the next session (updated 2026-12-30)

Paste this into a new chat. Talk to Jose in Spanish; everything that goes to GitHub is in English.

---

Hi. Continue the EDE project (own Wayland compositor, FLTK 1.4.3 with our patches, C++23), all in one repository, `jreinaleon/ede`.

Read its `CLAUDE.md`, `docs/rules/README.md`, `docs/STATUS.md` (state, what is missing and how to build and test), `docs/pending-tests.md` (its short list comes first) and the `CLAUDE.md` of the component you work in. Do not read `docs/for-jose/`. `docs/STATUS-history.md` only if you need the detail of one change.

Merge into `main` without asking once the work is done (standing permission). My usual way is to run tests and report what fails. If I have not said what to do, ask me.

My rules: whatever can be configured must be configurable from a tool, with the settings in SQLite (`docs/databases.md`); do not scatter files over folders; explain things simply. To me: one command per answer, `git --no-pager`, one question at a time. Office tools are spartan: each program does one thing, few dependencies, plain text only.
