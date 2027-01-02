#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Install Debian sid with EDE (Wayland only) and Claude Code into the free space of the disk
# of the running Linux Mint (or Ubuntu), as a second system. See README.md.
#
# Usage: sudo bash install-from-mint.sh [--check]
#   --check   only check the computer and print what would be done; writes nothing
#
# What it changes outside the new partition: one entry in the partition table, one file in
# /etc/grub.d and one in /etc/default/grub.d of the running system, and its boot menu
# (update-grub). The EFI partition is not written by this script. It can be run again after a
# failure: it goes on where it was.
# Environment: EDE_BRANCH (default main).
set -euo pipefail

LABEL=ede-debian
TARGET=/mnt/ede-debian
MIRROR=https://deb.debian.org/debian
REPO=https://github.com/jreinaleon/ede.git
BRANCH=${EDE_BRANCH:-main}
PREFIX=/opt/ede
HOSTNAME_NEW=ede-laptop
MIN_GB=60
LOG=/var/log/ede-install.log

say() { printf '\n>>> %s\n' "$*"; }
die() { printf '\nERROR: %s\n' "$*" >&2; exit 1; }
list() { grep -hvE '^\s*(#|$)' "$@"; }

# ---------------------------------------------------------------- inside the new system
# Run with chroot as: install-from-mint.sh --inside STAGE USER
inside_apt() { DEBIAN_FRONTEND=noninteractive apt-get -y -o Dpkg::Options::=--force-confold "$@"; }

inside_base() {
  local user=$1
  cat > /etc/apt/sources.list <<EOF
deb $MIRROR sid main contrib non-free non-free-firmware
EOF
  # Wayland only: no X server and no XWayland, not even as a recommendation. Libraries of
  # X11 that other packages depend on are accepted and listed (x11-packages.sh)
  cat > /etc/apt/preferences.d/ede-no-x11 <<'EOF'
Package: xwayland xserver-xorg* xserver-common xorg xinit xterm xvfb
Pin: release *
Pin-Priority: -1
EOF
  # only recommended by the tools of the manual, and more than a gigabyte (with X11 tools)
  printf 'Package: texlive* openjdk-* default-jre* dblatex*\nPin: release *\nPin-Priority: -1\n' \
    > /etc/apt/preferences.d/ede-no-tex-java
  apt-get update
  inside_apt full-upgrade
  inside_apt install git ca-certificates curl gnupg sudo locales
  printf 'es_ES.UTF-8 UTF-8\nen_US.UTF-8 UTF-8\n' > /etc/locale.gen
  locale-gen
  echo 'LANG=es_ES.UTF-8' > /etc/default/locale
  ln -sf /usr/share/zoneinfo/Europe/Madrid /etc/localtime
  echo Europe/Madrid > /etc/timezone
  cat > /etc/default/keyboard <<'EOF'
XKBMODEL="pc105"
XKBLAYOUT="es"
XKBVARIANT=""
XKBOPTIONS=""
BACKSPACE="guess"
EOF
  # for the sessions that the login screen starts: they do not read /etc/default/keyboard
  grep -q '^XKB_DEFAULT_LAYOUT=' /etc/environment 2>/dev/null ||
    echo 'XKB_DEFAULT_LAYOUT=es' >> /etc/environment
  id "$user" >/dev/null 2>&1 || useradd -m -s /bin/bash "$user"
  local g
  for g in sudo audio video render input netdev plugdev; do
    ! getent group "$g" >/dev/null || usermod -aG "$g" "$user"
  done
}

inside_system() {
  local user=$1 src
  src=$(getent passwd "$user" | cut -d: -f6)/ede-work-v2/ede
  if [ ! -d "$src/.git" ]; then
    runuser -u "$user" -- git clone --branch "$BRANCH" "$REPO" "$src"
  fi
  say "Kernel, firmware and the packages of EDE"
  # an initramfs for any PC: this one is made from another system, so what dracut or
  # initramfs-tools would detect here is not to be trusted
  mkdir -p /etc/dracut.conf.d /etc/initramfs-tools/conf.d
  echo 'hostonly="no"' > /etc/dracut.conf.d/90-ede.conf
  echo 'RESUME=none' > /etc/initramfs-tools/conf.d/resume
  # the lists of the repository, without what only the live image needs
  # shellcheck disable=SC2046
  inside_apt install linux-image-amd64 \
    $(list "$src/tools/deps-build.txt" "$src/tools/deps-runtime.txt" "$src/tools/live/packages.list" |
      grep -vxE 'live-boot|live-config|live-config-systemd|user-setup')
  for g in lpadmin scanner bluetooth; do
    ! getent group "$g" >/dev/null || usermod -aG "$g" "$user"
  done
}

