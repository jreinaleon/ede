#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# usage: run-imap-test.sh TEST_PROGRAM
. "$(dirname "$0")/servers.sh" || exit $?
"$1" "$IMAP_PORT" "$IMAPS_PORT" "$SMTP_PORT"
rc=$?
[ $rc -eq 0 ] || tail -20 "$D/dovecot.log"
grep -q '^Subject: three' "$D/smtp.log" && grep -q '^RCPT TO:<c@example.org>' "$D/smtp.log" || { echo "SMTP: the message did not arrive"; rc=1; }
stop_servers
rm -rf "$D"
exit $rc
