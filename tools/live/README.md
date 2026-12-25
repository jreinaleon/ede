# EDE live CD / USB

A Debian sid live system with EDE (web browser included), Spanish by default, with no
installer. Nothing is kept after it is turned off.

## Try it in a virtual machine (QEMU)

For anyone who wants to try an image, on Debian, Ubuntu or Linux Mint. From the folder
with these scripts and the ISO:

    ./vm-setup.sh     # menu: p installs QEMU, 9 picks the ISO, s saves, q quits
    ./vm-run.sh       # starts the image

The two scripts need nothing else from the repository.

## Write it to a USB stick

It erases the stick. Check its name with `lsblk` first (`/dev/sdX` is the whole stick):

    sudo dd if=ede-live-amd64.iso of=/dev/sdX bs=4M status=progress conv=fsync

## Build the image

On Debian sid (for example `ede-sid`):

    tools/live/build-iso.sh --deps

The result is `../build-live/ede-live-amd64.iso`, with its `.sha256`. It takes about 20 GB
of disk and downloads packages from the Debian mirror. Developers try it in VirtualBox,
as they try everything else.

## What is in it

- The session starts by itself; after logging out, the login screen (user `ede`,
  password `live`). `sudo` asks for no password.
- Kernel parameters (language, keyboard, time zone) are in `build-iso.sh`; they can be
  changed in the boot menu.
- Packages: the `.deb` of `tools/make-deb.sh`, `tools/deps-runtime.txt` and
  `tools/live/packages.list`. Files added to the system: `includes/`; `hooks/` runs
  inside the image while it is built.
