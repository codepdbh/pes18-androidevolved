#!/usr/bin/env python3
"""PES18-NX (2026-12-13): one checked console test run, after the user's rules for controlled tests.

Phases (each one stops the run when its check fails; nothing is ever retried or relaunched):
  launch   PES is started once from the HOME menu with A on the highlighted icon (the user's forwarder, as the caller
           checked on a screenshot). Success: within --start-timeout s the game's newest log (logs/renut_NNN.log, read
           through `get --tail`, not the directory's size) has new content and a frame line ("game frames"), and by
           --menu-by s the input script's presses have reached at least --menu-press s (the main menu's).
  watch    every --period s until --seconds: sys-autopilot answers /status (else: DISCONNECT, stop at once) and the
           log's tail has changed since the last check (else, after --stall s without a change: FROZEN). The game's
           newest frame line (its fps) is recorded at each check. A screenshot every --shot-every s (a failed capture
           is noted, not fatal: sys-autopilot's capture fails now and then with rc 0xe0ce while the game runs).
  close    only when the log changed within the last check: HOME, then X, then a screenshot compared with the one taken
           on HOME before X (the close prompt darkens the screen); A only when that comparison shows the prompt. Any
           doubt (a failed capture, no visible change): no A, the game is left suspended on HOME and the run says so.
           A on a HOME menu with nothing running would start the forwarder again.
Exit codes: 0 done, 2 startup failed, 3 disconnected, 4 frozen or crashed during the watch, 5 close not confirmed.
A JSON record of every check goes to OUT/checks.json.

  python tools/autopilot/pes18_checked_run.py --out DIR [--seconds 600] [--period 10] [--stall 40]
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pes18_autopilot as ap  # noqa: E402

LOGS = '/switch/pes18-nx/logs'
FRAME = re.compile(rb'\[renut\] [\d.]+ s: (\d+) game frames \(([\d.]+) fps\)')
PRESS = re.compile(rb'input_script: pressing [0-9A-F]+ at ([\d.]+) s')
STAMP = re.compile(rb'^\[(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d\.\d+)\]', re.M)


class Stop(Exception):
    def __init__(self, code, why):
        super().__init__(why)
        self.code = code
        self.why = why


def newest_log(c):
    names = [e.get('name', '') for e in c.ls(LOGS).get('entries', [])]
    logs = sorted(n for n in names if re.fullmatch(r'renut_\d+\.log', n))
    return logs[-1] if logs else None


class Answered(Exception):
    """sys-autopilot answered with an HTTP error (a 404 for a log not yet readable, a capture's 500): not a disconnect."""


def diagnose(c):
    """PES18-NX (2026-12-18, the user: Wi-Fi drop, request timeout or sysmodule?): right after a failed request, three
    looks that send nothing to the game: an ICMP ping of the console (no reply: the network), a bare TCP connect to
    sys-autopilot's port (refused or reset while the ping answers: the sysmodule's listener), and /status timed with a
    short timeout. Each with its time; recorded in checks.json with the failure."""
    import socket
    import subprocess
    host, _, port = c.host.partition(':')
    out = {}
    t = time.time()
    try:
        p = subprocess.run(['ping', '-n', '2', '-w', '1000', host], capture_output=True, text=True, timeout=10)
        m = re.findall(r'time[=<](\d+)ms', p.stdout)
        out['ping'] = {'replies': len(m), 'ms': [int(x) for x in m], 'took_ms': round((time.time() - t) * 1000)}
    except Exception as e:
        out['ping'] = {'error': f'{type(e).__name__}: {e}'[:120]}
    t = time.time()
    try:
        s = socket.create_connection((host, int(port or 80)), timeout=5)
        s.close()
        out['tcp'] = {'ok': True, 'ms': round((time.time() - t) * 1000)}
    except Exception as e:
        out['tcp'] = {'ok': False, 'error': type(e).__name__, 'errno': getattr(e, 'winerror', None) or getattr(e, 'errno', None),
                      'ms': round((time.time() - t) * 1000)}
    t = time.time()
    try:
        c._json('GET', '/status', timeout=5)
        out['status'] = {'ok': True, 'ms': round((time.time() - t) * 1000)}
    except Exception as e:
        out['status'] = {'ok': False, 'error': f'{type(e).__name__}: {e}'[:120], 'ms': round((time.time() - t) * 1000)}
    out['failures'] = c.failures[-3:]
    out['requests_so_far'] = len(c.log)  # (2026-12-18: sys-autopilot answers 'Connection: close'; TIME_WAIT on the console)
    return out


def call(fn, *a, **k):
    """A sys-autopilot request. Only a failure to reach it (no answer: a timeout, a refused or reset connection) is a
    disconnect (stop, nothing more is sent). An HTTP error is an answer: Answered, for the caller to judge (2026-12-13,
    repro3: a 404 for a log listed a moment before it could be read was taken for a disconnect)."""
    # PES18-NX (2026-12-19, the user: one reset must not end a run): a read or a poll (idempotent) is tried again after
    # 2 s and 5 s; a button press or a file write never is. Every reset stays in the client's failures (checks.json).
    owner = getattr(fn, '__self__', None)
    retry = getattr(fn, '__name__', '') in ('status', 'ls', 'get', 'hash', 'shot', '_json')
    # 2026-12-19 (presync stop at 759 s: two reads and the diagnosis reset within 6.4 s, the sysmodule answering again
    # minutes later): 2, 5, 15 and 30 s, about 52 s in all, inside the watch's stall budget.
    waits = [2.0, 5.0, 15.0, 30.0] if retry else []
    last = ''
    while True:
        try:
            return fn(*a, **k)
        except Exception as e:
            msg = str(e)
            if re.search(r'HTTP [45]\d\d', msg):
                raise Answered(msg[:200])
            last = f'{type(e).__name__}: {msg[:160]}'
            if not waits:
                break
            time.sleep(waits.pop(0))
    diag = diagnose(owner) if owner is not None and hasattr(owner, 'failures') else None
    stop = Stop(3, f'sys-autopilot did not answer ({last})')
    stop.diag = diag
    raise stop


CAPS = '/switch/pes18-nx/capturas'


def newest_capture_mtime(c):
    """The game's own captures (nfsmw_captura_cada_s): a closed file every few seconds, which sys-autopilot can list
    while the game runs (a log the game holds open reads as 0 bytes / 404: repro3, 2026-12-13)."""
    try:
        entries = call(c.ls, CAPS).get('entries', [])
    except Answered:
        return None
    m = [e.get('mtime', 0) for e in entries if str(e.get('name', '')).startswith('captura_')]
    return max(m) if m else None


def read_tail(c, log):
    try:
        return call(c.get, f'{LOGS}/{log}', tail=8192)
    except Answered:
        return b''  # not readable yet (or gone): no change this check


def shot(c, path):
    try:
        call(c.shot, path)
        return True
    except Answered:
        return False


def mean_luma(path):
    try:
        from PIL import Image
        im = Image.open(path).convert('L').resize((160, 90))
        px = list(im.getdata())
        return sum(px) / len(px)
    except Exception:
        return None


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--out', required=True)
    p.add_argument('--seconds', type=int, default=600)
    p.add_argument('--period', type=int, default=10)
    p.add_argument('--stall', type=int, default=40)
    p.add_argument('--start-timeout', type=int, default=90)
    p.add_argument('--menu-by', type=int, default=150)
    p.add_argument('--menu-press', type=float, default=60.0)
    p.add_argument('--menu-seen', action='store_true',
                   help='the main menu was confirmed on a screenshot (the log cannot be read while the game runs)')
    p.add_argument('--shot-every', type=int, default=60)
    p.add_argument('--attach', help='watch the PES already running from this launch (no launch): its log name')
    p.add_argument('--launched-ago', type=float, default=0.0,
                   help='with --attach: seconds since that launch (the clock of the phases starts there)')
    p.add_argument('--quiet', action='store_true',
                   help='2026-12-20: no file-system request while the game runs (the sysmodule reads and listings held '
                        'the card: 4-5 s game freezes every 26-46 s); /status once a minute only, then at --seconds one '
                        'liveness check: the captures folder listed twice --quiet-cap-wait s apart (nfsmw_captura_cada_s '
                        'must be shorter), and the close')
    p.add_argument('--quiet-cap-wait', type=int, default=65)
    p.add_argument('--cap-every', type=int, default=30,
                   help='seconds between listings of the captures folder (2026-12-14: fewer file-system requests to '
                        'the folder the game writes every 3 s)')
    a = p.parse_args()
    os.makedirs(a.out, exist_ok=True)
    # 2026-12-14 (tls_hw1): the close's check needs Pillow; without it (msys2's python) the close could never be
    # confirmed. Refused before anything is sent: run with out/venv/Scripts/python.exe.
    try:
        from PIL import Image  # noqa: F401
    except ImportError:
        print('RESULT 2: Pillow is missing (the close could not be checked): run with out/venv/Scripts/python.exe')
        return 2
    c = ap.Autopilot()
    record = []
    code, why = 0, 'done'

    def note(kind, **kw):
        kw.update(kind=kind, t=round(time.time() - t0, 1))
        record.append(kw)
        print(json.dumps(kw), flush=True)

    t0 = time.time() - (a.launched_ago if a.attach else 0.0)
    try:
        call(c.status)
        if a.attach:
            before, log = None, a.attach
            note('attached', log=log, launched_ago=a.launched_ago)  # no launch: the same run's PES
        else:
            before, log = call(newest_log, c), None
            note('ready', newest_log_before=before)
            call(c.tap, ['A'], 120)  # PES from the highlighted HOME icon (the caller checked it)
            note('launched')
        last_tail, last_change, last_cap = b'', time.time(), None
        started = menu_ok = bool(a.menu_seen)
        last_fps = None
        next_shot = time.time() + 20
        next_cap = 0.0
        while a.quiet:  # 2026-12-20: the quiet run (see --quiet)
            el = time.time() - t0
            if el >= a.seconds:
                c1 = call(newest_capture_mtime, c)
                time.sleep(a.quiet_cap_wait)
                c2 = call(newest_capture_mtime, c)
                note('quiet_check', capture_before=c1, capture_after=c2)
                if c2 is None or c2 == c1:
                    raise Stop(4, f'no new capture in {a.quiet_cap_wait} s at the end of the quiet run (frozen or crashed)')
                last_change = time.time()
                break
            time.sleep(min(60.0, a.seconds - el))
            ts = time.time()
            # 2026-12-21: in a quiet run the minute's /status is only a heartbeat (the end's capture check is the
            # liveness test): sys-autopilot resetting for minutes at a time (3.5 days up) is noted, not a stop.
            try:
                call(c.status)
                note('status', status_ms=round((time.time() - ts) * 1000))
            except Stop as e:
                note('status_lost', why=str(e)[:160], ms=round((time.time() - ts) * 1000))
        while not a.quiet:
            time.sleep(a.period)
            el = time.time() - t0
            ts = time.time()
            call(c.status)
            status_ms = round((time.time() - ts) * 1000)  # sys-autopilot's response time (core-3 comparison)
            if log is None:
                n = call(newest_log, c)
                if n and n != before:
                    log = n
                    note('log', name=log)
            tail = read_tail(c, log) if log else b''
            if tail and tail != last_tail:
                last_tail, last_change = tail, time.time()
            cap = None
            if time.time() >= next_cap:
                cap = newest_capture_mtime(c)
                next_cap = time.time() + a.cap_every
            if cap is not None and cap != last_cap:
                if last_cap is not None:
                    last_change = time.time()
                    started = True  # the game writes its captures: it runs
                last_cap = cap
            frames = FRAME.findall(tail)
            presses = PRESS.findall(tail)
            if frames:
                started = True
                last_fps = float(frames[-1][1])
            last_press = float(presses[-1]) if presses else None
            stamps = STAMP.findall(tail)
            note('check', status_ms=status_ms, log=log, capture_mtime=cap,
                 changed_s_ago=round(time.time() - last_change, 1), fps=last_fps,
                 press=last_press, log_time=stamps[-1].decode() if stamps else None)
            if not started and el > a.start_timeout:
                raise Stop(2, f'no frame line in the game log after {a.start_timeout} s (log {log})')
            if not menu_ok and last_press is not None and last_press >= a.menu_press:
                menu_ok = True
                note('menu', press=last_press)
            if not menu_ok and el > a.menu_by:
                raise Stop(2, f'the input script had not reached {a.menu_press} s by {a.menu_by} s (last {last_press})')
            if time.time() - last_change > a.stall:
                raise Stop(4, f'the game log has not changed for {round(time.time() - last_change)} s (frozen or '
                              f'crashed; last fps {last_fps})')
            if time.time() >= next_shot:
                ok = shot(c, os.path.join(a.out, f'shot_{int(el):04d}.jpg'))
                note('shot', ok=ok)
                next_shot = time.time() + a.shot_every
            if el >= a.seconds:
                break
        # close: only with the game alive in the last check
        if not a.quiet and time.time() - last_change > a.period * 2:
            raise Stop(5, 'the log had stopped changing before the close: no close attempted')
        call(c.tap, ['HOME'], 120)
        time.sleep(2.5)
        home_ok = shot(c, os.path.join(a.out, 'close_home.jpg'))
        call(c.tap, ['X'], 120)
        time.sleep(2.0)
        x_ok = shot(c, os.path.join(a.out, 'close_prompt.jpg'))
        l0 = mean_luma(os.path.join(a.out, 'close_home.jpg')) if home_ok else None
        l1 = mean_luma(os.path.join(a.out, 'close_prompt.jpg')) if x_ok else None
        note('close_check', home_luma=l0, prompt_luma=l1)
        if l0 is None or l1 is None or abs(l1 - l0) < 4.0:
            call(c.tap, ['B'], 120)  # back out of whatever X opened (B never launches anything)
            raise Stop(5, 'the close prompt was not confirmed on a screenshot: PES left suspended on HOME (no A)')
        call(c.tap, ['A'], 120)
        time.sleep(4)
        shot(c, os.path.join(a.out, 'closed.jpg'))
        note('closed')
    except Stop as s:
        code, why = s.code, s.why
        note('stop', code=code, why=why, diag=getattr(s, 'diag', None))  # PES18-NX (2026-12-18): the drop's look
        if getattr(s, 'diag', None):
            print('DIAG', json.dumps(s.diag), flush=True)
    except Answered as e:
        code, why = 5, f'sys-autopilot refused a step of the close ({e}): stopped there, no A'
        note('stop', code=code, why=why)
    except KeyboardInterrupt:
        code, why = 1, 'interrupted'
    with open(os.path.join(a.out, 'checks.json'), 'w') as f:
        json.dump({'code': code, 'why': why, 'checks': record}, f, indent=1)
    print(f'RESULT {code}: {why}', flush=True)
    return code


if __name__ == '__main__':
    sys.exit(main())