inside_build() {
  local user=$1 home src
  home=$(getent passwd "$user" | cut -d: -f6)
  src=$home/ede-work-v2/ede
  say "Building EDE into $PREFIX (about an hour)"
  # the build installs with sudo: allowed without password only while it runs
  local sudoers=/etc/sudoers.d/zz-ede-install
  echo "$user ALL=(root) NOPASSWD: ALL" > "$sudoers"
  chmod 440 "$sudoers"
  # shellcheck disable=SC2064
  trap "rm -f $sudoers" EXIT
  # some components copy files into ~/Desktop when they install: HOME must be the user's
  (cd "$src" &&
    runuser -u "$user" -- env HOME="$home" USER="$user" tools/build-all.sh --prefix "$PREFIX" &&
    runuser -u "$user" -- env HOME="$home" USER="$user" EDE_REPOS_FILE="$src/tools/repos-next.txt" \
      tools/build-all.sh --prefix "$PREFIX" --only ede-compositor)
  rm -f "$sudoers"
  trap - EXIT
  [ -x "$PREFIX/bin/startede-compositor" ] || die "EDE was not installed"
  [ -x "$PREFIX/bin/ede-greeter-session" ] || die "the login screen was not installed"

  say "Login screen and services"
  cat > /etc/greetd/config.toml <<EOF
[terminal]
vt = 7

[default_session]
command = "$PREFIX/bin/ede-greeter-session"
user = "_greetd"
EOF
  systemctl enable greetd.service NetworkManager.service
  systemctl set-default graphical.target
}

inside_claude() {
  local user=$1 key=/etc/apt/keyrings/claude-code.asc
  say "Claude Code"
  install -d -m 755 /etc/apt/keyrings
  curl -fsSL https://downloads.claude.ai/keys/claude-code.asc -o "$key"
  [ "$(gpg --show-keys --with-colons "$key" | awk -F: '$1 == "fpr" { print $10; exit }')" = \
    31DDDE24DDFAB679F42D7BD2BAA929FF1A7ECACE ] ||
    { rm -f "$key"; die "the signing key of Claude Code is not the expected one"; }
  echo "deb [signed-by=$key] https://downloads.claude.ai/claude-code/apt/stable stable main" \
    > /etc/apt/sources.list.d/claude-code.list
  apt-get update
  inside_apt install claude-code
  local home src
  home=$(getent passwd "$user" | cut -d: -f6)
  src=$home/ede-work-v2/ede
  runuser -u "$user" -- "$src/tools/native/x11-packages.sh" > "$home/x11-packages.txt"
  chown "$user:" "$home/x11-packages.txt"
  apt-get clean
}

if [ "${1:-}" = --inside ]; then
  export LANG=C.UTF-8 LC_ALL=C.UTF-8 PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
  "inside_$2" "$3"
  exit 0
fi

# ---------------------------------------------------------------- on the running system
check_only=0
case ${1:-} in
  '') ;;
  --check) check_only=1 ;;
  -h|--help) sed -n '4,16p' "$0"; exit 0 ;;
  *) die "unknown option: $1" ;;
esac
[ "$(id -u)" = 0 ] || die "run it with sudo: sudo bash $0"
self=$(readlink -f "$0")
[ -f "$self" ] || die "save the script to a file and run it from there"

for c in findmnt blkid sfdisk partx mkfs.ext4 wget dpkg-deb xz sha256sum gpgv update-grub; do
  command -v "$c" >/dev/null || die "missing command: $c"
done
[ "$(uname -m)" = x86_64 ] || die "only for 64-bit PCs"

# --- the disk must look exactly as expected
sys() { cat "/sys/class/block/$1/$2"; }
rootdev=$(readlink -f "$(findmnt -no SOURCE /)")
efidev=$(readlink -f "$(findmnt -no SOURCE /boot/efi)") ||
  die "no EFI partition mounted on /boot/efi: this script needs a UEFI installation"
