#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later

"""A fake PackageKit and notification server on a private bus, for test_packagekit and for
`ede-updates --watch`. Usage: test.py TEST_PROGRAM EDE_UPDATES"""

import os
import subprocess
import sys
import tempfile

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

PK = 'org.freedesktop.PackageKit'
TR = PK + '.Transaction'
NOTIFY = 'org.freedesktop.Notifications'

log = []
notifications = []


class Transaction(dbus.service.Object):
    def __init__(self, bus, path):
        super().__init__(bus, path)
        self.timer = None

    @dbus.service.signal(TR, signature='uss')
    def Package(self, info, ident, summary):
        pass

    @dbus.service.signal(TR, signature='us')
    def ErrorCode(self, code, details):
        pass

    @dbus.service.signal(TR, signature='us')
    def RequireRestart(self, kind, ident):
        pass

    @dbus.service.signal(TR, signature='uu')
    def Finished(self, exit_code, runtime):
        pass

    @dbus.service.signal(dbus.PROPERTIES_IFACE, signature='sa{sv}as')
    def PropertiesChanged(self, iface, changed, gone):
        pass

    def later(self, packages=(), exit_code=1, error=None, restart=None):
        def run():
            self.PropertiesChanged(TR, {'Percentage': dbus.UInt32(50), 'Status': dbus.UInt32(8)}, [])
            for info, ident, summary in packages:
                self.Package(info, ident, summary)
            if error:
                self.ErrorCode(1, error)
            if restart:
                self.RequireRestart(restart, 'linux;2;amd64;sid')
            self.Finished(exit_code, 10)
            return False
        GLib.timeout_add(20, run)

    @dbus.service.method(TR, in_signature='as')
    def SetHints(self, hints):
        log.append('hints ' + ' '.join(hints))

    @dbus.service.method(TR, in_signature='b')
    def RefreshCache(self, force):
        log.append('refresh %d' % force)
        self.later()

    @dbus.service.method(TR, in_signature='t')
    def GetUpdates(self, filters):
        log.append('updates')
        # 8: security, 5: normal, 9: held back; the high half is the severity of PackageKit 1.3
        self.later([(8, 'bash;5.3;amd64;sid', 'shell'), ((5 << 16) | 5, 'foot;1.2;amd64;sid', 'terminal'),
                    (9, 'held;1;all;sid', 'held')])

    @dbus.service.method(TR, in_signature='tas')
    def SearchNames(self, filters, values):
        log.append('search %d %s' % (filters, ' '.join(values)))
        self.later([(1, 'vim;9;amd64;installed', 'editor'), (2, 'vim-tiny;9;amd64;sid', 'small editor')])

    @dbus.service.method(TR, in_signature='tas')
    def InstallPackages(self, flags, ids):
        log.append('install %d %s' % (flags, ' '.join(ids)))
        if ids[0].startswith('bad'):
            self.later(exit_code=2, error='dependencies cannot be satisfied')
        elif ids[0].startswith('unsigned'):
            self.later(exit_code=8)
        elif ids[0].startswith('linux'):
            self.later([(12, str(ids[0]), 'kernel')], restart=4)
        else:
            self.later([(12, str(ids[0]), 'thing')])

    @dbus.service.method(TR, in_signature='tasbb')
    def RemovePackages(self, flags, ids, allow_deps, autoremove):
        log.append('remove %d %s %d %d' % (flags, ' '.join(ids), allow_deps, autoremove))
        self.later([(13, str(ids[0]), 'asked'), (13, 'needs-it;1;all;installed', 'depends on it')])

    @dbus.service.method(TR, in_signature='tas')
    def UpdatePackages(self, flags, ids):
        def cancelled():
            self.Finished(3, 10)
            return False
        self.on_cancel = cancelled
        self.PropertiesChanged(TR, {'Percentage': dbus.UInt32(101), 'Status': dbus.UInt32(10)}, [])

    @dbus.service.method(TR)
    def Cancel(self):
        log.append('cancel')
        GLib.timeout_add(10, self.on_cancel)


class Daemon(dbus.service.Object):
    def __init__(self, bus):
        super().__init__(bus, '/org/freedesktop/PackageKit')
        self.bus = bus
        self.count = 0
        self.transactions = []

    @dbus.service.method(PK, out_signature='o')
    def CreateTransaction(self):
        self.count += 1
        path = '/%d_fake' % self.count
        self.transactions.append(Transaction(self.bus, path))
        return dbus.ObjectPath(path)

    @dbus.service.method(dbus.PROPERTIES_IFACE, in_signature='ss', out_signature='v')
    def Get(self, iface, name):
        return dbus.UInt32(2)


