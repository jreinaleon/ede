# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Sourced: a private dovecot and SMTP sink in $D, for the user "ana". Sets IMAP_PORT,
# IMAPS_PORT, SMTP_PORT and SSL_CERT_FILE; stop_servers ends them. Returns 77 if it cannot.
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
dovecot=$(command -v dovecot || echo /usr/sbin/dovecot)
[ -x "$dovecot" ] && command -v openssl >/dev/null && command -v python3 >/dev/null || return 77
D=$(mktemp -d /tmp/ede-imap.XXXXXX)
chmod 755 "$D"
base=$((20000 + $$ % 20000))
IMAP_PORT=$base IMAPS_PORT=$((base + 1)) SMTP_PORT=$((base + 2)) OAUTH_PORT=$((base + 3))
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=localhost \
  -addext "subjectAltName=DNS:localhost,IP:127.0.0.1" -keyout "$D/key.pem" -out "$D/cert.pem" 2>/dev/null || return 1
export SSL_CERT_FILE=$D/cert.pem
if [ "$(id -u)" = 0 ]; then
  user=dovecot internal=dovecot login=dovenull uid=nobody gid=nogroup
else
  user=$(id -un) internal=$user login=$user uid=$(id -u) gid=$(id -g)
fi
printf 'ana:{PLAIN}p"a ss\\w\303\266rd\n' >"$D/passwd"
mkdir -p "$D/home/ana" "$D/run" "$D/state"
[ "$(id -u)" = 0 ] && chown -R "$uid:$gid" "$D/home"
cat >"$D/dovecot.conf" <<CONF
base_dir = $D/run
state_dir = $D/state
log_path = $D/dovecot.log
protocols = imap
listen = 127.0.0.1
ssl = yes
ssl_cert = <$D/cert.pem
ssl_key = <$D/key.pem
disable_plaintext_auth = no
auth_mechanisms = plain login xoauth2
default_internal_user = $internal
default_internal_group = $(id -gn $internal)
default_login_user = $login
passdb {
  driver = passwd-file
  args = $D/passwd
  mechanisms = plain login
}
passdb {
  driver = oauth2
  mechanisms = xoauth2
  args = $D/oauth2.conf
}
userdb {
  driver = static
  args = uid=$uid gid=$gid home=$D/home/%u
}
mail_location = maildir:~/Maildir
namespace inbox {
  inbox = yes
  mailbox Sent {
    auto = create
    special_use = \Sent
  }
  mailbox Trash {
    auto = create
    special_use = \Trash
  }
}
service anvil {
  chroot =
}
service imap-login {
  chroot =
  inet_listener imap {
    port = $IMAP_PORT
  }
  inet_listener imaps {
    port = $IMAPS_PORT
  }
}
CONF
cat >"$D/oauth2.conf" <<CONF
introspection_url = http://127.0.0.1:$OAUTH_PORT/introspect?access_token=
introspection_mode = get
username_attribute = email
CONF
python3 -I "$here/oauth-server.py" "$OAUTH_PORT" "$D/oauth.log" &
oauth=$!
"$dovecot" -c "$D/dovecot.conf" || { cat "$D/dovecot.log"; return 77; }
python3 -I "$here/smtp-sink.py" "$SMTP_PORT" "$D/smtp.log" &
sink=$!
stop_servers() {
  kill "$sink" "$oauth" 2>/dev/null
  kill "$(cat "$D/run/master.pid" 2>/dev/null)" 2>/dev/null
  wait "$sink" 2>/dev/null
}
for i in $(seq 50); do
  (exec 3<>"/dev/tcp/127.0.0.1/$IMAP_PORT") 2>/dev/null && (exec 3<>"/dev/tcp/127.0.0.1/$SMTP_PORT") 2>/dev/null && return 0
  sleep 0.1
done
return 1
