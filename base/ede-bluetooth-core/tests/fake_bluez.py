#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
"""A fake BlueZ on the bus named in DBUS_SYSTEM_BUS_ADDRESS.

One adapter and, once a search starts, three new devices that pair in three ways: a phone
(confirm a passkey), a keyboard (type the passkey shown) and an old speaker (type the PIN
0000). A headset is already paired. The agent is called as BlueZ calls it.
"""

import os
import sys

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

BLUEZ = 'org.bluez'
ADAPTER, DEVICE, BATTERY = 'org.bluez.Adapter1', 'org.bluez.Device1', 'org.bluez.Battery1'
AGENT_MANAGER = 'org.bluez.AgentManager1'
PROPERTIES = 'org.freedesktop.DBus.Properties'
MANAGER = 'org.freedesktop.DBus.ObjectManager'
HCI = '/org/bluez/hci0'


class Error(dbus.DBusException):
    def __init__(self, name, message):
        super().__init__(message, name='org.bluez.Error.' + name)


class Thing(dbus.service.Object):
    """an object with properties per interface"""

    def __init__(self, world, path, interfaces):
        super().__init__(world.conn, path)
        self.world = world
        self.path = path
        self.interfaces = interfaces

    def change(self, interface, **values):
        self.interfaces[interface].update(values)
        self.PropertiesChanged(interface, values, [])

    @dbus.service.signal(PROPERTIES, signature='sa{sv}as')
    def PropertiesChanged(self, interface, changed, invalidated):
        pass

    @dbus.service.method(PROPERTIES, in_signature='ssv')
    def Set(self, interface, name, value):
        self.world.log('Set %s %s %d' % (self.path.rsplit('/', 1)[1], name, value))
        self.change(str(interface), **{str(name): value})


class Adapter(Thing):
    @dbus.service.method(ADAPTER)
    def StartDiscovery(self):
        if not self.interfaces[ADAPTER]['Powered']:
            raise Error('NotReady', 'Resource Not Ready')
        self.change(ADAPTER, Discovering=dbus.Boolean(True))
        GLib.timeout_add(100, self.world.discover)

    @dbus.service.method(ADAPTER)
    def StopDiscovery(self):
        self.change(ADAPTER, Discovering=dbus.Boolean(False))

    @dbus.service.method(ADAPTER, in_signature='o')
    def RemoveDevice(self, path):
        self.world.log('RemoveDevice ' + path.rsplit('/', 1)[1])
        self.world.remove(str(path))


class Device(Thing):
    def __init__(self, world, path, interfaces, way):
        super().__init__(world, path, interfaces)
        self.way = way
        self.waiting = None

    @dbus.service.method(DEVICE, async_callbacks=('ok', 'fail'))
    def Pair(self, ok, fail):
        self.world.log('Pair ' + self.path.rsplit('/', 1)[1])
        self.waiting = (ok, fail)
        agent = self.world.agent()
        if agent is None:
            fail(Error('AuthenticationFailed', 'No agent'))
            return

        def paired(*_):
            if self.waiting:
                self.waiting = None
                self.change(DEVICE, Paired=dbus.Boolean(True))
                ok()

        def refused(error):
            self.world.log('refused ' + error.get_dbus_name())
            if self.waiting:
                self.waiting = None
                fail(Error('AuthenticationRejected', 'Authentication Rejected'))

        path = dbus.ObjectPath(self.path)
        if self.way == 'confirm':
            agent.RequestConfirmation(path, dbus.UInt32(4321), reply_handler=paired,
                                      error_handler=refused, timeout=120)
        elif self.way == 'display':
            agent.DisplayPasskey(path, dbus.UInt32(123456), dbus.UInt16(0),
                                 reply_handler=lambda: None, error_handler=refused)

            def typed():
                agent.Cancel(reply_handler=lambda: None, error_handler=refused)
                paired()
                return False
            GLib.timeout_add(int(os.environ.get('FAKE_TYPING_MS', '500')), typed)
        else:
            def pin(value):
                self.world.log('pin ' + value)
                if value == '0000':
                    paired()
                elif self.waiting:
                    self.waiting = None
                    fail(Error('AuthenticationFailed', 'Authentication Failed'))
            agent.RequestPinCode(path, reply_handler=pin, error_handler=refused, timeout=120)

    @dbus.service.method(DEVICE)
    def CancelPairing(self):
        self.world.log('CancelPairing ' + self.path.rsplit('/', 1)[1])
        if self.waiting:
            fail = self.waiting[1]
            self.waiting = None
            fail(Error('AuthenticationCanceled', 'Authentication Canceled'))

    @dbus.service.method(DEVICE)
    def Connect(self):
        self.world.log('Connect ' + self.path.rsplit('/', 1)[1])
        self.change(DEVICE, Connected=dbus.Boolean(True))

    @dbus.service.method(DEVICE)
    def Disconnect(self):
        self.world.log('Disconnect ' + self.path.rsplit('/', 1)[1])
        self.change(DEVICE, Connected=dbus.Boolean(False))


