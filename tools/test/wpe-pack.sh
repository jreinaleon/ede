#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Inside tools/test/env.sh, after wpe.sh: packs the built WPE WebKit, stripped, so that other
# machines do not have to build it. The result goes to OUT (default /root/wpe-bin): the
# archive in parts GitHub accepts, its checksums and the packages it needs.
#   tools/test/env.sh run /opt/stonking /src/tools/test/wpe-pack.sh [OUT]
set -euo pipefail
out=${1:-/root/wpe-bin}
work=/root/wpesrc
version=$(sed -n 's/^Version: //p' /usr/local/lib/pkgconfig/wpe-webkit-2.0.pc)
dest=$(mktemp -d)
DESTDIR=$dest cmake --install $work/build >/dev/null
find "$dest" -type f \( -name '*.so*' -o -perm -u+x \) -exec sh -c \
	'for f; do if [ "$(head -c 4 "$f" | tail -c 3)" = ELF ]; then strip --strip-unneeded "$f"; fi; done' sh {} +
mkdir -p "$out"
rm -f "$out"/wpe.tar.xz* "$out"/SHA256SUMS
tar -C "$dest" -c usr | xz -T0 -9 | split -b 90M - "$out/wpe.tar.xz."
(cd "$out" && sha256sum wpe.tar.xz.* >SHA256SUMS)
# the packages of the libraries it loads, and the -dev ones its pkg-config files name
{
	find "$dest" -type f -exec sh -c 'for f; do [ "$(head -c 4 "$f" | tail -c 3)" = ELF ] && ldd "$f"; done; true' sh {} + |
		awk '$2 == "=>" && $3 ~ /^\// { print $3 }' | grep -v '^/usr/local/' | sort -u |
		while read -r lib; do
			dpkg -S "$lib" 2>/dev/null || dpkg -S "$(readlink -f "$lib")" 2>/dev/null || dpkg -S "${lib#/usr}" 2>/dev/null
		done | cut -d: -f1
	printf '%s\n' libglib2.0-dev libsoup-3.0-dev gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
		gstreamer1.0-plugins-bad glib-networking
} | sort -u >"$out/packages.txt"
echo "$version $(. /etc/os-release && echo "$VERSION_CODENAME") $(dpkg --print-architecture)" >"$out/VERSION"
rm -rf "$dest"
du -sh "$out"/*
