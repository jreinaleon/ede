#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
"""Runs the client and the agent of ede-bluetooth-core against fake_bluez.py on a private bus.

usage: test.py PATH/TO/test_bluetooth
"""

import os
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
daemon = subprocess.Popen(['dbus-daemon', '--session', '--print-address', '--nofork'],
                          stdout=subprocess.PIPE, text=True)
fake = None
try:
    os.environ['DBUS_SYSTEM_BUS_ADDRESS'] = daemon.stdout.readline().strip()
    fake = subprocess.Popen([sys.executable, os.path.join(here, 'fake_bluez.py')],
                            stdout=subprocess.PIPE, text=True)
    assert fake.stdout.readline() == 'ready\n'
    code = subprocess.run([sys.argv[1], '--bus'], timeout=60).returncode
    fake.terminate()
    log = fake.communicate()[0]
    print(log)
    if code == 0:
        for line in ('RegisterAgent KeyboardDisplay', 'pin 0000', 'Set dev_AA_00_00_00_00_01 Trusted 1',
                     'refused org.bluez.Error.Rejected', 'RemoveDevice dev_BB_00_00_00_00_01'):
            assert line in log, line
    sys.exit(code)
finally:
    if fake and fake.poll() is None:
        fake.kill()
    daemon.kill()
