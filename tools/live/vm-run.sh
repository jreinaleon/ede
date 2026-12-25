#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Start the EDE live image in the machine prepared with vm-setup.sh.
#
# Usage: tools/live/vm-run.sh [--print] [ISO] [-- QEMU-OPTIONS]
#   ISO      the image (default: the one chosen in vm-setup.sh)
#   --print  write the QEMU command instead of running it
# Ctrl+Alt+G frees the mouse and keyboard, Ctrl+Alt+F switches to full screen.
# Environment: EDE_VM_DIR (where the machine is kept, default ~/ede-vm).
set -euo pipefail
# the settings come from vm.conf, and the commas belong to QEMU's options
# shellcheck disable=SC2054,SC2154
main() {

dir=${EDE_VM_DIR:-$HOME/ede-vm}
[ -f "$dir/vm.conf" ] || { echo "vm-run.sh: no machine yet, run vm-setup.sh first" >&2; exit 1; }
# shellcheck disable=SC1091
. "$dir/vm.conf"

print=0
while [ $# -gt 0 ]; do
  case $1 in
    --print) print=1 ;;
    --) shift; break ;;
    -h|--help) sed -n '4,11p' "$0"; exit 0 ;;
    -*) echo "vm-run.sh: unknown option: $1" >&2; exit 1 ;;
    *) iso=$1 ;;
  esac
  shift
done
[ -f "$iso" ] || { echo "vm-run.sh: there is no ISO at $iso" >&2; exit 1; }

cmd=(qemu-system-x86_64 -name "EDE live" -machine q35 -m "$memory" -smp "$cpus")
if [ -w /dev/kvm ]; then
  cmd+=(-enable-kvm -cpu host)
else
  echo "vm-run.sh: no access to /dev/kvm, the machine will be very slow" >&2
  cmd+=(-cpu max)
fi
if [ "$firmware" = uefi ]; then
  [ -f "$dir/OVMF_VARS.fd" ] && [ -f /usr/share/OVMF/OVMF_CODE_4M.fd ] ||
    { echo "vm-run.sh: the UEFI firmware is missing, run vm-setup.sh (p, then s)" >&2; exit 1; }
  cmd+=(-drive "if=pflash,format=raw,readonly=on,file=/usr/share/OVMF/OVMF_CODE_4M.fd"
        -drive "if=pflash,format=raw,file=$dir/OVMF_VARS.fd")
fi
cmd+=(-device qemu-xhci -device usb-tablet)
# a comma in a file name is written twice for QEMU
file=${iso//,/,,}
if [ "$media" = usb ]; then
  cmd+=(-drive "if=none,id=live,format=raw,readonly=on,file=$file"
        -device usb-storage,drive=live,removable=on,bootindex=0)
else
  cmd+=(-drive "if=none,id=live,format=raw,media=cdrom,readonly=on,file=$file"
        -device ide-cd,drive=live,bootindex=0)
fi
if [ "$disk" != 0 ] && [ -f "$dir/disk.qcow2" ]; then
  cmd+=(-drive "if=virtio,format=qcow2,file=${dir//,/,,}/disk.qcow2")
fi
cmd+=(-vga none -device "virtio-vga,xres=${screen%x*},yres=${screen#*x}")
if [ "$window" = gtk ]; then
  # the keys of EDE (Super) reach the machine while the pointer is over its window
  cmd+=(-display gtk,grab-on-hover=on,zoom-to-fit=off)
else
  cmd+=(-display sdl)
fi
# without a sound server QEMU would not start at all: go on in silence
if [ "$sound" = yes ]; then
  if [ -n "${PULSE_SERVER:-}" ] || [ -S "${XDG_RUNTIME_DIR:-/nonexistent}/pulse/native" ]; then
    cmd+=(-audiodev pa,id=snd -device intel-hda -device hda-duplex,audiodev=snd)
  else
    echo "vm-run.sh: no sound server found, the machine has no sound" >&2
  fi
fi
cmd+=(-nic user,model=virtio-net-pci "$@")

if [ "$print" = 1 ]; then
  printf '%q ' "${cmd[@]}"; echo
else
  exec "${cmd[@]}"
fi
}
main "$@"
