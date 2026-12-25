#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Inside tools/test/env.sh: builds WPE WebKit (for ede-web) from wpewebkit.org into /usr/local.
# It is not packaged in Ubuntu. Hours on four cores; a second run goes on where it stopped.
#   tools/test/env.sh run /opt/stonking /src/tools/test/wpe.sh [VERSION]
set -euo pipefail
version=${1:-2.54.6}
work=/root/wpesrc
export DEBIAN_FRONTEND=noninteractive
env -u https_proxy -u HTTPS_PROXY bash -c '
	grep -q "^deb-src" /etc/apt/sources.list || sed -n "s/^deb /deb-src /p" /etc/apt/sources.list >>/etc/apt/sources.list
	apt-get update -qq
	# its dependencies are those of WebKitGTK, which is packaged
	apt-get build-dep -y -qq webkit2gtk >/tmp/wpe-deps.log
	apt-get install -y -qq libgstreamer-plugins-base1.0-dev libgstreamer-plugins-bad1.0-dev \
		gstreamer1.0-plugins-good gstreamer1.0-plugins-bad unifdef ruby gperf >>/tmp/wpe-deps.log'
mkdir -p $work
cd $work
if [ ! -d "wpewebkit-$version" ]; then
	curl -fsSO "https://wpewebkit.org/releases/wpewebkit-$version.tar.xz"
	sum=$(curl -fsS "https://wpewebkit.org/release/wpewebkit-$version.html" | grep -oE 'sha256sum: [0-9a-f]{64}' | cut -d' ' -f2)
	echo "$sum  wpewebkit-$version.tar.xz" | sha256sum -c -
	tar xf "wpewebkit-$version.tar.xz"
fi
cmake -S "wpewebkit-$version" -B build -G Ninja -DPORT=WPE -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_INSTALL_PREFIX=/usr/local -DENABLE_WPE_LEGACY_API=OFF -DENABLE_SPELLCHECK=OFF \
	-DENABLE_DOCUMENTATION=OFF -DENABLE_INTROSPECTION=OFF -DENABLE_BUBBLEWRAP_SANDBOX=OFF \
	-DUSE_LIBBACKTRACE=OFF >cmake.log
# some units of WebCore take several GB each: one job per 4 GB of memory
jobs=$(awk -v n="$(nproc)" '/^MemTotal/ { j = int($2 / 4000000); print (j < 1 ? 1 : j < n ? j : n) }' /proc/meminfo)
ninja -C build -j "$jobs"
cmake --install build >install.log
ldconfig
