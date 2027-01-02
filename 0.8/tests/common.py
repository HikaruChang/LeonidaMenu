"""Shared by the tests: build variants and run them in the simulator (macOS only)."""
import importlib.util
import json
import os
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
if len(sys.argv) not in (2, 3):
    raise SystemExit(f'usage: {sys.argv[0]} path/to/LeonidaLoader_v0.8.elf [path/to/language.json of 0.7.1]')
ORIGINAL = Path(sys.argv[1]).read_bytes()
WORK = Path(tempfile.mkdtemp(prefix='leonida08-test-'))
checks = 0
BASE, BOX = 0x47b50000, 0x90013800
THEME = BOX - 0x800


def check(condition, text):
    global checks
    if not condition:
        raise SystemExit(f'FAILED: {text}\n(files kept in {WORK})')
    checks += 1
    print('ok  ', text)


subprocess.run(['clang', '-arch', 'x86_64', '-O1', '-w', '-o', str(WORK / 'simulator'), str(ROOT / 'tests/simulator.c')], check=True)


def image(name, data):
    (WORK / name).write_bytes(data)
    return WORK / name


class Run:
    def __init__(self, loader, program, scenario, files=None):
        self.box = Path(tempfile.mkdtemp(dir=WORK))
        (self.box / 'data/leonida/logs').mkdir(parents=True)
        for name, data in (files or {}).items():
            path = self.box / name.lstrip('/')
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        (self.box / 'scenario').write_text(scenario + '\n')
        done = subprocess.run([WORK / 'simulator', loader, self.box / 'scenario', self.box, str(program)],
                              capture_output=True, text=True, timeout=60)
        self.lines = done.stdout.splitlines()
        self.end = next((x for x in self.lines if x.startswith('END')), 'END none')
        log = self.box / 'data/leonida/logs/loader.log'
        self.log = log.read_text(errors='replace') if log.exists() else ''
        self.writes = [(k, int(a, 16), bytes.fromhex(d)) for k, a, d in re.findall(r'^(WRITE|DEBUG-WRITE) (0x\w+) \d+ (\w*)', done.stdout, re.M)]
        wrong = re.search(r'^(WRONG|CRASH|UNSUPPORTED|SYSCALL).*', done.stdout, re.M)
        assert not wrong and self.end != 'END none' and self.end.endswith('locked 0'), f'{wrong and wrong[0]}\n{done.stdout[-1500:]}{done.stderr[-500:]}'

    def table(self, i=0):
        """{hash: text} as the menu looks it up."""
        raw = (self.box / f'table{i}.bin').read_bytes()
        count, total = struct.unpack_from('<II', raw)
        rows = [struct.unpack_from('<II', raw, 8 + 8 * k) for k in range(count)]
        assert rows == sorted(rows) and len(raw) >= total
        return {h: raw[o:raw.index(b'\0', o)].decode() for h, o in rows}


def quad(address, *values):
    return f'mem {address:#x} {struct.pack(f"<{len(values)}Q", *values).hex()}'


def words(address, *values):
    return f'mem {address:#x} {struct.pack(f"<{len(values)}I", *values).hex()}'


# The font table of the game set to simplified Chinese, read on a console with 01.003.001.
LATIN = {7: 'gta_art_deco_gamer_condensed_bold', 19: 'pricedown', 24: 'gta_art_deco_currency_condensed_bold', 25: 'pricedown',
         26: 'rage_italic', 28: 'gta_art_deco_regular', 29: 'gta_art_deco_bold', 30: 'gta_art_deco_condensed_bold'}
CHINESE = {**{n: 'noto_sans_sc_regular' for n in (0, 1, 12, 15, 17, 27)}, 3: 'ideafonts_chunhei',
           **{n: 'noto_sans_sc_bold' for n in (11, 13, 14, 16, 18, 20, 21, 22, 23)}, **LATIN}
# Only this library name is known from a console; the faces of the others are not.
OTHER = {n: 'other_bold' if n in (13, 14) else 'other_regular' for n in CHINESE}
LIBRARIES = {'zh-Hans': ('gfxfontlib_chinese_simplified', CHINESE), 'zh-Hant': ('gfxfontlib_chinese_traditional', OTHER),
             'ja': ('gfxfontlib_japanese', OTHER), 'ko': ('gfxfontlib_korean', OTHER), None: ('gfxfontlib_efigs', OTHER)}
