# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# The pages web.sh opens in ede-web. Each request is printed, so that the test can see what
# the browser did. Every page is one big target, so that no click depends on the layout.
#   python3 -I web_server.py PORT [VIDEO.webm]
import http.server
import sys

BIG = "display:block;width:100vw;height:100vh;font-size:80px;border:0"
PAGES = {
    "/": f"""<title>Start</title><body style="margin:0">
<form action="/form"><input name="q" autofocus style="{BIG}"></form>
<script>fetch("/script?sum=" + (2 + 3))</script>""",
    "/form": f"""<title>Form</title><body style="margin:0"><a href="/next" style="{BIG}">next</a>
<script>onpageshow = () => fetch("/script?shown=form&t=" + Date.now())</script>""",
    "/next": f"""<title>Next</title><body style="margin:0"><a href="/file" style="{BIG}">download</a>""",
    "/video": """<title>Video</title><video src="/v.webm" muted autoplay></video>
<script>document.querySelector("video").onended = () => fetch("/script?video=played")</script>""",
}
VIDEO = open(sys.argv[2], "rb").read() if len(sys.argv) > 2 else b""


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        print(self.path, flush=True)
        name = self.path.split("?")[0]
        self.send_response(200 if name in PAGES or name in ("/file", "/script", "/v.webm") else 404)
        if name == "/file":
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Disposition", 'attachment; filename="got.bin"')
            body = b"downloaded"
        elif name == "/v.webm":
            self.send_header("Content-Type", "video/webm")
            body = VIDEO
        else:
            self.send_header("Content-Type", "text/html; charset=utf-8")
            body = PAGES.get(name, "").encode()
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


http.server.ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Handler).serve_forever()
