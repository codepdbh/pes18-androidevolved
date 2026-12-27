#!/usr/bin/env python3
"""PES18-NX (2026-12-14): the steps around one run of the A/B/C core comparison (run with out/venv/Scripts/python.exe).

  pre  V   the comparison NRO and out/hw/pes18_cores_V.toml onto the card (hashes checked), a HOME screenshot
  post V   the run's logs (the game log the driver named, logs/rex/*) to out/hw/cores_V/logs, then the stable NRO and
           the player toml back (hashes checked)
Nothing here launches or closes the game.

2026-12-18 (baselines after the 14672d47 sync): PES18_NRO / PES18_TOML / PES18_OUT name another NRO, toml and output
folder (out/hw/<PES18_OUT>); PES18_DKSH names a DKSH cache to put in place of the card's for the run. The card's own
cache and index are saved once to out/hw/stable/ (sd_deko3d_shaders.bin[.idx]) and put back by post, so the stable
build keeps the cache it was made with.
2026-12-20: PES18_GLSL names a release NRO's version 1 GLSL package (app/out/renut_switch_release/sd/deko3d_glsl.bin),
put beside the NRO by pre and deleted by post: every build reads deko3d_glsl.bin beside itself first, so the stable
build must not find it there.
2026-12-20: PES18_CAPS=N: post fetches every Nth capture the game log names ("[captura] .../capturas/NAME"), by that
exact name, into out/hw/<run>/caps (names repeat across runs, index and second: never guess one; a guessed name fetched
another run's image). PES18_CAPS_FROM=S: only captures at S seconds or later. 0 / unset: none.
"""
import hashlib
import json
import os
import sys
import urllib.parse

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pes18_autopilot as ap  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
SD = '/switch/pes18-nx'
TEST_NRO = os.environ.get('PES18_NRO') or os.path.join(ROOT, 'out/hw/test/pes18_cores_pending.nro')
TEST_DKSH = os.environ.get('PES18_DKSH')
TEST_GLSL = os.environ.get('PES18_GLSL')
SAVED_DKSH = os.path.join(ROOT, 'out/hw/stable/sd_deko3d_shaders.bin')
STABLE_NRO = os.path.join(ROOT, 'out/hw/stable/pes18_stable_final.nro')  # 2026-12-21: the promoted release (was 224c1de7)
# 2026-12-21: the promoted stable build is a release NRO (no game shaders inside): its GLSL package stays beside it, so post
# puts it back after a test run instead of deleting it.
STABLE_GLSL = os.path.join(ROOT, 'out/hw/stable/deko3d_glsl_final.bin')
PLAYER_TOML = os.path.join(ROOT, 'dist/switch/configs/pes18_docked1080.toml')


def sha(path):
    return hashlib.sha256(open(path, 'rb').read()).hexdigest()


def put_checked(c, local, remote):
    if remote.endswith('.nro') and c.hash(remote) == sha(local):
        print('already there:', remote)
        return
    c.deploy(local, remote)
    if remote.endswith('.nro'):
        assert c.hash(remote) == sha(local), 'hash differs after the copy: ' + remote
    else:
        assert c.get(remote) == open(local, 'rb').read(), 'content differs after the copy: ' + remote
    print('put', os.path.basename(local), '->', remote)


