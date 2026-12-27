#!/usr/bin/env python3
"""PES18-NX: makes the web installer's site from web-installer/ and a built NRO. Publishes nothing.

    python tools/web_installer/stage.py NRO VERSION OUTPUT_FOLDER

OUTPUT_FOLDER/bundle holds what the page installs (the NRO as gzip: one file under GitHub's 100 MB) and bundle.json its sizes and
SHA-256s. No game data, no shader cache, no Lossless Scaling file goes in: only the files named here.
"""
import gzip
import hashlib
import json
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    nro, version, out = Path(sys.argv[1]), sys.argv[2], Path(sys.argv[3])
    if nro.read_bytes()[0x10:0x14] != b'NRO0':
        sys.exit(f'{nro} is not an NRO')
    if out.exists() and any(out.iterdir()) and not (out / 'bundle.json').exists():
        sys.exit(f'{out} is not an installer folder: not touched')
    shutil.rmtree(out, ignore_errors=True)
    shutil.copytree(ROOT / 'web-installer', out, ignore=shutil.ignore_patterns('test*', 'README.md'))
    shutil.copy(ROOT / 'LICENSE', out / 'LICENSE')
    files = []
    for path, source in (('pes18.nro', nro), ('README.txt', ROOT / 'dist/switch/README.txt'), ('LICENSE.txt', ROOT / 'LICENSE'),
                         ('THIRD_PARTY_NOTICES.md', ROOT / 'THIRD_PARTY_NOTICES.md'),
                         ('configs/pes18_docked1080.toml', ROOT / 'dist/switch/configs/pes18_docked1080.toml')):
        data = source.read_bytes()
        entry = dict(path=path, size=len(data), sha256=hashlib.sha256(data).hexdigest())
        packed = path == 'pes18.nro'
        target = out / 'bundle' / (path + ('.gz' if packed else ''))
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(gzip.compress(data, 9, mtime=0) if packed else data)
        if packed:
            entry.update(gzip=True, parts=[path + '.gz'])
            if target.stat().st_size > 95_000_000:
                sys.exit('the packed NRO is too large for one file on GitHub')
        files.append(entry)
    (out / 'bundle.json').write_text(json.dumps(dict(version=version, files=files), indent=1) + '\n', encoding='utf-8', newline='\n')
    (out / '.nojekyll').write_text('')
    print(out, sum(f.stat().st_size for f in out.rglob('*') if f.is_file()) // 2**20, 'MiB')


main()
