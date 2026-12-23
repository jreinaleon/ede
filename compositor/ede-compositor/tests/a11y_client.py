# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Test helper: a screen reader as far as org.freedesktop.a11y.Manager is concerned.
# Run with python3 -I; needs gi (Gio). Reads commands from stdin and prints what happens:
#   own | disown              take or drop org.gnome.Orca.KeyboardMonitor
#   grab | ungrab | watch | unwatch
#   grabs MOD[,MOD] SYM:STATE[,SYM:STATE]   ("-" for an empty list; hexadecimal keysyms)
#   pointer                   QueryPointer
#   quit
import sys

from gi.repository import Gio, GLib

NAME = "org.freedesktop.a11y.Manager"
PATH = "/org/freedesktop/a11y/Manager"
MONITOR = "org.freedesktop.a11y.KeyboardMonitor"
LOCATOR = "org.freedesktop.a11y.PointerLocator"

bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
loop = GLib.MainLoop()
owned = 0


def say(*words):
    print(*words, flush=True)


def on_signal(_bus, _sender, _path, _interface, signal, params):
    if signal == "KeyEvent":
        released, state, sym, unichar, code = params.unpack()
        say("key", int(released), state, "%x" % sym, unichar, code)
    else:
        say("moved")


def call(interface, method, params=None):
    try:
        reply = bus.call_sync(NAME, PATH, interface, method, params, None,
                              Gio.DBusCallFlags.NONE, 3000, None)
        say("ok", method, *(reply.unpack() if reply else ()))
    except GLib.Error as error:
        say("error", method, Gio.DBusError.get_remote_error(error))


def sync():
    bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus",
                  "GetId", None, None, Gio.DBusCallFlags.NONE, 3000, None)


def items(word):
    return [] if word == "-" else word.split(",")


def on_stdin(channel, _condition):
    global owned
    words = channel.readline().split()
    if not words or words[0] == "quit":
        loop.quit()
        return False
    command = words[0]
    if command == "own":
        owned = Gio.bus_own_name_on_connection(bus, "org.gnome.Orca.KeyboardMonitor",
                                               Gio.BusNameOwnerFlags.NONE,
                                               lambda *_: say("ok own"), None)
    elif command == "disown":
        Gio.bus_unown_name(owned)
        sync()
        say("ok disown")
    elif command in ("grab", "ungrab", "watch", "unwatch"):
        call(MONITOR, command.capitalize() + "Keyboard")
    elif command == "grabs":
        modifiers = [int(m, 16) for m in items(words[1])]
        strokes = [(int(s.split(":")[0], 16), int(s.split(":")[1])) for s in items(words[2])]
        call(MONITOR, "SetKeyGrabs", GLib.Variant("(aua(uu))", (modifiers, strokes)))
    elif command == "pointer":
        call(LOCATOR, "QueryPointer")
    return True


bus.signal_subscribe(None, None, None, PATH, None, Gio.DBusSignalFlags.NONE, on_signal)
GLib.io_add_watch(GLib.IOChannel.unix_new(sys.stdin.fileno()), GLib.PRIORITY_DEFAULT,
                  GLib.IOCondition.IN | GLib.IOCondition.HUP, on_stdin)
say("ready")
loop.run()