class Root(dbus.service.Object):
    def __init__(self, conn):
        super().__init__(conn, '/')
        self.conn = conn
        self.objects = {}
        self.owner = None  # (bus name, path) of the registered agent

    def log(self, line):
        print(line, flush=True)

    @dbus.service.method(MANAGER, out_signature='a{oa{sa{sv}}}')
    def GetManagedObjects(self):
        return dbus.Dictionary({dbus.ObjectPath(p): o.interfaces for p, o in self.objects.items()},
                               signature='oa{sa{sv}}')

    @dbus.service.signal(MANAGER, signature='oa{sa{sv}}')
    def InterfacesAdded(self, path, interfaces):
        pass

    @dbus.service.signal(MANAGER, signature='oas')
    def InterfacesRemoved(self, path, interfaces):
        pass

    def add(self, thing):
        self.objects[thing.path] = thing
        self.InterfacesAdded(dbus.ObjectPath(thing.path), thing.interfaces)

    def remove(self, path):
        thing = self.objects.pop(path)
        self.InterfacesRemoved(dbus.ObjectPath(path), list(thing.interfaces))
        thing.remove_from_connection()

    def device(self, address, name, icon, way='pin', paired=False, rssi=None, battery=None):
        path = HCI + '/dev_' + address.replace(':', '_')
        if path in self.objects:
            return
        properties = {'Adapter': dbus.ObjectPath(HCI), 'Address': address,
                      'Alias': name or address.replace(':', '-'), 'Paired': dbus.Boolean(paired),
                      'Trusted': dbus.Boolean(paired), 'Connected': dbus.Boolean(False),
                      'Blocked': dbus.Boolean(False)}
        if name:
            properties['Name'] = name
        if icon:
            properties['Icon'] = icon
        if rssi is not None:
            properties['RSSI'] = dbus.Int16(rssi)
        interfaces = {DEVICE: dbus.Dictionary(properties, signature='sv')}
        if battery is not None:
            interfaces[BATTERY] = dbus.Dictionary({'Percentage': dbus.Byte(battery)}, signature='sv')
        self.add(Device(self, path, interfaces, way))

    def discover(self):
        self.device('AA:00:00:00:00:01', 'Phone', 'phone', 'confirm', rssi=-40)
        self.device('AA:00:00:00:00:02', 'Keyboard', 'input-keyboard', 'display', rssi=-55)
        self.device('AA:00:00:00:00:03', 'Old speaker', 'audio-card', 'pin', rssi=-70)
        self.device('AA:00:00:00:00:04', '', '', rssi=-90)
        return False

    def agent(self):
        if self.owner is None:
            return None
        name, path = self.owner
        return dbus.Interface(self.conn.get_object(name, path, introspect=False), 'org.bluez.Agent1')


class AgentManager(dbus.service.Object):
    def __init__(self, world):
        super().__init__(world.conn, '/org/bluez')
        self.world = world

    @dbus.service.method(AGENT_MANAGER, in_signature='os', sender_keyword='sender')
    def RegisterAgent(self, path, capability, sender=None):
        self.world.log('RegisterAgent ' + capability)
        self.world.owner = (sender, str(path))

    @dbus.service.method(AGENT_MANAGER, in_signature='o')
    def RequestDefaultAgent(self, path):
        self.world.log('RequestDefaultAgent')


def main():
    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    conn = dbus.bus.BusConnection(os.environ['DBUS_SYSTEM_BUS_ADDRESS'])
    root = Root(conn)
    AgentManager(root)
    root.add(Adapter(root, HCI, {ADAPTER: dbus.Dictionary({
        'Address': '00:11:22:33:44:55', 'Alias': 'ede-test', 'Powered': dbus.Boolean(True),
        'Discoverable': dbus.Boolean(False), 'Discovering': dbus.Boolean(False)}, signature='sv')}))
    root.device('BB:00:00:00:00:01', 'Headset', 'audio-headset', paired=True, battery=80)
    name = dbus.service.BusName(BLUEZ, conn)  # noqa: F841, kept while the loop runs
    root.log('ready')
    GLib.MainLoop().run()


if __name__ == '__main__':
    sys.exit(main())
