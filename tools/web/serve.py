#!/usr/bin/env python3
"""A small web server for a web export, and the way back for what the page has to say.

    tools/web/serve.py <folder> [--port 8080] [--reports <folder>]

Threads in WebAssembly need the two Cross-Origin headers below; every host has to send them.
With --reports, POST /report/<name> writes the body to that file: tests get pictures and logs out.
"""
import argparse
import functools
import gzip
import io
import os
import re
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

REPORT = re.compile(r"/report/([\w.-]+)")
# block compressed textures and wasm shrink to a third; a game is downloaded once and played often
SQUEEZED = (".pack", ".dpk", ".wasm", ".js")
squeezed = {}       # path -> (modification time, gzip bytes), made at the first request


class Handler(SimpleHTTPRequestHandler):
    extensions_map = {**SimpleHTTPRequestHandler.extensions_map,
                      ".wasm": "application/wasm", ".js": "text/javascript", ".mjs": "text/javascript"}

    def __init__(self, *arguments, reports=None, **named):
        self.reports = reports
        super().__init__(*arguments, **named)

    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def send_head(self):
        path = self.translate_path(self.path.split("?")[0])
        if not (path.endswith(SQUEEZED) and os.path.isfile(path) and "gzip" in self.headers.get("Accept-Encoding", "")):
            return super().send_head()
        changed = self.date_time_string(os.path.getmtime(path))
        if self.headers.get("If-Modified-Since") == changed:
            self.send_response(304)
            self.end_headers()
            return None
        if squeezed.get(path, ("", b""))[0] != changed:
            with open(path, "rb") as f:
                squeezed[path] = (changed, gzip.compress(f.read(), compresslevel=6))
        body = squeezed[path][1]
        self.send_response(200)
        self.send_header("Content-Type", self.guess_type(path))
        self.send_header("Content-Encoding", "gzip")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Last-Modified", changed)
        self.end_headers()
        return io.BytesIO(body)

    def do_POST(self):
        name = REPORT.fullmatch(self.path)
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if not (self.reports and name) or name.group(1).startswith("."):
            return self.send_error(404)
        with open(os.path.join(self.reports, name.group(1)), "wb") as f:
            f.write(body)
        self.send_response(204)
        self.end_headers()

    def log_message(self, *_):
        pass


def server(folder, port=0, reports=None):
    if reports:
        os.makedirs(reports, exist_ok=True)
    return ThreadingHTTPServer(("127.0.0.1", port), functools.partial(Handler, directory=folder, reports=reports))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--reports")
    options = parser.parse_args()
    web = server(options.folder, options.port, options.reports)
    print("http://localhost:%d/" % web.server_port, flush=True)
    web.serve_forever()


if __name__ == "__main__":
    main()