def main():
    phase, v = sys.argv[1], sys.argv[2]
    out = os.path.join(ROOT, 'out/hw', os.environ.get('PES18_OUT') or f'cores_{v}')
    toml = os.environ.get('PES18_TOML') or os.path.join(ROOT, f'out/hw/pes18_cores_{v}.toml')
    os.makedirs(out, exist_ok=True)
    c = ap.Autopilot(timeout=60)
    c.status()
    if phase == 'pre':
        put_checked(c, TEST_NRO, f'{SD}/pes18.nro')
        put_checked(c, toml, f'{SD}/pes18.toml')
        if TEST_DKSH:
            for ext in ('', '.idx'):
                if not os.path.exists(SAVED_DKSH + ext):
                    open(SAVED_DKSH + ext, 'wb').write(c.get(f'{SD}/deko3d_shaders.bin{ext}'))
                    print("saved the card's deko3d_shaders.bin" + ext)
            put_checked(c, TEST_DKSH, f'{SD}/deko3d_shaders.bin')
            put_checked(c, TEST_DKSH + '.idx' if os.path.exists(TEST_DKSH + '.idx') else SAVED_DKSH + '.idx',
                        f'{SD}/deko3d_shaders.bin.idx')
        if TEST_GLSL:
            put_checked(c, TEST_GLSL, f'{SD}/deko3d_glsl.bin')
        c.shot(os.path.join(out, 'home.jpg'))
        print('home screenshot:', os.path.join(out, 'home.jpg'))
    elif phase == 'post':
        logs = os.path.join(out, 'logs')
        os.makedirs(logs, exist_ok=True)
        try:
            log = json.load(open(os.path.join(out, 'checks.json')))['checks']
            name = next((k.get('log') or k.get('name') for k in reversed(log) if k.get('log') or k.get('name')), None)
        except (OSError, ValueError):
            name = None
        if not name:  # 2026-12-20: a --quiet run names no log: the newest renut_NNN.log
            ns = sorted(e.get('name', '') for e in c.ls(f'{SD}/logs').get('entries', [])
                        if str(e.get('name', '')).startswith('renut_') and str(e.get('name', '')).endswith('.log'))
            name = ns[-1] if ns else None
        if name:
            open(os.path.join(logs, name), 'wb').write(c.get(f'{SD}/logs/{name}'))
            print('got', name)
        for e in c.ls(f'{SD}/logs/rex').get('entries', []):
            n = e.get('name', '')
            if e.get('type') == 'file' and n in ('rex_profile.log', 'rex_stderr.log', 'banjo_profiler.log'):
                open(os.path.join(logs, n), 'wb').write(c.get(f'{SD}/logs/rex/{n}'))
                print('got', n)
        put_checked(c, STABLE_NRO, f'{SD}/pes18.nro')
        put_checked(c, PLAYER_TOML, f'{SD}/pes18.toml')
        if TEST_DKSH:
            open(os.path.join(logs, 'deko3d_shaders_after.bin'), 'wb').write(c.get(f'{SD}/deko3d_shaders.bin'))
            for ext in ('', '.idx'):
                put_checked(c, SAVED_DKSH + ext, f'{SD}/deko3d_shaders.bin{ext}')
            print("the card's DKSH cache back")
        if os.path.exists(STABLE_GLSL):
            put_checked(c, STABLE_GLSL, f'{SD}/deko3d_glsl.bin')
            print("the stable build's deko3d_glsl.bin back")
        elif TEST_GLSL:
            st, resp, _ = c._req('DELETE', '/files?path=' + urllib.parse.quote(f'{SD}/deko3d_glsl.bin'))
            print('deko3d_glsl.bin deleted' if st < 400 else f'deko3d_glsl.bin NOT deleted: HTTP {st} {resp[:120]!r}')
        print('stable NRO and player toml back')
        # 2026-12-20: captures last, after the restore (a reset during these large reads must not skip it), with retries.
        step = int(os.environ.get('PES18_CAPS') or 0)
        if step > 0 and name:
            import re
            import time
            text = open(os.path.join(logs, name), encoding='utf-8', errors='replace').read()
            caps = re.findall(r'\[captura\] /switch/pes18-nx/capturas/(captura_\d+_(\d+)s\.png)', text)
            caps = [n for n, t in caps if int(t) >= int(os.environ.get('PES18_CAPS_FROM') or 0)][::step]
            os.makedirs(os.path.join(out, 'caps'), exist_ok=True)
            got = 0
            for n in caps:
                for attempt in range(4):
                    try:
                        open(os.path.join(out, 'caps', n), 'wb').write(c.get(f'{SD}/capturas/{n}'))
                        got += 1
                        break
                    except Exception as e:  # noqa: BLE001 (a reset: wait and ask again)
                        print('capture', n, 'attempt', attempt + 1, type(e).__name__)
                        time.sleep(5)
                time.sleep(0.5)
            print('got', got, 'of', len(caps), 'captures (exact names from the log)')



if __name__ == '__main__':
    main()
