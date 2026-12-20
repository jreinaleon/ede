# Workflow

1. **One session = one repository** (or one task of one). At the start, clone `jreinaleon/ede` and read the root `CLAUDE.md`, `docs/STATUS.md` (the restart point) and the `CLAUDE.md` of the repository you work in. Read the other documents only if the task needs them (the table in `docs/rules/README.md` says which).
2. Working branch `claude/<topic>` from `main`. Merging into `main` needs no approval from Jose (standing permission given on 2026-12-20): when the work is done (it builds with no new warnings, the tests pass, it was tested for real), push it to `main` with `--ff-only` and check the remote afterwards. A change that needs Jose's real-screen test waits for that test. Deleting branches and pushing tags are done by Jose (the session's proxy refuses them).
3. When finished: update the repository's `CLAUDE.md` (state, pending, tests) in the same commit, and `docs/STATUS.md` if the restart point changes. **`STATUS.md` and the plan record what has been merged, so they are updated after the merge, not before** (the audit of 2026-12-17 found that the state written before the merges of 8.1.7 was never corrected).
4. A change that touches two repositories: one commit in each, noted in both `CLAUDE.md`. Changes to the edelib API or the panel SDK: tell the dependents.
5. Tests in the VM follow `docs/03-test-order.md`, from most to least important; the cases of each component are in its `CLAUDE.md`.
6. **All documentation lives on GitHub** (Jose's decision, 2026-12-11): general documents in `ede/docs/`, component documents in each `CLAUDE.md`. The claude.ai project only holds one document that points here, and Claude's memory only keeps pointers and working preferences.
7. Commits are small and by topic; the body explains what was failing, why and how it was tested. Identity `Jose Reina Leon <jreinaleon@gmail.com>`, and the line `Co-Authored-By: Claude <noreply@anthropic.com>` at the end.
8. Jose asks to be asked pending decisions one at a time.
9. A fix made on a maintenance branch that also affects development is applied to development too (merge forward or `git cherry-pick -x`).
