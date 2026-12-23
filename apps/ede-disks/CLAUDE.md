# ede-disks

Disks and partitions (catalogue no. 28): format, partition, mount, resize, check and the
health of the drives. New (2026-12-23). It is a front end of udisks2 on the system bus; there
is no daemon or privileged helper of our own, polkit asks for what needs a password.

Component of EDE Desktop 3.0 (native Wayland on the own compositor, patched FLTK 1.4, C++23).
The common rules are in the `jreinaleon/ede` repository, folder `docs/`.

## Depends on

- ede-core (find_package(ede-core)), with sdbus-c++
- at run time: udisks2; ede-polkit-agent for the password. Without udisks2 the window says so.
  A file system is offered only when udisks finds its tools (`e2fsprogs`, `dosfstools`,
  `exfatprogs`, `ntfs-3g`, `btrfs-progs`, `xfsprogs`, `f2fs-tools`); LUKS needs `cryptsetup`.

## Build

`tools/build.sh ede-disks` from the root of `ede`; tests with `--tests`.

## Specification

- `core/model.{h,cpp}`: udisks' objects as disks, partitions and free space, and what may be
  done with each (`allowed`). No D-Bus calls, no user texts.
- `core/ops.{h,cpp}`: the calls to udisks, all asynchronous. `ede-disks.cpp`, `dialogs.cpp`:
  the window.
- Per part: mount, unmount, unlock, lock, swap on and off, format (optionally LUKS2 and
  overwriting with zeros), delete, resize, rename, check, repair; new partition in free space.
  Per disk: new GPT or MBR table, health (SMART of SATA and NVMe, self tests), eject, power off.
- Safeguards:
  - Nothing is erased, deleted or resized while it is mounted, used as swap, unlocked or held
    by the kernel (`/sys/class/block/*/holders`: LVM, RAID). What is mounted at `/`, `/boot`,
    `/usr`, `/var`, `/etc` or `/home` can't be unmounted either.
  - A new table needs every part of the disk free.
  - Destructive steps ask first, naming the part; Enter and Escape mean "Cancel". After the
    answer the disk is read again and nothing is done if it is not what was shown.
  - A part listed in `fstab` or `crypttab` gets a warning.
- Resize: only unmounted, and only the file systems udisks can resize offline (ext2/3/4,
  NTFS; XFS grow). Shrink: check, file system, partition. Grow: check, partition, file system.
  The start of a partition never moves.

## Traps

- ext: `Filesystem.Check` is not enough for `resize2fs`; the program calls `Repair`
  (`e2fsck -p`) before resizing.
- NTFS: after a resize `ntfsresize` marks the volume, and a second resize needs Windows to
  check it (or "Repair").
- Testing in a container whose kernel reads no partition tables: partitions vanish after a
  re-read; run `partx -a /dev/loopN` in a loop beside the test.

## Pending

- No moving of partitions, no resize of encrypted or mounted volumes, no change of password,
  no disk images, benchmark, mount options at boot, LVM or RAID management.
- The MBR extended partition can't be created (existing ones are shown and used).
- No manual in EDE's help. Its own GitHub repository and CI workflow are not created.

## How to test

- `ctest`: `model` (objects made up in the test) and `udisks`, which needs root, a running
  udisks2 and loop devices, and `EDE_DISKS_TEST_REAL=1`; it writes only to its own image file.
- Done in the cloud (Ubuntu 24.04, udisks 2.10.1, headless sway): both tests, also with
  ASan/UBSan, and the window on loop devices. Health and eject only with a made-up drive.
  LUKS not tried (no dm-crypt there), no real drive.

## Tests in the VM

- ⬜ Test 6.33 of `ede/docs/pending-tests.md`.

## Rules

- Code comments and commit messages in English. Wayland only.
- If anything in this file (state, pending) changes, update it in the same commit.

## Icons on buttons (2026-12-23)
Buttons carry icons of the theme through `edelib::button_icon` (`edelib/ToolBar.h`); without the icon the text stays. Rebuild `ede-core` first. Tried only in headless sway.
