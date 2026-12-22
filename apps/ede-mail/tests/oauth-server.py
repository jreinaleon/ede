# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# A stand-in for an OAuth provider: the token address and the one dovecot asks about a token.
# usage: oauth-server.py PORT FILE (FILE gets what the token address receives)
import json
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse


class Handler(BaseHTTPRequestHandler):
    def answer(self, status, data):
        body = json.dumps(data).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        text = self.rfile.read(int(self.headers["Content-Length"])).decode()
        with open(sys.argv[2], "a") as out:
            out.write(text + "\n")
        form = {k: v[0] for k, v in parse_qs(text).items()}
        if form.get("grant_type") == "authorization_code" and form.get("code") == "the code":
            self.answer(200, {"access_token": "good-access", "refresh_token": "good-refresh", "expires_in": 3600})
        elif form.get("grant_type") == "refresh_token" and form.get("refresh_token") == "good-refresh":
            self.answer(200, {"access_token": "good-access", "expires_in": 3600})
        else:
            self.answer(400, {"error": "invalid_grant", "error_description": "no such grant"})

    def do_GET(self):
        token = parse_qs(urlparse(self.path).query).get("access_token", [""])[0]
        if token == "good-access":
            self.answer(200, {"active": True, "email": "ana"})
        else:
            self.answer(401, {"error": "invalid_token"})

    def log_message(self, *args):
        pass


ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Handler).serve_forever()
