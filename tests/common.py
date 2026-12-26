"""Shared by the tests: build variants and run them in the simulator (macOS only)."""
import importlib.util
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('build_loader', ROOT / 'build.py')
B = importlib.util.module_from_spec(spec)
spec.loader.exec_module(B)
if len(sys.argv) != 2:
    raise SystemExit(f'usage: {sys.argv[0]} path/to/LeonidaLoader_v0.7.1.patched.elf')
ORIGINAL = Path(sys.argv[1]).read_bytes()
WORK = Path(tempfile.mkdtemp(prefix='leonida-test-'))
SIMULATOR = WORK / 'simulator'
checks = 0


def check(condition, text):
    global checks
    if not condition:
        raise SystemExit(f'FAILED: {text}\n(files kept in {WORK})')
    checks += 1
    print('ok  ', text)


def compile_simulator():
    subprocess.run(['clang', '-arch', 'x86_64', '-O1', '-w', '-o', str(SIMULATOR), str(ROOT / 'tests/simulator.c')], check=True)


class Run:
    def __init__(self, image, scenario='', mode='main', seconds=60, files=None):
        self.box = Path(tempfile.mkdtemp(dir=WORK))
        (self.box / 'data/leonida/logs').mkdir(parents=True)
        for name, data in (files or {}).items():
            path = self.box / name.lstrip('/')
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        (self.box / 'loader.elf').write_bytes(image)
        (self.box / 'scenario').write_text(scenario)
        done = subprocess.run([str(SIMULATOR), str(self.box / 'loader.elf'), str(self.box / 'scenario'), str(self.box),
                               mode, str(seconds)], capture_output=True, text=True, timeout=120)
        self.lines = done.stdout.splitlines()
        self.end = next((x for x in self.lines if x.startswith('END')), 'END none')
        log = self.box / 'data/leonida/logs/loader.log'
        self.log = log.read_text(errors='replace') if log.exists() else ''
        self.popups = [x[6:] for x in self.lines if x.startswith('POPUP')]
        self.ops = [(k, int(a, 16), int(n, 0), data) for k, a, n, data in re.findall(
            r'^(WRITE|DIRECT-WRITE|PROTECT|ALLOC|FREE) (0x[0-9a-f]+) (0x[0-9a-f]+|\d+) ?(\w*)', done.stdout, re.M)]
        wrong = re.search(r'^(PROTOCOL-ERROR|UNKNOWN-CMD|UNSUPPORTED|KERNEL-WRITE|BAD-PID|CRASH).*', done.stdout, re.M)
        assert not wrong, f'{wrong[0]}\n{done.stdout[-2000:]}'


def quad(address, *values):
    return f'mem {address:#x} {struct.pack(f"<{len(values)}Q", *values).hex()}'


# The font table of game 01.003.001 set to simplified Chinese, read on a console.
LATIN = {7: 'gta_art_deco_gamer_condensed_bold', 19: 'pricedown', 24: 'gta_art_deco_currency_condensed_bold', 25: 'pricedown',
         26: 'rage_italic', 28: 'gta_art_deco_regular', 29: 'gta_art_deco_bold', 30: 'gta_art_deco_condensed_bold'}
CHINESE = {**{n: 'noto_sans_sc_regular' for n in (0, 1, 12, 15, 17, 27)}, 3: 'ideafonts_chunhei',
           **{n: 'noto_sans_sc_bold' for n in (11, 13, 14, 16, 18, 20, 21, 22, 23)}, **LATIN}
# Only this library name is known from a console; the faces of the others are not.
OTHER = {n: 'other_bold' if n in (13, 14) else 'other_regular' for n in CHINESE}
LIBRARIES = {'zh-Hans': ('gfxfontlib_chinese_simplified', CHINESE), 'zh-Hant': ('gfxfontlib_chinese_traditional', OTHER),
             'ja': ('gfxfontlib_japanese', OTHER), 'ko': ('gfxfontlib_korean', OTHER), None: ('gfxfontlib_efigs', OTHER)}


STATES, FONTLIB, FONTMAP, TABLE, MOVIE = (0x1300000000 + 0x1000 * i for i in range(5))


def fonts(library, table, movie=None):
    """Scenario lines: the game's font table, reachable from a movie of its HUD.
    Without movie also the list of movies: one that is not loaded and MOVIE."""
    text = lambda a, s: f'mem {a:#x} {(struct.pack("<QI", len(s), 1) + s.encode()).hex()}'
    lines = [quad((movie or MOVIE) + 0x88, STATES), quad(STATES + 0x58, FONTLIB, FONTMAP),
             quad(FONTLIB, 0xa62ba90, 0x14 << 32 | 1, FONTLIB + 0x100), quad(FONTLIB + 0x100, FONTLIB + 0x200),
             quad(FONTLIB + 0x200, FONTLIB + 0x300), quad(FONTLIB + 0x340, FONTLIB + 0x400), quad(FONTLIB + 0x490, FONTLIB + 0x600),
             f'mem {FONTLIB + 0x600:#x} {library.encode().hex()}00ff',
             quad(FONTMAP, 0xa62bb00, 0x17 << 32 | 1, FONTMAP + 0x100), quad(FONTMAP + 0x100, TABLE), quad(TABLE, len(table), 31),
             *(quad(TABLE + 0x10 + 0x40 * i, 2**64 - 2) for i in range(32))]
    for i, (number, face) in enumerate(table.items()):
        key, name = TABLE + 0x900 + 0x40 * i, FONTMAP + 0x200 + 0x40 * i
        lines += [text(key, f'$font{number}'), text(name, face), quad(TABLE + 0x10 + 0x40 * (i * 7 % 32), 2**64 - 1, 99, key | 1, name | 2)]
    if movie is None:
        lines += [quad(0xea8bc00, MOVIE + 0x100), f'mem {MOVIE + 0x11c:#x} 02000000', quad(MOVIE + 0x120, MOVIE + 0x200),
                  quad(MOVIE + 0x200, MOVIE + 0x300, MOVIE + 0x400), quad(MOVIE + 0x400 + 0x1348, MOVIE + 0x2000), quad(MOVIE + 0x20c0, MOVIE)]
    return '\n'.join(lines)


def finish():
    import shutil
    shutil.rmtree(WORK)             # made by this test; kept when a check fails
    print(f'\nPASS: {checks} checks')
