Test image of EDE Desktop on Debian sid (amd64), made by the "Live ISO" workflow from the commit of this pre-release. Spanish by default, web browser included, no installer. Nothing is kept after it is turned off. User `ede`, password `live`.

**This build was made automatically and has not been booted by anyone.** The recipe was tried on 2026-12-25 only in QEMU without hardware acceleration, not on a real computer, a USB stick or VirtualBox, nor with sound, network or Wi-Fi.

To try it in QEMU (Debian, Ubuntu, Linux Mint), download the ISO and the two scripts into one folder:

    bash vm-setup.sh     # p installs QEMU, 9 picks the ISO, s saves, q quits
    bash vm-run.sh

To write it to a USB stick (this erases it; check its name with `lsblk`):

    sudo dd if=ede-live-amd64.iso of=/dev/sdX bs=4M status=progress conv=fsync
