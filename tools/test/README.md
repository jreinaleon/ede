# Automated tests of the whole desktop

For a machine that is not Debian sid (the cloud sessions): `env.sh` makes an Ubuntu 26.10
chroot, which has wlroots 0.20, so the compositor and everything else build and run there
with no screen. Needs root. On Debian sid the scripts other than `env.sh` run directly (give
them the prefix).

```sh
tools/test/env.sh setup /opt/stonking                              # once, a few minutes
r="tools/test/env.sh run /opt/stonking"
tools/test/wpe-restore.sh /opt/stonking                            # WPE WebKit for ede-web, already built
$r /src/tools/test/build.sh                                        # everything into /root/p, about 25 minutes
$r /src/tools/test/ctest.sh                                        # the tests of every component
$r /usr/bin/dbus-run-session /src/tools/smoke-test.sh /root/p /tmp/smoke   # every program starts
$r /src/tools/test/files.sh /root/p                                # ede-files: nothing is lost
$r /src/tools/test/web.sh /root/p                                  # ede-web: pages, forms, downloads
tools/test/deb.sh /opt/stonking /opt/clean                         # the package, on a clean system
```

After a restart of the machine run `setup` again: it only mounts what is missing.

- **WPE WebKit** is kept built in the branch `claude/wpe-binary` (orphan: only the archive and
  its list of packages), so that it is not compiled in every session; `wpe-restore.sh` brings it.
  For a new version: `wpe.sh VERSION`, `wpe-pack.sh`, and replace the single commit of that
  branch. Only for this chroot (Ubuntu 26.10, amd64); Debian sid has its own package.
- `env.sh`: the chroot. apt goes without the proxy, everything else with it.
- `gui.sh`: what a test that drives a program needs (headless compositor, `vinput`, `grim`). A new
  one sources it, as `files.sh` does, and checks what the program did (files, what a server
  received), not how it looks.
- With `LC_ALL=es_ES.UTF-8` `smoke-test.sh` starts them in Spanish; its screenshots are to be looked at.
- What cannot be checked this way is in [`docs/pending-tests.md`](../../docs/pending-tests.md).
