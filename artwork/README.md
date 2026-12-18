# artwork

> **Preview.** This layout is a proposal on the branch `claude/restructure`. Every folder below is a git submodule pinned to the `main` of its repository; nothing in the component repositories has changed.

Visual material of EDE that is not code.

| Component | What it is |
|---|---|
| [`ede-themes`](ede-themes/) | The 17 window-manager themes of EDE 1.x, with the history of the original repository. Parked: nothing uses them |

Wallpapers (not a component yet): the three pictures of EDE (`raindrops`, `summer-dreamin`, `winter-sunset`) and their `COPYRIGHT` file are today in `ede-data/wallpapers`. Proposal: move them to a repository of their own, `ede-wallpapers`, which would sit in this folder.

**Proposal, not decided.** Other material that could live here, each as a repository of its own: icon themes (`edeneu`, `edeneu-svg`), cursor themes, logos and branding, sounds and a login or splash image. Today the icon themes are inside `ede-data`, mixed with MIME types and the default settings; splitting them out is a separate decision.
