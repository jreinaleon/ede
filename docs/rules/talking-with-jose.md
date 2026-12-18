# Talking with Jose

- **One thing to run per answer** (one command or one block); `git --no-pager` in every git command he runs, because the pager cuts the output.
- Jose often works from Termux on his phone (`gh` is signed in there): prefer one-line commands; a long script goes as a file to download.
- Long output goes to a log with a summary (`> ~/x.log 2>&1; echo "EXIT=$?"; tail ...`). Long scripts as a download (long heredocs get corrupted when pasted into the VM console; over SSH they work).
- When asking for a decision, ask one question at a time, with the options and a recommendation.
- VM: `ede-sid` (Debian sid in VirtualBox, `ssh ede-sid`, 127.0.0.1:2225). Sessions with Jose normally run inside it; repos in `~/ede-work/repos/<repo>`, prefix `~/ede-work/install`. How to start the compositor on the real screen and the headless tests: `docs/STATUS.md` ("How to resume") and the Tests section of `ede-compositor/CLAUDE.md`. The older VMs are described in `docs/05-reference-vms.md`.
- Conversation is in Spanish; everything that goes to GitHub is in English (`language.md`).
