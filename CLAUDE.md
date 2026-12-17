# ede (meta)

Central repository of EDE Desktop 3.0: the general documents (`docs/`), the scripts that build everything (`tools/build-all.sh`, `tools/repos.txt`, `tools/repos-next.txt`, the dependency lists `tools/deps-*.txt`), the packaging script (`tools/make-deb.sh`), the cloud test environment (`tools/cloud/`, for the frozen labwc session; see `docs/00-guidelines.md`, section 8), the legacy reference-VM scripts (`tools/legacy/`), the reusable CI workflow of the components (`.github/workflows/component.yml`) and the sources of the general manual (`doc/`).

Each component is a repository of its own with its own `CLAUDE.md`. At the start of a session read `docs/00-guidelines.md`, `docs/STATUS.md` (the restart point), `docs/01-repositories.md` and the `CLAUDE.md` of the repository you work in. All the documentation of the project lives here (Jose's decision, 2026-12-11); the claude.ai project only points to this repository.

Documents:
- `docs/00-guidelines.md`: common rules.
- `docs/STATUS.md`: state and restart point.
- `docs/01-repositories.md`: list of repositories, dependencies, remaining couplings, CI.
- `docs/02-application-catalog.md`: planned applications (KDE/GNOME → EDE), priorities and recoverable code of the original EDE.
- `docs/03-test-order.md`: order of the tests in the VM (the cases are in each `CLAUDE.md`).
- `docs/04-fltk-patch-verification.md`: verification of FLTK's Wayland patches and what is still open in the VM.
- `docs/05-reference-vms.md`: reference VMs with the original EDE 1.2 and EDE 2.1 (X11), how they are built (`tools/legacy/`) and what can be reused.
- `docs/06-vm-problems.md`: problems found by Jose in the VM, by component, with their probable cause and state.
- `docs/07-labwc-configuration.md`: where labwc is configured and what labwc-tweaks changes. **Frozen** (the labwc session is no longer maintained, see `STATUS.md`).
- `docs/08-compositor.md`: plan and decision log of the own compositor on wlroots (item 8.1): protocols, phases, decisions.
- `docs/next-session-prompt.md`: text to paste into a new chat to continue (rewritten at the end of each working period).
