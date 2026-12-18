# Rules by topic

The rules that apply to **every** action are in the core section of the root `CLAUDE.md` and are always loaded. The files in this folder hold the rules that matter only when you do a particular thing: read the one that matches **before** you do it. A rule that a script can check is also enforced by `tools/check/` and `tools/hooks/`, so it holds even if nobody remembers it; the script comments say why each restriction exists. Do not weaken a check to make a change pass: change the rule here first, with Jose.

| If you are going to... | Read | Checked by |
|---|---|---|
| start a session, or change something that crosses repositories | [`workflow.md`](workflow.md) | `tools/hooks/` (branches, identity, attribution) |
| add, move, rename or remove a component, or touch `.gitmodules` | [`structure.md`](structure.md) | `tools/check/structure.sh` |
| write or review C or C++ code | [`code.md`](code.md) | `tools/check/no-x11.sh` |
| change a version, a licence, a file header or add a source file | [`versions-and-headers.md`](versions-and-headers.md) | `tools/check/version-traces.sh` |
| work in `settings/tools` or on `ede-conf` | [`settings-tools.md`](settings-tools.md) | not yet |
| build, test or declare something done, or change what a component depends on | [`build-and-test.md`](build-and-test.md) | CI of each component; `tools/check/modules.sh` |
| give Jose a command to run, or write to him | [`talking-with-jose.md`](talking-with-jose.md) | not checkable |
| write or translate any text that goes to GitHub | [`language.md`](language.md) | `tools/check/english.sh` |
| create a new component | [`new-component.md`](new-component.md) | `tools/check/structure.sh` |
| find out where a rule is enforced, or add a check | [`quality.md`](quality.md) | `tools/check/`, `tools/hooks/`, CI |
