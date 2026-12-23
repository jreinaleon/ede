#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
"""Runs ede-removable-media against a fake udisks2 and a fake notification server.

usage: test.py PATH/TO/ede-removable-media

Both buses of the program are one private bus. The fake keeps the objects of udisks2 in a
dictionary, records the calls it gets and can be told to plug and unplug devices.
"""

import os
import subprocess
import sys
import tempfile
import time

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

UD = 'org.freedesktop.UDisks2'
ROOT = '/org/freedesktop/UDisks2'
B = ROOT + '/block_devices/'
D = ROOT + '/drives/'
BLOCK, FS, ENC, DRIVE = (UD + '.' + n for n in ('Block', 'Filesystem', 'Encrypted', 'Drive'))


def path_bytes(text):
    return dbus.ByteArray(text.encode() + b'\0')


def block(drive, label='', system=False, ignore=False, backing='/'):
    return {'Drive': dbus.ObjectPath(drive), 'IdLabel': label, 'HintSystem': system, 'HintIgnore': ignore,
            'HintAuto': True, 'CryptoBackingDevice': dbus.ObjectPath(backing), 'Size': dbus.UInt64(16000000000),
            'PreferredDevice': path_bytes('/dev/fake')}


def filesystem(*points):
    return {'MountPoints': dbus.Array([path_bytes(p) for p in points], signature='ay')}


def drive(bus='usb', ejectable=False, power_off=True, removable=True, optical=False):
    return {'ConnectionBus': bus, 'Ejectable': ejectable, 'CanPowerOff': power_off, 'Removable': removable,
            'MediaRemovable': False, 'Optical': optical, 'Vendor': 'Acme', 'Model': 'Stick'}


objects = {}
calls = []
notes = []
fail = {}  # method -> error message


class Object(dbus.service.Object):
    def __init__(self, conn, path):
        super().__init__(conn, path)
        self.path = path

    def call(self, method, options=None):
        calls.append((method, self.path.rsplit('/', 1)[1], dict(options or {})))
        if method in fail:
            raise dbus.DBusException(fail[method], name=UD + '.Error.Failed')

    @dbus.service.method(FS, in_signature='a{sv}', out_signature='s')
    def Mount(self, options):
        self.call('Mount', options)
        where = '/media/user/' + self.path.rsplit('/', 1)[1]
        objects[self.path][FS] = filesystem(where)
        return where

    @dbus.service.method(FS, in_signature='a{sv}')
    def Unmount(self, options):
        self.call('Unmount')
        objects[self.path][FS] = filesystem()

    @dbus.service.method(ENC, in_signature='sa{sv}', out_signature='o')
    def Unlock(self, passphrase, options):
        self.call('Unlock', {'passphrase': str(passphrase)})
        cleartext = B + 'dm1'
        world.add(cleartext, {BLOCK: block('/', 'UNLOCKED', backing=self.path), FS: filesystem()})
        return dbus.ObjectPath(cleartext)

    @dbus.service.method(ENC, in_signature='a{sv}')
    def Lock(self, options):
        self.call('Lock')
        for path in [p for p, i in objects.items() if i.get(BLOCK, {}).get('CryptoBackingDevice') == self.path]:
            world.remove(path)

    @dbus.service.method(DRIVE, in_signature='a{sv}')
    def Eject(self, options):
        self.call('Eject')

    @dbus.service.method(DRIVE, in_signature='a{sv}')
    def PowerOff(self, options):
        self.call('PowerOff')


class World(dbus.service.Object):
    def __init__(self, conn):
        super().__init__(conn, ROOT)
        self.conn = conn
        self.exported = {}

    @dbus.service.method('org.freedesktop.DBus.ObjectManager', out_signature='a{oa{sa{sv}}}')
    def GetManagedObjects(self):
        return dbus.Dictionary({dbus.ObjectPath(p): i for p, i in objects.items()}, signature='oa{sa{sv}}')

    @dbus.service.signal('org.freedesktop.DBus.ObjectManager', signature='o')
    def InterfacesAdded(self, path):
        pass

    @dbus.service.signal('org.freedesktop.DBus.ObjectManager', signature='o')
    def InterfacesRemoved(self, path):
        pass

    def add(self, path, interfaces):
        objects[path] = interfaces
        if path not in self.exported:
            self.exported[path] = Object(self.conn, path)
        self.InterfacesAdded(path)

    def remove(self, path):
        del objects[path]
        self.InterfacesRemoved(path)


class Notifications(dbus.service.Object):
    @dbus.service.method('org.freedesktop.Notifications', in_signature='susssasa{sv}i', out_signature='u')
    def Notify(self, app, replaces, icon, summary, body, actions, hints, timeout):
        notes.append((str(summary), str(body)))
        return len(notes)


def wait(seconds=1.5):
    context = GLib.MainContext.default()
    end = time.time() + seconds
    while time.time() < end:
        context.iteration(False)
        time.sleep(0.01)


def run(program, *args):
    """runs one action while the fake keeps answering; returns the exit code"""
    del calls[:]
    del notes[:]
    process = subprocess.Popen([program, *args])
    end = time.time() + 30
    while process.poll() is None:
        assert time.time() < end, 'the program hangs: %s' % (args,)
        wait(0.05)
    wait(0.2)
    return process.returncode


def done():
    return [(m, p) for m, p, _ in calls]


world = None


