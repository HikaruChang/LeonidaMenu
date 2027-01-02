#!/usr/bin/env python3
"""Build the loader and make the zip for users.

  python3 0.8/package.py path/to/LeonidaMenu_v0.8_folder

The folder is the unpacked official 0.8 package: its loader is the base of the build, and the
licences and notices of what it contains (licenses, GoodLoader) are copied unchanged.
ps5debug-NG, the files for VI-Emotes and LeonidaWebServer are not included, see Installation.txt.
"""
import hashlib
import sys
import zipfile
from pathlib import Path

import build

NAME = 'LeonidaMenu_v0.8_lang1'


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    official = Path(sys.argv[1])
    notices = [p for folder in ('licenses', 'GoodLoader') for p in sorted((official / folder).rglob('*'))
               if p.is_file() and not p.name.startswith('.')]
    assert {'LICENSE', 'THIRD-PARTY.md', 'LUA_LICENSES.txt', 'VI-Emotes-LICENSE.txt', 'CineCam-LICENSE.txt'} <= {p.name for p in notices}
    files = {
        build.OUTPUT: build.build_loader((official / 'LeonidaLoader_v0.8.elf').read_bytes()),
        'Installation.txt': (build.ROOT / 'Installation.txt').read_bytes().replace(b'\n', b'\r\n'),
        **{f'languages/{p.name}': p.read_bytes() for p in sorted((build.ROOT / 'languages').glob('*.json'))},
        **{p.relative_to(official).as_posix(): p.read_bytes() for p in notices},
    }
    files['SHA256SUMS.txt'] = ''.join(f'{hashlib.sha256(d).hexdigest()}  {n}\n' for n, d in files.items()).encode()
    dist = build.ROOT / 'dist'
    dist.mkdir(exist_ok=True)
    (dist / build.OUTPUT).write_bytes(files[build.OUTPUT])
    with zipfile.ZipFile(dist / f'{NAME}.zip', 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        for name, data in files.items():
            info = zipfile.ZipInfo(f'{NAME}/{name}', (2027, 1, 3, 0, 0, 0))     # same input, same zip
            info.external_attr = 0o644 << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            out.writestr(info, data)
    print(hashlib.sha256((dist / f'{NAME}.zip').read_bytes()).hexdigest(), dist / f'{NAME}.zip')


if __name__ == '__main__':
    main()
