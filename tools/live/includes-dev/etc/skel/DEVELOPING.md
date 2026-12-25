# Developing EDE on this live system

The repository is in `~/ede` and everything needed to build it is installed. Start with
`~/ede/CLAUDE.md` and `~/ede/docs/STATUS.md`.

    cd ~/ede && git pull
    tools/build.sh --prefix ~/ede-install ede-compositor    # one module
    tools/build-all.sh --prefix ~/ede-install               # everything (FLTK is downloaded)

**What you change is lost when the machine is turned off**, and a full build lives in
memory (8 GB of RAM or more). To keep the home folder and the system changes, give the
machine a disk or partition of its own, prepare it once and restart. It erases it, so check
its name with `lsblk` (in the QEMU machine of `vm-run.sh` the empty disk is `/dev/vda`):

    sudo mkfs.ext4 -L persistence /dev/vda
    sudo mount /dev/vda /mnt && echo "/ union" | sudo tee /mnt/persistence.conf && sudo umount /mnt

SSH server (change the password first, it is public): `passwd`, then
`sudo ssh-keygen -A && sudo systemctl start ssh`.
