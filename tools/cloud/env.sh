# EDE cloud test environment: source this in every shell (". tools/cloud/env.sh").
# Prefix and sources live under $EDE_CLOUD (default ~/ede-cloud); see docs/00-directrices.md.
export EDE_CLOUD="${EDE_CLOUD:-$HOME/ede-cloud}"
export P="$EDE_CLOUD/install"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/tmp/xdg}"
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
export PATH="$P/bin:$PATH"
export LD_LIBRARY_PATH="$P/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export XDG_DATA_DIRS="$P/share:/usr/local/share:/usr/share"
export XDG_CONFIG_DIRS="$P/etc/xdg:/etc/xdg"
export WAYLAND_DISPLAY=wayland-0
# a throwaway home: the programs write ~/.config and ~/Desktop there, not in the real one
export EDE_HOME="$EDE_CLOUD/home"
# FIFO read by vinput (tools/cloud/send.sh writes to it)
export VINPUT_FIFO="$EDE_CLOUD/vinput.fifo"