class Notifications(dbus.service.Object):
    @dbus.service.method(NOTIFY, in_signature='susssasa{sv}i', out_signature='u')
    def Notify(self, app, replaces, icon, summary, body, actions, hints, timeout):
        notifications.append((str(summary), str(body)))
        return 1


def run(argv, seconds=30, env=None):
    """runs a program while serving the fakes; returns its output (None: killed at the end)"""
    out = tempfile.TemporaryFile()
    proc = subprocess.Popen(argv, stdout=out, stderr=subprocess.STDOUT, env=env)
    loop = GLib.MainLoop()
    left = [seconds * 20]

    def check():
        left[0] -= 1
        if proc.poll() is not None or left[0] <= 0:
            loop.quit()
            return False
        return True
    GLib.timeout_add(50, check)
    loop.run()
    code = proc.poll()
    if code is None:
        proc.kill()
        proc.wait()
    out.seek(0)
    return code, out.read().decode()


def expect(what, ok, detail=''):
    print(('ok   ' if ok else 'FAIL ') + what)
    if not ok:
        print(detail, log, notifications)
        sys.exit(1)


def main():
    client, program = sys.argv[1], sys.argv[2]
    daemon = subprocess.Popen(['dbus-daemon', '--session', '--nofork', '--print-address'],
                              stdout=subprocess.PIPE, text=True)
    address = daemon.stdout.readline().strip()
    os.environ['DBUS_SYSTEM_BUS_ADDRESS'] = address
    os.environ['DBUS_SESSION_BUS_ADDRESS'] = address
    try:
        dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
        bus = dbus.bus.BusConnection(address)
        names = [dbus.service.BusName(PK, bus), dbus.service.BusName(NOTIFY, bus)]
        fake = Daemon(bus)
        Notifications(bus, '/org/freedesktop/Notifications')

        _, out = run([client, 'updates'])
        expect('updates', 'outcome 0' in out and "package 8 bash 5.3 amd64 'shell'" in out
               and 'package 5 foot' in out and 'progress 50 8' in out, out)
        expect('hints', 'hints background=false interactive=true locale=es_ES.UTF-8' in log, out)
        _, out = run([client, 'search', 'vim'])
        expect('search', 'package 1 vim ' in out and 'search %d vim' % (1 << 16 | 1 << 18) in log, out)
        _, out = run([client, 'refresh'])
        expect('refresh', 'outcome 0' in out and 'refresh 1' in log, out)
        _, out = run([client, 'install', 'bad;1;amd64;sid'])
        expect('failure', "outcome 1 error 'dependencies cannot be satisfied'" in out, out)
        _, out = run([client, 'install', 'unsigned;1;amd64;sid'])
        expect('untrusted', 'outcome 3' in out and 'install 2 unsigned;1;amd64;sid' in log, out)
        _, out = run([client, 'install', 'linux;2;amd64;sid'])
        expect('restart', "outcome 0 error '' restart 0 1" in out, out)
        _, out = run([client, 'simulate-remove', 'lib;1;amd64;installed'])
        expect('remove', 'remove 4 lib;1;amd64;installed 1 0' in log and 'needs-it' in out, out)
        _, out = run([client, 'cancel', 'a;1;amd64;sid'])
        expect('cancel', 'outcome 2' in out and 'cancel' in log and 'progress -1 10' in out, out)

        # --watch: a database of its own with no delay; it keeps running
        with tempfile.TemporaryDirectory() as home:
            env = dict(os.environ, HOME=home, XDG_CONFIG_HOME=home + '/config', LANG='C', LANGUAGE='C',
                       XDG_DATA_DIRS=home, EDE_UPDATES_DELAY='0')
            del log[:]
            code, out = run([program, '--watch'], seconds=4, env=env)
            expect('watch keeps running', code is None, out)
            expect('watch refreshes quietly', 'refresh 0' in log and
                   any(l.startswith('hints background=true interactive=false') for l in log), out)
            expect('watch notifies once', len(notifications) == 1 and notifications[0][0] == 'Updates available: 2'
                   and 'Security updates: 1' in notifications[0][1], out)

        # nothing on the bus: told as not available
        del names[:]
        bus.release_name(PK)
        _, out = run([client, 'updates'])
        expect('no PackageKit', 'outcome 4' in out, out)
    finally:
        daemon.kill()


main()
