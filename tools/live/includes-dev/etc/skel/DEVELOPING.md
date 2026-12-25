# Developing EDE on this live system

The repository is in `~/ede` and everything needed to build it is installed. Start with
`~/ede/CLAUDE.md` and `~/ede/docs/STATUS.md`.

    cd ~/ede && git pull
    tools/build.sh --prefix ~/ede-install ede-compositor    # one module
    tools/build-all.sh --prefix ~/ede-install               # everything (FLTK is downloaded)

## Keep your changes on the USB stick

Without this, **everything is lost when the machine is turned off**. Once, on the stick the
system started from (8 GB or more; nothing on it is erased):

    sudo ede-persist

and restart. In a virtual machine with an empty disk instead (`/dev/vda` in `vm-run.sh`; this
erases that disk): `sudo mkfs.ext4 -L persistence /dev/vda`, then
`sudo mount /dev/vda /mnt && echo "/ union" | sudo tee /mnt/persistence.conf && sudo umount /mnt`.

## Claude Code

It installs itself the first time there is a network (`systemctl status ede-claude-install`
says how it went). Then, in a terminal:

    cd ~/ede && claude

and sign in with your own account: if the browser does not do it, open the address it shows
on another device and paste the code. To push to GitHub: `gh auth login`.

## Other

SSH server (change the password first, it is public): `passwd`, then
`sudo ssh-keygen -A && sudo systemctl start ssh`.
