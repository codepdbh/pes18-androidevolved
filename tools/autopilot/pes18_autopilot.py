#!/usr/bin/env python3
"""PES18-NX hardware test client (from LBP2-NX's dev/tools/autopilot/autopilot.py, the same user's;
the token path and the default paths are PES18-NX's) for sys-autopilot (github.com/TooTallNate/sys-autopilot).

Runs on a machine on the console's LAN (the development PC). Standard library
only. The sysmodule's REST API: /status, /screenshot, /input/{tap,hold,release,
stick,clear}, /files (GET read or list, PUT upload, DELETE), /files/hash.

The API is plain HTTP; keep it on the trusted LAN. A token, when the
sysmodule has one, is read from a file (default dev/private/sys-autopilot.token
next to this checkout, or $AUTOPILOT_TOKEN_FILE) and sent only as the
Authorization header; it is never printed.

    autopilot.py status
    autopilot.py deploy LOCAL.nro [--remote /switch/LBP2-NX/LBP2-NX.nro]
    autopilot.py hash REMOTE
    autopilot.py shot OUT.jpg
    autopilot.py tap A [B ...] [--ms 100]
    autopilot.py get REMOTE OUT [--tail BYTES]
    autopilot.py ls REMOTE_DIR
    autopilot.py run SCENARIO.json [--out DIR]

A scenario is a JSON list of steps, each one of:
    {"tap": ["A"], "ms": 100}       {"hold": ["R"]}      {"release": ["R"]}
    {"stick": "left", "x": 1, "y": 0, "ms": 500}         {"clear": true}
    {"wait": 2.5}                   {"shot": "name"}     {"get": "/switch/pes18-nx/logs/renut_001.log", "as": "name"}
    {"note": "free text, printed"}
Steps run in order; a failed request stops the run (the controller is released).
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

DEFAULT_HOST = os.environ.get("AUTOPILOT_HOST", "192.168.0.20:4150")
HERE = os.path.dirname(os.path.abspath(__file__))


def _token() -> str | None:
    # PES18-NX: its own copy, outside the Git repository (C:\github\PES18-NX\private, owner-only).
    cands = [os.environ.get("AUTOPILOT_TOKEN_FILE"),
             os.path.join(HERE, "..", "..", "..", "private", "sys-autopilot.token")]
    for c in cands:
        if c and os.path.isfile(c):
            t = open(c, encoding="utf-8").read().strip()
            if t:
                return t
    return None


class Autopilot:
    def __init__(self, host: str = DEFAULT_HOST, timeout: float = 30.0):
        self.base = "http://" + host
        self.timeout = timeout
        tok = _token()
        self.headers = {"Authorization": "Bearer " + tok} if tok else {}
        self.log = []          # (seconds since start, request, status, ms)
        self.failures = []     # PES18-NX (2026-12-18): failed requests (see _req)
        self.host = host
        self.t0 = time.time()

    def _req(self, method: str, path: str, body: bytes | None = None, ctype: str | None = None,
             timeout: float | None = None) -> tuple[int, bytes, dict]:
        h = dict(self.headers)
        if ctype:
            h["Content-Type"] = ctype
        if body is not None:
            h["Content-Length"] = str(len(body))
        r = urllib.request.Request(self.base + path, data=body, method=method, headers=h)
        t = time.time()
        try:
            with urllib.request.urlopen(r, timeout=timeout or self.timeout) as resp:
                data = resp.read()
                st, hdr = resp.status, dict(resp.headers)
        except urllib.error.HTTPError as e:
            data, st, hdr = e.read(), e.code, dict(e.headers)
        except Exception as e:
            # PES18-NX (2026-12-18, the user: why sys-autopilot drops): every failed request with its error, errno and
            # how long it took to fail (a reset at once, a timeout after the full wait), kept in self.failures.
            reason = getattr(e, 'reason', e)
            self.failures.append({'t': round(t - self.t0, 3), 'req': f"{method} {path.split('?')[0]}",
                                  'error': type(e).__name__, 'reason': type(reason).__name__,
                                  'errno': getattr(reason, 'winerror', None) or getattr(reason, 'errno', None),
                                  'msg': str(reason)[:160], 'ms': round((time.time() - t) * 1000)})
            raise
        self.log.append((round(t - self.t0, 3), f"{method} {path.split('?')[0]}", st, round((time.time() - t) * 1000)))
        return st, data, hdr

    def _json(self, method, path, obj=None, timeout=None):
        body = json.dumps(obj).encode() if obj is not None else None
        st, data, _ = self._req(method, path, body, "application/json" if body is not None else None, timeout)
        if st >= 400:
            raise RuntimeError(f"{method} {path}: HTTP {st}: {data[:200]!r}")
        try:
            return json.loads(data) if data else {}
        except ValueError:
            return {"raw": data[:200].decode("utf-8", "replace")}

    # ---- status and files ----------------------------------------------------
    def status(self):
        return self._json("GET", "/status")

    def hash(self, remote: str) -> str:
        r = self._json("GET", "/files/hash?path=" + urllib.parse.quote(remote))
        for k in ("sha256", "hash", "digest"):
            if k in r:
                return str(r[k]).lower()
        raise RuntimeError(f"unexpected hash response keys: {sorted(r)}")

    def ls(self, remote: str):
        return self._json("GET", "/files?path=" + urllib.parse.quote(remote))

    def get(self, remote: str, tail: int | None = None) -> bytes:
        q = "/files?path=" + urllib.parse.quote(remote) + (f"&offset=-{tail}" if tail else "")
        st, data, _ = self._req("GET", q, timeout=300)
        if st >= 400:
            raise RuntimeError(f"GET {remote}: HTTP {st}: {data[:200]!r}")
        return data

    def put(self, local: str, remote: str):
        data = open(local, "rb").read()
        st, resp, _ = self._req("PUT", "/files?path=" + urllib.parse.quote(remote), data,
                                "application/octet-stream", timeout=1800)
        if st >= 400:
            raise RuntimeError(f"PUT {remote}: HTTP {st}: {resp[:200]!r}")

    def deploy(self, local: str, remote: str) -> dict:
        """Upload, then require the console's SHA-256 to match the local file."""
        want = hashlib.sha256(open(local, "rb").read()).hexdigest()
        t = time.time()
        self.put(local, remote)
        secs = time.time() - t
        got = self.hash(remote)
        if got != want:
            raise RuntimeError(f"hash mismatch after upload: local {want}, console {got}")
        return {"remote": remote, "sha256": got, "bytes": os.path.getsize(local), "seconds": round(secs, 1)}

    # ---- screen and input ------------------------------------------------------
    def shot(self, out: str):
        st, data, hdr = self._req("GET", "/screenshot", timeout=30)
        if st >= 400:
            raise RuntimeError(f"screenshot: HTTP {st}: {data[:200]!r}")
        with open(out, "wb") as f:
            f.write(data)
        return out

    def tap(self, buttons, ms=100):
        return self._json("POST", "/input/tap", {"buttons": list(buttons), "durationMs": int(ms)}, timeout=15)

    def hold(self, buttons):
        return self._json("POST", "/input/hold", {"buttons": list(buttons)})

    def release(self, buttons):
        return self._json("POST", "/input/release", {"buttons": list(buttons)})

    def stick(self, side, x, y, ms=None):
        o = {"side": side, "x": float(x), "y": float(y)}
        if ms:
            o["durationMs"] = int(ms)
        return self._json("POST", "/input/stick", o, timeout=15)

    def clear(self):
        return self._json("POST", "/input/clear", {})

    # ---- scenarios -------------------------------------------------------------
    def run(self, steps, out_dir: str):
        os.makedirs(out_dir, exist_ok=True)
        record = []
        try:
            for i, s in enumerate(steps):
                t = round(time.time() - self.t0, 2)
                if "note" in s:
                    print(f"[{t:7.2f}] {s['note']}")
                elif "tap" in s:
                    self.tap(s["tap"], s.get("ms", 100))
                elif "hold" in s:
                    self.hold(s["hold"])
                elif "release" in s:
                    self.release(s["release"])
                elif "stick" in s:
                    self.stick(s["stick"], s.get("x", 0), s.get("y", 0), s.get("ms"))
                elif "clear" in s:
                    self.clear()
                elif "wait" in s:
                    time.sleep(float(s["wait"]))
                elif "shot" in s:
                    p = os.path.join(out_dir, f"{i:03d}_{s['shot']}.jpg")
                    self.shot(p)
                    print(f"[{t:7.2f}] screenshot {p}")
                elif "get" in s:
                    p = os.path.join(out_dir, s.get("as", os.path.basename(s["get"])))
                    with open(p, "wb") as f:
                        f.write(self.get(s["get"], s.get("tail")))
                    print(f"[{t:7.2f}] fetched {s['get']} -> {p}")
                else:
                    raise ValueError(f"step {i}: unknown {s}")
                record.append({"i": i, "t": t, "step": s})
        finally:
            try:
                self.clear()
            except Exception:
                pass
            with open(os.path.join(out_dir, "run.json"), "w") as f:
                json.dump({"steps": record, "requests": self.log}, f, indent=1)
        return record


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--host", default=DEFAULT_HOST)
    sp = ap.add_subparsers(dest="cmd", required=True)
    sp.add_parser("status")
    d = sp.add_parser("deploy"); d.add_argument("local"); d.add_argument("--remote", default="/switch/pes18-nx/pes18.nro")
    h = sp.add_parser("hash"); h.add_argument("remote")
    s = sp.add_parser("shot"); s.add_argument("out")
    t = sp.add_parser("tap"); t.add_argument("buttons", nargs="+"); t.add_argument("--ms", type=int, default=100)
    g = sp.add_parser("get"); g.add_argument("remote"); g.add_argument("out"); g.add_argument("--tail", type=int)
    l = sp.add_parser("ls"); l.add_argument("remote")
    r = sp.add_parser("run"); r.add_argument("scenario"); r.add_argument("--out", default="autopilot_out")
    a = ap.parse_args()
    c = Autopilot(a.host)
    if a.cmd == "status":
        print(json.dumps(c.status(), indent=1))
    elif a.cmd == "deploy":
        print(json.dumps(c.deploy(a.local, a.remote), indent=1))
    elif a.cmd == "hash":
        print(c.hash(a.remote))
    elif a.cmd == "shot":
        print(c.shot(a.out))
    elif a.cmd == "tap":
        print(json.dumps(c.tap(a.buttons, a.ms)))
    elif a.cmd == "get":
        data = c.get(a.remote, a.tail)
        open(a.out, "wb").write(data)
        print(f"{len(data)} bytes -> {a.out}")
    elif a.cmd == "ls":
        print(json.dumps(c.ls(a.remote), indent=1))
    elif a.cmd == "run":
        c.run(json.load(open(a.scenario)), a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
