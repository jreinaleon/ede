# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# A minimal SMTP server for the tests: accepts any user and writes what it gets to a file.
# usage: smtp-sink.py PORT FILE
import socketserver
import sys


class Handler(socketserver.StreamRequestHandler):
    def reply(self, text):
        self.wfile.write(text.encode() + b"\r\n")

    def handle(self):
        self.reply("220 sink")
        with open(sys.argv[2], "ab") as out:
            while True:
                line = self.rfile.readline()
                if not line:
                    return
                out.write(line)
                word = line[:4].upper()
                if word == b"EHLO":
                    self.reply("250-sink")
                    self.reply("250 AUTH PLAIN XOAUTH2")
                elif word == b"AUTH":
                    if len(line.split()) < 3:  # no initial response: ask for it
                        self.reply("334 ")
                        out.write(self.rfile.readline())
                    self.reply("235 ok")
                elif word == b"DATA":
                    self.reply("354 go on")
                    while True:
                        data = self.rfile.readline()
                        out.write(data)
                        if data in (b".\r\n", b""):
                            break
                    self.reply("250 ok")
                elif word == b"QUIT":
                    self.reply("221 bye")
                    return
                else:
                    self.reply("250 ok")


socketserver.TCPServer.allow_reuse_address = True
with socketserver.ThreadingTCPServer(("127.0.0.1", int(sys.argv[1])), Handler) as server:
    server.serve_forever()
