#!/usr/bin/env python3
"""Build everything and make the zip for users.

  python3 tools/package.py path/to/LeonidaMenu_v0.7.1_folder

The folder is the unpacked 0.7.1 package: the loader in it is the base of the
build, LeonidaWebServer is copied unchanged. ps5debug-NG is not included, see
Installation.txt.
"""
import hashlib
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import build                                                        # noqa: E402

NAME = 'LeonidaMenu_v0.7.1_fix4_PPSA01547_01.003.001'


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    old = Path(sys.argv[1])
    original = (old / 'LeonidaLoader_v0.7.1.patched.elf').read_bytes()
    server = sorted(p for p in (old / 'LeonidaWebServer').iterdir() if p.is_file() and not p.name.startswith('.'))
    files = {
        **build.build_all(original),
        'Installation.txt': (ROOT / 'docs/Installation.txt').read_bytes().replace(b'\n', b'\r\n'),
        **{f'languages/{p.name}': p.read_bytes() for p in sorted((ROOT / 'languages').glob('*.json'))},
        **{f'LeonidaWebServer/{p.name}': p.read_bytes() for p in server},
    }
    files['SHA256SUMS.txt'] = ''.join(f'{hashlib.sha256(d).hexdigest()}  {n}\n' for n, d in files.items()).encode()
    dist = ROOT / 'dist'
    dist.mkdir(exist_ok=True)
    with zipfile.ZipFile(dist / f'{NAME}.zip', 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        for name, data in files.items():
            info = zipfile.ZipInfo(f'{NAME}/{name}', (2026, 12, 27, 0, 0, 0))   # same input, same zip
            info.external_attr = (0o755 if name.endswith(('.sh', '.command')) else 0o644) << 16
            info.compress_type = zipfile.ZIP_DEFLATED
            out.writestr(info, data)
            if name.endswith('.elf'):
                (dist / name).write_bytes(data)
    print(dist / f'{NAME}.zip')


if __name__ == '__main__':
    main()
