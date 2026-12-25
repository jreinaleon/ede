# WPE WebKit, already built

Binary of WPE WebKit 2.54.6 for the test chroot of `tools/test/env.sh` (Ubuntu 26.10, amd64),
stripped, so that sessions do not compile it for hours. Source, unmodified:
<https://wpewebkit.org/releases/wpewebkit-2.54.6.tar.xz> (LGPL-2.1 and BSD; see the licences in
that archive). Built with `tools/test/wpe.sh`, packed with `tools/test/wpe-pack.sh`.

Restore it from a clone of `ede`: `tools/test/wpe-restore.sh /opt/stonking`.

This branch has no history in common with `main`; keep it at one commit and never merge it.
