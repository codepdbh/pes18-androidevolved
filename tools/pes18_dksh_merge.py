#!/usr/bin/env python3
"""PES18-NX (2026-12-20, Phase 12 item 4): one DKSH cache from several grown card caches (the union of their records by
key, first seen kept), with its index, for the shipped cache. A key met in two caches with different DKSH bytes stops
the tool (two compilers or a key clash: those caches do not go together).
    python tools/pes18_dksh_merge.py OUT.bin CACHE [CACHE ...]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import deko3d_cache_index as ci  # noqa: E402


def main():
    out, srcs = sys.argv[1], sys.argv[2:]
    recs, order = {}, []
    for p in srcs:
        data = open(p, 'rb').read()
        index, _ = ci.walk(data)
        new = 0
        for k, (o, s) in index.items():
            blob = data[o:o + s]
            if k in recs:
                if recs[k] != blob:
                    sys.exit(f'pes18_dksh_merge: key {k:016x} differs in {p}')
                continue
            recs[k] = blob
            order.append(k)
            new += 1
        print(f'{p}: {len(index)} records, {new} new')
    head = open(srcs[0], 'rb').read(24)
    body = bytearray(head)
    for k in order:
        body += k.to_bytes(8, 'little') + len(recs[k]).to_bytes(4, 'little') + recs[k]
    open(out, 'wb').write(body)
    index, end = ci.walk(bytes(body))
    assert len(index) == len(order) and end == len(body)
    open(out + '.idx', 'wb').write(ci.make_index(index, end))
    ok, count, length = ci.check(bytes(body), open(out + '.idx', 'rb').read())
    print(f'{out}: {count} records, {length} bytes, index check {"ok" if ok else "FAILED"}')


if __name__ == '__main__':
    main()
