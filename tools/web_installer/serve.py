#!/usr/bin/env python3
"""The web installer on this computer only: python tools/web_installer/serve.py SITE [PORT] [--test WRITE_FOLDER NAME=READ_FOLDER...]

--test: the page is also given stand-ins for the browser's file dialogs (test_shim.js), which a program can't click: /t/read/NAME/... serves
a READ_FOLDER (never written), /t/write/... reads and writes WRITE_FOLDER. Everything else of the page runs as it is.
"""
import json
import os
import shutil
import sys
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlsplit

a = sys.argv[1:]
test = a.index('--test') if '--test' in a else None
WRITE = Path(a[test + 1]).resolve() if test is not None else None
READ = {n: Path(p).resolve() for n, p in (x.split('=', 1) for x in a[test + 2:])} if test is not None else {}
site, port = Path(a[0]).resolve(), int(a[1]) if len(a) > 1 and a[1].isdigit() else 8018


class Handler(SimpleHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    extensions_map = {**SimpleHTTPRequestHandler.extensions_map, '.js': 'text/javascript', '.gz': 'application/octet-stream', '.md': 'text/plain; charset=utf-8'}

    def __init__(self, *args):
        super().__init__(*args, directory=str(site))

    def log_message(self, *args):
        pass

    def send(self, code, data=b'', kind='application/json'):
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(data)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(data)

    def target(self):
        kind, _, rest = unquote(urlsplit(self.path).path)[3:].partition('/')
        root = WRITE
        if kind == 'read':
            name, _, rest = rest.partition('/')
            root = READ[name]
        path = (root / rest).resolve()
        if path != root and root not in path.parents:
            raise ValueError('outside the test folder')
        return kind, path

    def body(self):
        return self.rfile.read(int(self.headers.get('Content-Length', 0)))

    def do_GET(self):
        if self.headers.get('Host') not in (f'127.0.0.1:{port}', f'localhost:{port}'):
            return self.send(403)
        if test is None or not self.path.startswith('/t/'):
            if test is not None and urlsplit(self.path).path in ('/', '/index.html'):
                page = (site / 'index.html').read_text('utf-8').replace('<script type="module"', '<script src="/t/shim.js"></script>\n  <script type="module"', 1)
                return self.send(200, page.encode(), 'text/html; charset=utf-8')
            return super().do_GET()
        if self.path == '/t/shim.js':
            return self.send(200, (Path(__file__).parent / 'test_shim.js').read_bytes(), 'text/javascript')
        _, path = self.target()
        if not path.exists():
            return self.send(404)
        if path.is_dir():
            return self.send(200, json.dumps([dict(name=e.name, dir=e.is_dir(), size=e.stat().st_size) for e in os.scandir(path)]).encode())
        start, end = (int(x) for x in self.headers['X-Range'].split('-'))
        with open(path, 'rb') as f:
            f.seek(start)
            return self.send(200, f.read(end - start), 'application/octet-stream')

    def do_POST(self):  # ?at=N: these bytes there; ?dir: a folder; ?move=NAME: a finished file under its name; ?delete
        kind, path = self.target()
        query, data = urlsplit(self.path).query, self.body()
        if test is None or kind != 'write' or self.headers.get('X-Test') != '1':
            return self.send(403)
        if query == 'dir':
            path.mkdir(parents=True, exist_ok=True)
        elif query == 'delete':
            shutil.rmtree(path) if path.is_dir() else path.unlink(missing_ok=True)
        elif query.startswith('move='):
            os.replace(path, path.with_name(unquote(query[5:])))
        else:
            at = int(query[3:])
            with open(path, 'r+b' if at else 'wb') as f:
                f.seek(at)
                f.write(data)
        self.send(200)


print(f'http://127.0.0.1:{port}/', flush=True)
ThreadingHTTPServer(('127.0.0.1', port), Handler).serve_forever()
