# ede (meta)

Central repository of EDE Desktop 3.0: the general documents (`docs/`), the scripts that build everything (`tools/build-all.sh`, `tools/build.sh` for one module with `tools/modules.txt`, `tools/repos.txt`, `tools/repos-next.txt`, the dependency lists `tools/deps-*.txt`), the packaging script (`tools/make-deb.sh`), the headless check that every program starts (`tools/smoke-test.sh`), the automated tests of the whole desktop for cloud sessions (`tools/test/`, with its `README.md`), the console autologin into the EDE session (`tools/autologin.sh`), the native install next to Linux Mint (`tools/native/`, with its `README.md`), the live CD/USB image and the QEMU scripts to try it (`tools/live/`, with its `README.md`), the cloud test environment (`tools/cloud/`, for the frozen labwc session; see `docs/00-guidelines.md`, section 8), the legacy reference-VM scripts (`tools/legacy/`), the reusable CI workflow of the components (`.github/workflows/component.yml`) and the sources of the general manual (`doc/`).

Each component is a repository of its own with its own `CLAUDE.md`. At the start of a session read the core rules below, `docs/STATUS.md` (the restart point), `docs/01-repositories.md` and the `CLAUDE.md` of the repository you work in. All the documentation of the project lives here (Jose's decision, 2026-12-11); the claude.ai project only points to this repository.

## Core rules (always apply)

1. Everything pushed to GitHub is in English (code, comments, commits, documents); only the translations of the desktop are not (the compositor is not translated). Conversation with Jose is in Spanish.
2. Work on `claude/<topic>` branches. Merging into `main` needs no approval from Jose (his standing permission, 2026-12-20): merge when the work is done (rule 7). Deleting branches and pushing tags are done by Jose.
3. Commits as `Jose Reina Leon <46574852+jreinaleon@users.noreply.github.com>`, ending with `Co-Authored-By: Claude <noreply@anthropic.com>`.
4. Wayland only: no X11 code, no XWayland. Nothing configurable in the code: only safeguards.
5. Degrade gracefully: without a service or protocol, hide or warn; never hang.
6. Update the component's `CLAUDE.md` in the same commit; `docs/STATUS.md` after the merge, not before.
7. Done means: it builds with no new warnings, the tests pass, it was tested for real, the `CLAUDE.md` is up to date, the branch is on GitHub.
8. To Jose: one thing to run per answer, `git --no-pager`, one question at a time.
9. A version, a date or a revision stamp is never written by hand in a source file (see `docs/rules/versions-and-headers.md`).
10. Before doing any of the things in the table of `docs/rules/README.md` (structure, code, versions, settings tools, building and testing, new component), read the file it names. Do not weaken a check in `tools/check/` or `tools/hooks/`: change the rule first, with Jose. Install the hooks with `tools/hooks/install.sh`.

Documents:
- `docs/00-guidelines.md`: index of the common rules; `docs/rules/`: the rules by topic.
- `docs/STATUS.md`: state and restart point.
- `docs/STATUS-history.md`: day-by-day record of the changes; read only for the detail of one.
- `docs/01-repositories.md`: list of repositories, dependencies, remaining couplings, CI.
- `docs/02-application-catalog.md`: planned applications (KDE/GNOME → EDE), priorities and recoverable code of the original EDE.
- `docs/pending-tests.md`: every test still to do on the real screen, by area, with checkboxes (2026-12-20).
- `docs/03-test-order.md`: order of the tests in the VM (the cases are in each `CLAUDE.md`).
- `docs/04-fltk-patch-verification.md`: verification of FLTK's Wayland patches and what is still open in the VM.
- `docs/05-reference-vms.md`: reference VMs with the original EDE 1.2 and EDE 2.1 (X11), how they are built (`tools/legacy/`) and what can be reused.
- `docs/06-vm-problems.md`: problems found by Jose in the VM, by component, with their probable cause and state.
- `docs/07-labwc-configuration.md`: where labwc is configured and what labwc-tweaks changes. **Frozen** (the labwc session is no longer maintained, see `STATUS.md`).
- `docs/08-compositor.md`: plan and decision log of the own compositor on wlroots (item 8.1): protocols, phases, decisions.
- `docs/next-session-prompt.md`: text to paste into a new chat to continue (rewritten at the end of each working period).
- `docs/edelib-inventory.md`: what edelib offers with no direct replacement, who uses it and the reusable helpers inside components; read it before writing a helper.
- `docs/for-jose/`: reports written for Jose, **not for Claude**: do not read, quote or use them unless Jose asks you to in the current conversation.