rootname=${rootdev##*/}
[ -e "/sys/class/block/$rootname/partition" ] || die "/ is not on a plain partition ($rootdev)"
disk=$(basename "$(dirname "$(readlink -f "/sys/class/block/$rootname")")")
DISK=/dev/$disk
part() { # part NUMBER: name of that partition of the disk, empty if there is none
  local p
  for p in "/sys/class/block/$disk/$disk"*; do
    [ -f "$p/partition" ] && [ "$(cat "$p/partition")" = "$1" ] && { basename "$p"; return; }
  done
  return 0
}
p1=$(part 1); p2=$(part 2); p3=$(part 3)
count=$(find "/sys/class/block/$disk/" -mindepth 2 -maxdepth 2 -name partition | wc -l)
[ "$rootname" = "$p2" ] || die "/ is not partition 2 of $DISK"
[ "${efidev##*/}" = "$p1" ] || die "the EFI partition is not partition 1 of $DISK"
[ "$(blkid -s TYPE -o value "$efidev")" = vfat ] || die "$efidev is not FAT"
[ "$(blkid -p -s PTTYPE -o value "$DISK")" = gpt ] || die "$DISK does not have a GPT partition table"

resume=0
if [ -z "$p3" ] && [ "$count" = 2 ]; then
  ss=$(blockdev --getss "$DISK")
  p2_end=$(($(sys "$p2" start) + $(sys "$p2" size)))                     # in 512-byte units
  free_start=$(((p2_end + 2047) / 2048 * 2048))                          # aligned to 1 MiB
  free_gb=$((($(sys "$disk" size) - 2048 - free_start) / 2097152))
  [ "$free_gb" -ge "$MIN_GB" ] || die "only $free_gb GiB free after $p2; $MIN_GB are needed"
elif [ -n "$p3" ] && [ "$count" = 3 ] &&
  [ "$(blkid -p -s PART_ENTRY_NAME -o value "/dev/$p3" || true)" = "$LABEL" ]; then
  fs=$(blkid -p -s TYPE -o value "/dev/$p3" || true)
  fslabel=$(blkid -p -s LABEL -o value "/dev/$p3" || true)
  [ -z "$fs" ] || { [ "$fs" = ext4 ] && [ "$fslabel" = "$LABEL" ]; } ||
    die "/dev/$p3 has something that this script did not put there"
  resume=1
  free_gb=$(($(sys "$p3" size) / 2097152))
else
  die "$DISK must have only partitions 1 (EFI) and 2 (this system) and free space after them;
it has $count partitions. Nothing was changed."
fi

# --- Secure Boot: the boot menu of this system cannot start a Debian kernel with it on
sb=$(od -An -j4 -N1 -tu1 /sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c \
  2>/dev/null | tr -d ' ' || true)
if [ "$sb" = 1 ]; then
  die "Secure Boot is ON. The boot menu of Mint refuses to start a Debian kernel with it.
Restart, enter the firmware setup (F2 or Del), disable Secure Boot, start Mint and run
this script again. Nothing was changed."
fi

echo
echo "Disk $DISK:"
echo "  $p1  EFI               not written"
echo "  $p2  this system       not resized, not formatted"
if [ "$resume" = 1 ]; then
  echo "  $p3  $free_gb GiB         from an earlier run of this script: it goes on with it"
else
  echo "  new  $free_gb GiB          Debian sid + EDE + Claude Code"
fi
echo "Other disks are not touched. Secure Boot: off."
if [ "$check_only" = 1 ]; then
  echo "Check only: nothing was changed."
  exit 0
fi

for s in /sys/class/power_supply/A*/online; do
  [ -r "$s" ] && [ "$(cat "$s")" = 0 ] && echo "WARNING: plug in the charger, this takes more than an hour."
done
echo
read -rp 'Type INSTALL to go on: ' answer
[ "$answer" = INSTALL ] || die "cancelled; nothing was changed"

user=${SUDO_USER:-jose}
[ "$user" != root ] || user=jose
read -rp "User name in the new system [$user]: " answer
user=${answer:-$user}
[[ $user =~ ^[a-z][a-z0-9_-]{0,30}$ ]] || die "not a valid user name: $user"
while :; do
  read -rsp "Password for $user: " pass; echo
  read -rsp "Repeat it: " pass2; echo
  [ -n "$pass" ] && [ "$pass" = "$pass2" ] && break
  echo "Empty or not the same; again."
done
unset pass2
echo "Nothing else is asked from now on. Log: $LOG"

exec > >(trap '' INT; exec tee -a "$LOG") 2>&1

# keep the computer awake while it works
inhibit=
if command -v systemd-inhibit >/dev/null && [ -d /run/systemd/system ]; then
  systemd-inhibit --what=sleep:idle:handle-lid-switch --why="installing Debian" sleep infinity &
  inhibit=$!
fi

work=$(mktemp -d)
cleanup() {
  local code=$?
  [ -z "$inhibit" ] || kill "$inhibit" 2>/dev/null || true
  rm -f "$TARGET/usr/sbin/policy-rc.d" 2>/dev/null || true
  if mountpoint -q "$TARGET"; then
    umount -R "$TARGET" 2>/dev/null || umount -R -l "$TARGET" || true
  fi
  rm -rf "$work"
  [ "$code" = 0 ] || printf '\nIt stopped (see %s). Run the same command again to go on.\n' "$LOG"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

# --- the partition
if [ "$resume" = 0 ]; then
  say "Creating the partition"
  backup=/var/backups/ede-partition-table-$(date +%Y%m%d-%H%M%S).sfdisk
  mkdir -p /var/backups
  sfdisk --dump "$DISK" > "$backup"
  echo "Copy of the partition table as it was: $backup"
  before="$(sys "$p1" start) $(sys "$p1" size) $(sys "$p2" start) $(sys "$p2" size)"
  echo "start=$((free_start * 512 / ss)), type=0FC63DAF-8483-4772-8E79-3D69D8477DE4, name=$LABEL" |
    sfdisk --append --no-reread --force "$DISK"
  partx -a --nr 3 "$DISK" 2>/dev/null || partx -u "$DISK"
  udevadm settle 2>/dev/null || sleep 2
  p3=$(part 3)
  [ -n "$p3" ] || die "the kernel does not see the new partition; restart and run the script again"
  [ "$before" = "$(sys "$p1" start) $(sys "$p1" size) $(sys "$p2" start) $(sys "$p2" size)" ] ||
    die "partitions 1 or 2 changed; restore with: sfdisk $DISK < $backup"
  [ "$(sys "$p3" start)" -ge "$p2_end" ] || die "the new partition overlaps $p2"
fi
NEW=/dev/$p3
for _ in 1 2 3 4 5; do [ -b "$NEW" ] && break; sleep 1; done
[ -b "$NEW" ] || die "$NEW does not exist"
findmnt -rn -S "$NEW" >/dev/null && die "$NEW is mounted; unmount it and run the script again"
# a partition just made is always formatted: the space may hold remains of older file systems
if [ "$resume" = 0 ] || [ "$(blkid -p -s TYPE -o value "$NEW" || true)" != ext4 ]; then
  mkfs.ext4 -q -F -L "$LABEL" "$NEW"
fi
mkdir -p "$TARGET"
mount "$NEW" "$TARGET"
uuid=$(blkid -p -s UUID -o value "$NEW")

# --- Debian
if [ ! -e "$TARGET/var/lib/ede-install/debootstrap" ]; then
  say "Installing the Debian sid base system"
  # the current debootstrap and keys of sid: the ones of this system may be too old
  wget -qO "$work/Packages.xz" "$MIRROR/dists/sid/main/binary-all/Packages.xz"
  xz -d "$work/Packages.xz"
  for pkg in debootstrap debian-archive-keyring; do
    info=$(awk -v RS= -v p="Package: $pkg" 'index($0 "\n", p "\n") == 1' "$work/Packages")
    file=$(awk '$1 == "Filename:" { print $2; exit }' <<<"$info")
    sum=$(awk '$1 == "SHA256:" { print $2; exit }' <<<"$info")
    [ -n "$file" ] || die "$pkg not found on the mirror"
    wget -qO "$work/$pkg.deb" "$MIRROR/$file"
    echo "$sum  $work/$pkg.deb" | sha256sum -c --quiet
    dpkg-deb -x "$work/$pkg.deb" "$work/tools"
  done
  keyring=$(find "$work/tools" -name 'debian-archive-keyring.[pg]gp' -type f | head -n 1)
  [ -n "$keyring" ] || die "no keyring in debian-archive-keyring"
  # what a half finished bootstrap left
  find "$TARGET" -mindepth 1 -maxdepth 1 ! -name lost+found -exec rm -rf --one-file-system {} +
  DEBOOTSTRAP_DIR=$work/tools/usr/share/debootstrap \
    bash "$work/tools/usr/sbin/debootstrap" --arch=amd64 --keyring="$keyring" \
    --include=ca-certificates sid "$TARGET" "$MIRROR"
  mkdir -p "$TARGET/var/lib/ede-install"
  touch "$TARGET/var/lib/ede-install/debootstrap"
fi

mount -t proc proc "$TARGET/proc"
for d in sys dev; do
  mount --rbind "/$d" "$TARGET/$d"
  mount --make-rslave "$TARGET/$d"
done
mount -t tmpfs tmpfs "$TARGET/run"
rm -f "$TARGET/etc/resolv.conf"
cp -L /etc/resolv.conf "$TARGET/etc/resolv.conf"
printf '#!/bin/sh\nexit 101\n' > "$TARGET/usr/sbin/policy-rc.d" # no services from here
chmod 755 "$TARGET/usr/sbin/policy-rc.d"

echo "$HOSTNAME_NEW" > "$TARGET/etc/hostname"
printf '127.0.0.1\tlocalhost\n127.0.1.1\t%s\n' "$HOSTNAME_NEW" > "$TARGET/etc/hosts"
# certificates added by hand to this system are needed there too
if compgen -G '/usr/local/share/ca-certificates/*.crt' >/dev/null; then
  mkdir -p "$TARGET/usr/local/share/ca-certificates"
  cp /usr/local/share/ca-certificates/*.crt "$TARGET/usr/local/share/ca-certificates/"
  chroot "$TARGET" /usr/sbin/update-ca-certificates >/dev/null
fi

install -m 755 "$self" "$TARGET/var/lib/ede-install/install.sh"
inside() { chroot "$TARGET" /bin/bash /var/lib/ede-install/install.sh --inside "$1" "$user"; }

say "Basic configuration: Spanish, Madrid, user $user"
inside base
printf '%s:%s\n' "$user" "$pass" | chroot "$TARGET" /usr/sbin/chpasswd
unset pass

if [ ! -e "$TARGET/swapfile" ]; then
  fallocate -l 8G "$TARGET/swapfile"
  chmod 600 "$TARGET/swapfile"
  mkswap -q "$TARGET/swapfile"
fi
cat > "$TARGET/etc/fstab" <<EOF
UUID=$uuid  /     ext4  errors=remount-ro  0  1
/swapfile   none  swap  sw                 0  0
EOF

inside system

# the networks (Wi-Fi passwords included) this computer already knows
nm=etc/NetworkManager/system-connections
if compgen -G "/$nm/*" >/dev/null; then
  say "Copying the known networks"
  mkdir -p "$TARGET/$nm"
  for f in "/$nm"/*; do
    # not tied to a user or to a network interface name of this system
    sed -E '/^(permissions|interface-name)=/d' "$f" > "$TARGET/$nm/${f##*/}"
    chmod 600 "$TARGET/$nm/${f##*/}"
  done
fi

inside build
inside claude
rm -f "$TARGET/etc/resolv.conf" # NetworkManager writes it
compgen -G "$TARGET/boot/vmlinuz-*" >/dev/null && [ -e "$TARGET/vmlinuz" ] && [ -e "$TARGET/initrd.img" ] ||
  die "the new system has no kernel"

# --- the boot menu of this system
say "Adding Debian to the boot menu"
# /vmlinuz and /initrd.img are links that Debian keeps pointing to its newest kernel, so
# this entry stays right after its updates
cat > /etc/grub.d/42_ede_debian <<EOF
#!/bin/sh
exec tail -n +3 "\$0"
menuentry "Debian sid (EDE)" {
    insmod part_gpt
    insmod ext2
    search --no-floppy --fs-uuid --set=root $uuid
    linux /vmlinuz root=UUID=$uuid ro quiet
    initrd /initrd.img
}
EOF
chmod 755 /etc/grub.d/42_ede_debian
mkdir -p /etc/default/grub.d
cat > /etc/default/grub.d/99_ede_menu.cfg <<'EOF'
# written by install-from-mint.sh: show the boot menu, to choose between the two systems
GRUB_TIMEOUT_STYLE=menu
GRUB_TIMEOUT=8
GRUB_RECORDFAIL_TIMEOUT=8
EOF
update-grub

say "Done."
echo "Restart and choose \"Debian sid (EDE)\" in the boot menu. Log in as $user."
echo "Claude Code: run  claude  in a terminal, inside ~/ede-work-v2/ede."
