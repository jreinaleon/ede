# Native install next to Linux Mint

`install-from-mint.sh` installs Debian sid, EDE (Wayland only, built from this repository into
`/opt/ede`) and Claude Code into the free space of the disk of a running Linux Mint or Ubuntu.
No USB stick and no Debian installer.

```sh
wget https://raw.githubusercontent.com/jreinaleon/ede/main/tools/native/install-from-mint.sh
sudo bash install-from-mint.sh           # --check only looks and writes nothing
```

It expects one disk with the EFI partition (1), the running system (2), at least 60 GiB free
after them and nothing else, UEFI and Secure Boot off. It asks for a confirmation, a user name
and a password, then works alone (an hour or two). Log: `/var/log/ede-install.log`. After a
failure run it again: it goes on with the partition it made.

Boot: the new system has no boot loader of its own. The menu of Mint gets an entry that starts
`/vmlinuz` of Debian, so Debian kernel updates need nothing; Mint must stay installed.

In the new system: the sources are in `~/ede-work-v2/ede` (update a module with
`tools/build.sh --prefix /opt/ede <module>`), the login screen is `ede-greeter` (greetd), the
known networks of Mint are copied, and `~/x11-packages.txt` lists the X11 libraries that
dependencies brought (`tools/native/x11-packages.sh` writes it again). apt is told never to
install an X server or XWayland (`/etc/apt/preferences.d/ede-no-x11`).

To remove it: delete the third partition, `/etc/grub.d/42_ede_debian` and
`/etc/default/grub.d/99_ede_menu.cfg`, and run `sudo update-grub`.
