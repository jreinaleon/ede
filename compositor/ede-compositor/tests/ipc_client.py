# SPDX-License-Identifier: GPL-2.0-or-later
# Test helper: talks to the compositor's IPC socket. Run with python3 -I.
#   ipc_client.py SOCKET check      send a set of good and bad lines and check each reply
#   ipc_client.py SOCKET apply      act as an applier: send some configuration, then `ready`
import os
import socket
import stat
import sys
import time

path, mode = sys.argv[1], sys.argv[2]
sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
sock.settimeout(5)
sock.connect(path)
pending = b""


def ask(line, raw=False):
    global pending
    sock.sendall(line if raw else line.encode() + b"\n")
    while b"\n" not in pending:
        data = sock.recv(4096)
        if not data:
            raise SystemExit("connection closed after: %r" % line[:60])
        pending += data
    reply, pending = pending.split(b"\n", 1)
    return reply.decode()


def expect(line, want_prefix):
    reply = ask(line)
    if not reply.startswith(want_prefix):
        raise SystemExit("FAIL: %r -> %r (wanted %r)" % (line[:60], reply, want_prefix))


if mode == "send":
    # send the lines of the command line, each must be answered ok
    for line in sys.argv[3:]:
        expect(line, "ok")
    sys.exit(0)

if mode == "add":
    reply = ask("output-add")
    if not reply.startswith("ok "):
        raise SystemExit("FAIL: output-add -> %r" % reply)
    print(reply[3:])
    sys.exit(0)

if mode == "cycle":
    # outputs come and go (needs --test-protocols on the headless backend)
    for n in range(int(sys.argv[3])):
        reply = ask("output-add")
        if not reply.startswith("ok "):
            raise SystemExit("FAIL: output-add -> %r (cycle %d)" % (reply, n))
        name = reply[3:]
        if n % 3 == 0:
            time.sleep(0.02)  # sometimes let the clients react before the output goes
        expect("output-remove " + name, "ok")
    expect("output-remove NOT-THERE", "error no such output")
    expect("set keyboard.layout us", "ok")  # still alive and answering
    sys.exit(0)

if mode == "apply":
    expect("set keyboard.layout es", "ok")
    expect("set keyboard.repeat_rate 30", "ok")
    expect("bind Ctrl+Alt+F1 switch-vt 1", "ok")
    expect("bind Alt+Button1 move-window", "ok")
    expect("ready", "ok")
    sys.exit(0)

# the socket is private to the user
mode_bits = stat.S_IMODE(os.stat(path).st_mode)
if mode_bits != 0o600:
    raise SystemExit("FAIL: socket mode is %o" % mode_bits)

expect("set keyboard.layout es", "ok")
expect("set keyboard.layout   us  ", "ok")
expect("set keyboard.repeat_rate 40", "ok")
expect("set keyboard.repeat_rate 9999", "error")
expect("set keyboard.repeat_rate abc", "error")
expect("set keyboard.layout zz_not_a_layout", "error")      # does not compile: the old keymap stays
expect("set keyboard.layout us", "ok")
expect("set keyboard.nothing 1", "error unknown key")
expect("set keyboard.layout us; rm -rf /", "error bad value")
expect("bind Super+T exec foot --title \"a b\"", "ok")
expect("bind Super+T exec foot", "ok")                       # replaces
expect("bind Super+T exec \"unclosed", "error")
expect("bind Super+T exec", "error")
expect("bind Ctrl+Alt+F1 switch-vt 13", "error")
expect("bind Ctrl+Alt+F1 switch-vt 1", "ok")
expect("bind Ctrl+Alt+NoSuchKey exit", "error")
expect("bind Ctrl+Ctrl+F1 exit", "error")                    # repeated modifier
expect("bind Hyper+F1 exit", "error")
expect("bind Alt+Button1 exit", "error")                     # key action on a button
expect("bind Super+F1 move-window", "error")                 # mouse action on a key
expect("bind Alt+Button1 move-window", "ok")
expect("bind Alt+Button3 resize-window", "ok")
expect("bind Alt+Button3 explode", "error unknown action")
expect("unbind Super+T", "ok")
expect("unbind Super+T", "ok")                               # not bound any more: still fine
# pointer, touchpad and cursor settings (no device here: only what the parser and the ranges say)
expect("set pointer.natural_scroll 1", "ok")
expect("set pointer.natural_scroll 2", "error")
expect("set pointer.accel_speed -0.5", "ok")
expect("set pointer.accel_speed 1.5", "error")
expect("set pointer.accel_speed nan", "error")
expect("set pointer.accel_profile flat", "ok")
expect("set pointer.accel_profile fast", "error")
expect("set pointer.tap 1", "error unknown key")            # touchpads only
expect("set touchpad.tap 1", "ok")
expect("set touchpad.disable_while_typing 0", "ok")
expect("set touchpad.left_handed 1", "ok")
expect("set cursor.size 32", "ok")
expect("set cursor.size 4", "error")
expect("set cursor.size 400", "error")
expect("set cursor.theme ../../etc", "error bad value")
expect("set cursor.theme", "ok")                             # empty: the default theme
expect("set cursor.theme ", "ok")
expect("set cursor.size 24", "ok")
expect("frobnicate", "error unknown command")
expect("", "error empty command")
expect("set a\tb", "error control character")
expect("x" * 2000, "error line too long")                    # dropped whole...
expect("set keyboard.layout us", "ok")                       # ...and the next line is fine
# two lines in one write: two replies, in order
sock.sendall(b"set keyboard.layout us\nbind Alt+Button1 move-window\n")
for _ in range(2):
    while b"\n" not in pending:
        pending += sock.recv(4096)
    reply, pending = pending.split(b"\n", 1)
    if reply != b"ok":
        raise SystemExit("FAIL: pipelined lines -> %r" % reply)
expect("ready", "ok")
expect("ready", "ok")                                        # twice is harmless

# a bind table that fills up is refused, not overrun (MAX_BINDINGS is 128)
mods = ["Ctrl", "Alt", "Shift", "Super"]
refused = 0
for n in range(1, 16):
    prefix = "+".join(m for i, m in enumerate(mods) if n & (1 << i))
    for f in range(1, 36):
        reply = ask("bind %s+F%d exec true" % (prefix, f))
        if reply == "error too many bindings":
            refused += 1
        elif reply != "ok":
            raise SystemExit("FAIL: %s+F%d -> %r" % (prefix, f, reply))
if refused == 0:
    raise SystemExit("FAIL: the table never filled up")
expect("unbind Shift+F1", "ok")
expect("exit", "ok")