def main():
    global world
    program = sys.argv[1]
    tmp = tempfile.mkdtemp()
    daemon = subprocess.Popen(['dbus-daemon', '--session', '--print-address', '--nofork'],
                              stdout=subprocess.PIPE, text=True)
    watcher = None
    try:
        address = daemon.stdout.readline().strip()
        os.environ.update(DBUS_SESSION_BUS_ADDRESS=address, DBUS_SYSTEM_BUS_ADDRESS=address,
                          HOME=tmp, XDG_CONFIG_HOME=tmp, LC_ALL='C', PATH=tmp + ':' + os.environ['PATH'])
        opened = os.path.join(tmp, 'opened')
        with open(os.path.join(tmp, 'ede-launch'), 'w') as f:
            f.write('#!/bin/sh\nprintf "%%s\\n" "$1" >> "%s"\n' % opened)
        os.chmod(os.path.join(tmp, 'ede-launch'), 0o755)

        dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
        conn = dbus.bus.BusConnection(address)
        names = [dbus.service.BusName(n, conn) for n in (UD, 'org.freedesktop.Notifications')]
        world = World(conn)
        Notifications(conn, '/org/freedesktop/Notifications')

        # a system disk, a USB stick with two partitions (one hidden) and an encrypted USB disk
        world.add(D + 'sata', {DRIVE: drive(bus='', removable=False, power_off=False)})
        world.add(B + 'sda1', {BLOCK: block(D + 'sata', 'root', system=True), FS: filesystem('/')})
        world.add(D + 'stick', {DRIVE: drive()})
        world.add(B + 'sdb1', {BLOCK: block(D + 'stick', 'PHOTOS'), FS: filesystem()})
        world.add(B + 'sdb2', {BLOCK: block(D + 'stick', 'EFI', ignore=True), FS: filesystem('/boot/x')})

        assert run(program, '--mount', B + 'sdb1') == 0
        assert done() == [('Mount', 'sdb1')], calls
        assert 'auth.no_user_interaction' not in calls[0][2]

        assert run(program, '--open', B + 'sdb1') == 0
        assert done() == [], calls
        wait(0.5)
        assert open(opened).read() == '/media/user/sdb1\n'

        assert run(program, '--unmount', B + 'sdb1') == 0
        assert done() == [('Unmount', 'sdb1')], calls

        for refused in (B + 'sda1', B + 'sdb2', B + 'nothing'):
            assert run(program, '--eject', refused) == 1
            assert done() == [], calls

        fail['Unmount'] = 'target is busy'
        assert run(program, '--eject', B + 'sdb1') == 1
        assert 'PowerOff' not in [m for m, _ in done()], calls
        assert notes[0] == ('PHOTOS', 'Unable to eject PHOTOS\ntarget is busy'), notes
        del fail['Unmount']

        assert run(program, '--eject', B + 'sdb1') == 0
        assert done() == [('Unmount', 'sdb2'), ('PowerOff', 'stick')], calls
        assert notes == [('PHOTOS', 'It is now safe to remove it.')], notes

        # a card reader refuses to power off after ejecting: still ejected
        world.add(D + 'card', {DRIVE: drive(bus='sdio', ejectable=True)})
        world.add(B + 'mmc1', {BLOCK: block(D + 'card'), FS: filesystem()})
        fail['PowerOff'] = 'not supported'
        assert run(program, '--eject', B + 'mmc1') == 0
        assert done() == [('Eject', 'card'), ('PowerOff', 'card')], calls
        assert notes[0][0] == 'Acme Stick', notes
        del fail['PowerOff']

        # in the background: what is there at the start is left alone
        del calls[:]
        del notes[:]
        watcher = subprocess.Popen([program])
        wait()
        assert watcher.poll() is None
        assert calls == [] and notes == [], (calls, notes)

        world.add(B + 'sdc1', {BLOCK: block(D + 'stick', 'NEW'), FS: filesystem()})
        wait()
        assert done() == [('Mount', 'sdc1')], calls
        assert calls[0][2] == {'auth.no_user_interaction': True}, calls
        assert notes == [('NEW', 'Mounted at /media/user/sdc1')], notes

        del calls[:]
        del notes[:]
        world.add(B + 'sde1', {BLOCK: block(D + 'sata', 'DATA', system=True), FS: filesystem()})
        wait()
        assert calls == [] and notes == [], (calls, notes)

        world.add(D + 'vault', {DRIVE: drive()})
        world.add(B + 'sdd1', {BLOCK: block(D + 'vault', 'VAULT'), ENC: {}})
        wait()
        assert calls == [] and notes == [('VAULT', 'Encrypted device. Unlock it from the panel.')], notes

        # unlocked, then ejected: locking it again is not a new device
        del notes[:]
        world.add(B + 'dm0', {BLOCK: block('/', 'SECRET', backing=B + 'sdd1'), FS: filesystem('/media/user/dm0')})
        wait()
        assert calls == [] and notes == [], (calls, notes)
        assert run(program, '--eject', B + 'dm0') == 0
        assert done() == [('Unmount', 'dm0'), ('Lock', 'sdd1'), ('PowerOff', 'vault')], calls
        wait()
        assert notes == [('SECRET', 'It is now safe to remove it.')], notes

        # a second copy in the background gives up
        assert run(program) == 1

        print('udisks test: OK')
    finally:
        if watcher:
            watcher.kill()
        daemon.kill()


if __name__ == '__main__':
    main()
