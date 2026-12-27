#!/usr/bin/env python3
"""PES18-NX: a local folder copied to a folder of the console's SD through sys-autopilot, file by file, each checked by
its SHA-256 after the upload; a file whose console copy already has the same hash is skipped (a run that stopped can be
run again). Only paths under /switch/pes18-nx/ are accepted (the user's rule: no other folder on the SD).

  python tools/autopilot/pes18_sync_dir.py LOCAL_DIR /switch/pes18-nx/game_root [--log FILE] [--check]
"""
import argparse
import hashlib
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pes18_autopilot as ap  # noqa: E402


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 22), b''):
            h.update(chunk)
    return h.hexdigest()


def main():
    p = argparse.ArgumentParser()
    p.add_argument('local')
    p.add_argument('remote')
    p.add_argument('--log', default=None)
    p.add_argument('--check', action='store_true', help='compare only: nothing uploaded')
    a = p.parse_args()
    remote = a.remote.rstrip('/')
    if not (remote + '/').startswith('/switch/pes18-nx/'):
        sys.exit('refused: the remote folder must be under /switch/pes18-nx/')
    c = ap.Autopilot(ap.DEFAULT_HOST)
    files = []
    for dp, _, fn in os.walk(a.local):
        for f in fn:
            full = os.path.join(dp, f)
            files.append((full, os.path.relpath(full, a.local).replace(os.sep, '/')))
    files.sort(key=lambda x: os.path.getsize(x[0]))
    total = sum(os.path.getsize(f) for f, _ in files)
    done = sent = 0
    t0 = time.time()
    log = open(a.log, 'a', encoding='utf-8') if a.log else None
    for i, (full, rel) in enumerate(files, 1):
        dst = f'{remote}/{rel}'
        size = os.path.getsize(full)
        want = sha256(full)
        try:
            have = c.hash(dst)
        except Exception:
            have = None
        if have == want:
            state = 'same'
        elif a.check:
            state = 'DIFFERENT' if have else 'MISSING'
        else:
            for attempt in range(3):
                try:
                    c.put(full, dst)
                    if c.hash(dst) == want:
                        state = 'sent'
                        sent += size
                        break
                    state = 'MISMATCH'
                except Exception as e:  # noqa: BLE001
                    state = f'ERROR {e}'[:160]
                time.sleep(2)
        done += size
        rate = sent / max(1e-3, time.time() - t0) / 1e6
        line = f'{i}/{len(files)} {state} {size / 1e6:.1f} MB {rel} ({done / total * 100:.1f} %, {rate:.2f} MB/s sent)'
        print(line, flush=True)
        if log:
            log.write(line + '\n')
            log.flush()
        if state.startswith(('MISMATCH', 'ERROR')) and not a.check:
            sys.exit(f'stopped at {rel}: {state}')
    print(f'done: {len(files)} files, {total / 1e9:.2f} GB, {sent / 1e9:.2f} GB sent in {time.time() - t0:.0f} s')


if __name__ == '__main__':
    main()