MOVIES = [numbers['MOVIES'] + BASE for _, numbers, _ in B.PROGRAMS.values()]
STATES, FONTLIB, FONTMAP, TABLE, MOVIE = (0x1300000000 + 0x1000 * i for i in range(5))


def fonts(library, table, program):
    """Scenario lines: the game's font table, reachable from a movie of its HUD,
    behind one that is not loaded."""
    text = lambda a, s: f'mem {a:#x} {(struct.pack("<QI", len(s), 1) + s.encode()).hex()}'
    lines = [quad(MOVIE + 0x88, STATES), quad(STATES + 0x58, FONTLIB, FONTMAP),
             quad(FONTLIB, 0xa62ba90, 0x14 << 32 | 1, FONTLIB + 0x100), quad(FONTLIB + 0x100, FONTLIB + 0x200),
             quad(FONTLIB + 0x200, FONTLIB + 0x300), quad(FONTLIB + 0x340, FONTLIB + 0x400), quad(FONTLIB + 0x490, FONTLIB + 0x600),
             f'mem {FONTLIB + 0x600:#x} {library.encode().hex()}00ff',
             quad(FONTMAP, 0xa62bb00, 0x17 << 32 | 1, FONTMAP + 0x100), quad(FONTMAP + 0x100, TABLE), quad(TABLE, len(table), 31),
             *(quad(TABLE + 0x10 + 0x40 * i, 2**64 - 2) for i in range(32))]
    for i, (number, face) in enumerate(table.items()):
        key, name = TABLE + 0x900 + 0x40 * i, FONTMAP + 0x200 + 0x40 * i
        lines += [text(key, f'$font{number}'), text(name, face), quad(TABLE + 0x10 + 0x40 * (i * 7 % 32), 2**64 - 1, 99, key | 1, name | 2)]
    lines += [quad(MOVIES[program], MOVIE + 0x100), f'mem {MOVIE + 0x11c:#x} 02000000', quad(MOVIE + 0x120, MOVIE + 0x200),
              quad(MOVIE + 0x200, MOVIE + 0x300, MOVIE + 0x400), quad(MOVIE + 0x400 + 0x1348, MOVIE + 0x2000), quad(MOVIE + 0x20c0, MOVIE)]
    return '\n'.join(lines)


def fnv1a(text):
    value = 0x811c9dc5
    for byte in text if isinstance(text, bytes) else text.encode():
        value = (value ^ byte) * 0x01000193 & 0xffffffff
    return value


# The two texts that tell the version, word by word.
MARKED = {
    'en': ('Main Menu - 0.8+lang1 by Hikaru', '~s~+lang1 by Hikaru loaded~n~Press '),
    'de': ('Hauptmenü - 0.8+lang1 by Hikaru', '~s~+lang1 by Hikaru geladen~n~Drücken Sie '),
    'ja': ('メインメニュー - 0.8+lang1 by Hikaru', '~s~+lang1 by Hikaru を読み込みました~n~次を押す: '),
    'ko': ('메인 메뉴 - 0.8+lang1 by Hikaru', '~s~+lang1 by Hikaru 불러옴~n~누르기: '),
    'zh-Hans': ('主菜单 - 0.8+lang1 by Hikaru', '~s~+lang1 by Hikaru 已加载~n~按下 '),
    'zh-Hant': ('主選單 - 0.8+lang1 by Hikaru', '~s~+lang1 by Hikaru 已載入~n~按下 ')}


def shown(code):
    """What the menu must get: the file's texts and the two above."""
    return {**(texts(code) if code != 'en' else {}), **dict(zip(('Main Menu', '~s~ loaded~n~Press '), MARKED[code]))}


def texts(code):
    return {k: v for k, v in json.loads((ROOT / f'languages/{code}.json').read_text()).items()
            if not k.startswith('_') and v and v != k}


def finish():
    import shutil
    shutil.rmtree(WORK)             # made by this test; kept when a check fails
    print(f'\nPASS: {checks} checks')
