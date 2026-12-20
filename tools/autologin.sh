#!/usr/bin/env bash
# Log a user in automatically on tty1 and start the EDE session there, with no display
# manager: a systemd drop-in for getty@tty1 (agetty --autologin) and a short block in the
# user's login profile that runs <prefix>/bin/startede-compositor on tty1.
#
# Usage: tools/autologin.sh [--prefix DIR] [--user NAME] [--remove]
#   --prefix DIR  where EDE is installed (default: /opt/ede, the Debian package)
#   --user NAME   the user to log in (default: the one running the script)
#   --remove      undo both changes; the next boot shows the normal login prompt
#
# Run it as the user (it calls sudo for the drop-in). Meant for test VMs and single-user
# machines: anyone at the console gets that user's session with no password.
#
# Safeguards: the profile block only acts on tty1, never inside a running Wayland session,
# and runs startede-compositor without exec, so if the compositor fails or the user logs out
# the console falls back to a shell instead of looping through getty. EDE_NO_AUTOSTART=1 in
# the environment skips it. Other consoles (Ctrl+Alt+F2...) and SSH are not touched.
set -euo pipefail

prefix=/opt/ede; user=$(id -un); remove=0
while [ $# -gt 0 ]; do
  case $1 in
    --prefix) prefix=$(realpath -m "$2"); shift ;;
    --user) user=$2; shift ;;
    --remove) remove=1 ;;
    -h|--help) sed -n '2,16p' "$0"; exit 0 ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
  esac
  shift
done

home=$(getent passwd "$user" | cut -d: -f6)
[ -n "$home" ] || { echo "No such user: $user" >&2; exit 1; }

dropin_dir=/etc/systemd/system/getty@tty1.service.d
dropin=$dropin_dir/ede-autologin.conf
begin='# >>> EDE autologin (tools/autologin.sh) >>>'
end='# <<< EDE autologin <<<'

# bash reads ~/.bash_profile if it exists and ~/.profile otherwise; other shells read ~/.profile
profile=$home/.profile
[ -f "$home/.bash_profile" ] && profile=$home/.bash_profile

strip_block() {
  [ -f "$1" ] || return 0
  sed -i "\|^$begin\$|,\|^$end\$|d" "$1"
}

if [ "$remove" = 1 ]; then
  sudo rm -f "$dropin"
  sudo rmdir "$dropin_dir" 2>/dev/null || true
  sudo systemctl daemon-reload
  for f in "$home/.bash_profile" "$home/.profile"; do strip_block "$f"; done
  echo "Autologin removed. The next boot shows the login prompt on tty1."
  exit 0
fi

[ -x "$prefix/bin/startede-compositor" ] ||
  { echo "Not found: $prefix/bin/startede-compositor (use --prefix)" >&2; exit 1; }

agetty=$(command -v agetty || echo /sbin/agetty)
sudo mkdir -p "$dropin_dir"
sudo tee "$dropin" >/dev/null <<EOF
# Written by ede/tools/autologin.sh; remove it with: tools/autologin.sh --remove
[Service]
ExecStart=
ExecStart=-$agetty -o '-p -f -- \\\\u' --noclear --autologin $user %I \$TERM
EOF
sudo systemctl daemon-reload

for f in "$home/.bash_profile" "$home/.profile"; do strip_block "$f"; done
cat >>"$profile" <<EOF
$begin
if [ "\$(tty)" = /dev/tty1 ] && [ -z "\$WAYLAND_DISPLAY" ] && [ -z "\$EDE_NO_AUTOSTART" ] &&
   [ -x "$prefix/bin/startede-compositor" ]; then
    "$prefix/bin/startede-compositor"
fi
$end
EOF

echo "Autologin set for $user on tty1 ($dropin, block in $profile)."
echo "It takes effect at the next boot; undo it with: tools/autologin.sh --remove"
