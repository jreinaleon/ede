Developer image of EDE Desktop on Debian sid (amd64), made by the "Live ISO" workflow from the commit of this pre-release: the live image plus the build dependencies, development tools and a clone of the repository in `~/ede`. See `DEVELOPING.md` in the home folder. User `ede`, password `live`; the SSH server is installed but not running.

**This build was made automatically and has not been booted by anyone.** To keep your changes on a USB stick of 8 GB or more, write the ISO to it, start from it and run `sudo ede-persist` once. Claude Code is not inside the image: it installs itself from Anthropic's repository the first time there is a network, and you sign in with your own account.

If the ISO comes in parts, join them: `cat ede-live-dev-amd64.iso.part-* > ede-live-dev-amd64.iso`, then check it with `sha256sum -c ede-live-dev-amd64.iso.sha256`.
