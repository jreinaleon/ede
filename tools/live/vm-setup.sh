#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Menu to prepare the QEMU virtual machine that tries the EDE live image; vm-run.sh starts it.
#
# Usage: tools/live/vm-setup.sh
# Environment: EDE_VM_DIR (where the machine is kept, default ~/ede-vm).
set -euo pipefail

dir=${EDE_VM_DIR:-$HOME/ede-vm}
conf=$dir/vm.conf

memory=4096 cpus=2 disk=20 firmware=uefi media=usb screen=1280x800 window=gtk sound=yes
iso=$HOME/ede-live-amd64.iso
# shellcheck disable=SC1090
[ ! -f "$conf" ] || . "$conf"

ask() { # VARIABLE QUESTION PATTERN
  local answer
  read -rp "$2 [${!1}]: " answer || return 0
  [ -n "$answer" ] || return 0
  if [[ $answer =~ $3 ]]; then
    printf -v "$1" '%s' "$answer"
  else
    echo "Not valid: $answer"
  fi
}

save() {
  mkdir -p "$dir"
  local v
  for v in memory cpus disk firmware media screen window sound iso; do
    printf '%s=%q\n' "$v" "${!v}"
  done > "$conf"
  if [ "$disk" != 0 ] && [ ! -f "$dir/disk.qcow2" ]; then
    qemu-img create -q -f qcow2 "$dir/disk.qcow2" "${disk}G"
    echo "Disk created: $dir/disk.qcow2"
  fi
  if [ "$firmware" = uefi ] && [ ! -f "$dir/OVMF_VARS.fd" ]; then
    if [ -f /usr/share/OVMF/OVMF_VARS_4M.fd ]; then
      cp /usr/share/OVMF/OVMF_VARS_4M.fd "$dir/OVMF_VARS.fd"
    else
      echo "UEFI firmware not found: install the packages (option p)"
    fi
  fi
  echo "Saved in $conf"
}

install_packages() {
  sudo apt-get install -y qemu-system-x86 qemu-system-gui qemu-utils ovmf
  [ -w /dev/kvm ] || {
    echo "No access to /dev/kvm. Run: sudo usermod -aG kvm $USER  (then log in again)"
    echo "If /dev/kvm does not exist, enable virtualization in the BIOS of the computer."
  }
}

while true; do
  cat <<MENU

EDE live: virtual machine
  1) Memory (MB)          $memory
  2) Processors           $cpus
  3) Empty disk (GB)      $disk   (0: none)
  4) Firmware             $firmware   (uefi, bios)
  5) Start the image as   $media   (usb, cd)
  6) Screen size          $screen
  7) Window               $window   (gtk, sdl)
  8) Sound                $sound   (yes, no)
  9) ISO file             $iso
  p) Install the packages QEMU needs
  s) Save and create the machine
  d) Delete the disk
  q) Quit
MENU
  read -rp "> " option || break
  case $option in
    1) ask memory "Memory in MB" '^[1-9][0-9]{2,5}$' ;;
    2) ask cpus "Processors" '^[1-9][0-9]?$' ;;
    3) ask disk "Disk in GB" '^[0-9]{1,4}$' ;;
    4) ask firmware "uefi or bios" '^(uefi|bios)$' ;;
    5) ask media "usb or cd" '^(usb|cd)$' ;;
    6) ask screen "Width x height" '^[0-9]{3,4}x[0-9]{3,4}$' ;;
    7) ask window "gtk or sdl" '^(gtk|sdl)$' ;;
    8) ask sound "yes or no" '^(yes|no)$' ;;
    9) ask iso "Path of the ISO" '.' ;;
    p) install_packages || echo "The packages were not installed" ;;
    s) if command -v qemu-img >/dev/null; then save; else echo "Install the packages first (option p)"; fi ;;
    d) read -rp "Delete $dir/disk.qcow2? (yes/no): " sure || sure=no
       [ "$sure" != yes ] || rm -f "$dir/disk.qcow2" ;;
    q) break ;;
    *) echo "Unknown option: $option" ;;
  esac
done
