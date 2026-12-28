#!/usr/bin/env python3
"""The language part: runs the loader's real reader and parser on every language."""
from concurrent.futures import ThreadPoolExecutor
import json
import struct
import sys
from pathlib import Path

from common import B, FONTLIB, FONTMAP, LIBRARIES, ORIGINAL, ROOT, TABLE, Run, check, compile_simulator, finish, fonts, quad
from check_languages import check_file, fnv1a, problems

FOLDER = '/data/leonida/lang/'


def texts(code):
    return {k: v for k, v in json.loads((ROOT / f'languages/{code}.json').read_text()).items()
            if not k.startswith('_') and v and v != k}


def table(run, i=0):
    """{hash: text} as the menu looks it up."""
    raw = (run.box / f'table{i}.bin').read_bytes()
    count, total = struct.unpack_from('<II', raw)
    rows = [struct.unpack_from('<II', raw, 8 + 8 * k) for k in range(count)]
    assert rows == sorted(rows) and len(raw) >= total
    return {h: raw[o:raw.index(b'\0', o)].decode() for h, o in rows}


def expect(code):
    return {fnv1a(k): v for k, v in texts(code).items()}


compile_simulator()
new = B.build_loader(ORIGINAL)
custom = {'Vehicle': 'MY VEHICLE', 'Player': 'MY PLAYER'}
as_file = lambda d: json.dumps(d).encode()
CONSOLE = {0: 'ja', 1: None, 2: None, 4: 'de', 9: 'ko', 10: 'zh-Hant', 11: 'zh-Hans', 18: None, 30: None, -1: None, -2: None, -100: None}
FONTS = {code: fonts(*v) for code, v in LIBRARIES.items()}
latin, chinese = FONTS[None], 'language 1\n' + FONTS['zh-Hans']        # an English console, the game in Chinese
setting = lambda text: {FOLDER + 'lang.txt': text.encode()}
jobs = {('console', n): dict(scenario=latin + (f'\nlanguage {n}' if n != -100 else '')) for n in CONSOLE}
for code in LIBRARIES:
    for n in (1, 10):
        jobs['game', code, n] = dict(scenario=f'language {n}\n' + FONTS[code])
    for wanted in B.LANGUAGES:
        jobs['setting', wanted, code] = dict(scenario=FONTS[code], files=setting(wanted))
for name, raw in {'newline': b'  ja\r\n', 'mark': b'\xef\xbb\xbfzh_hant\n', 'upper': b'KO', 'two words': b'de please',
                  'auto': b'auto\n', 'english': b'en\n', 'unknown': b'klingon\n', 'prefix': b'zh\n', 'longer': b'dead\n',
                  'empty': b'', 'long': b'x' * 500}.items():
    jobs['text', name] = dict(scenario=chinese, files={FOLDER + 'lang.txt': raw})
jobs['own', 'file'] = dict(scenario=chinese, files={FOLDER + 'language.json': as_file(custom)})
jobs['own', 'old place'] = dict(scenario=chinese, files={'/data/leonida/language.json': as_file(custom)})
jobs['own', 'setting first'] = dict(scenario=chinese, files={FOLDER + 'language.json': as_file(custom), FOLDER + 'lang.txt': b'de'})
jobs['own', 'code'] = dict(scenario=chinese, files={FOLDER + 'zh-Hans.json': as_file(custom)})
jobs['own', 'other code'] = dict(scenario=chinese, files={FOLDER + 'ja.json': as_file(custom)})
jobs['own', 'english'] = dict(scenario=latin + '\nlanguage 1', files={FOLDER + 'en.json': as_file(custom)})
jobs['own', 'broken'] = dict(scenario=chinese, files={FOLDER + 'language.json': b'{"a": '})
jobs['own', 'too large'] = dict(scenario=chinese, files={FOLDER + 'language.json': b' ' * 0x100001})
# a table that is not what we expect must not be used, whatever the console says
MOVED = {'no list': quad(0xea8bc00, 0), 'other object': quad(FONTMAP + 8, 0x16 << 32), 'other library': quad(FONTLIB + 8, 0x13 << 32),
         'odd size': quad(TABLE, 24, 30), 'huge': quad(TABLE, 24, 2**32 - 1), 'empty': quad(TABLE, 0, 31), 'overfull': quad(TABLE, 33, 31),
         'no texts': '\n'.join(quad(TABLE + 0x10 + 0x40 * i, 2**64 - 2) for i in range(32))}
for name, line in MOVED.items():
    jobs['moved', name] = dict(scenario='\n'.join(('language 11', FONTS['zh-Hans'], line)))
# names are looked for in both places: an unreadable library name leaves the font's
jobs['moved name'] = dict(scenario='\n'.join((chinese, quad(FONTLIB + 0x490, 0))))
with ThreadPoolExecutor(6) as pool:
    done = dict(zip(jobs, pool.map(lambda j: Run(new, mode='language', **j), jobs.values())))
    before = pool.submit(Run, ORIGINAL, mode='language', files={FOLDER + 'language.json': as_file(custom)}).result()
    none = pool.submit(Run, ORIGINAL, mode='language').result()

built_in = {code: expect(code) for code in B.LANGUAGES}
english = lambda r: table(r) == table(r, 1) == built_in['en']

print('-- the files --')
for code in (*B.LANGUAGES, 'template'):
    check(not check_file(ROOT / f'languages/{code}.json'), f'{code}.json follows all rules')
order = [[k for k in json.loads((ROOT / f'languages/{c}.json').read_text()) if not k.startswith('_')]
         for c in (*B.LANGUAGES, 'template') if c != 'en']
check(all(o == order[0] for o in order), f'all files have the same {len(order[0])} keys in the same order')
AFTER_LOADING = '~s~ loaded~n~Press '
check(all(texts(code)['Main Menu'].endswith(' - 0.7.1+fix4 by Hikaru') and texts(code)[AFTER_LOADING].startswith('~s~+fix4 by Hikaru ')
          for code in B.LANGUAGES) and list(texts('en')) == ['Main Menu', AFTER_LOADING] and {'Main Menu', AFTER_LOADING} <= set(order[0]),
      'the title of the main menu and the message after loading tell the version in every language, English changes nothing else')
MENU_IMAGE = slice(0xa6b160, 0xa6b160 + 1671624)
check(new[MENU_IMAGE] == ORIGINAL[MENU_IMAGE] and b'<i>v0.7.1</i>' in new[MENU_IMAGE] and new[MENU_IMAGE][:4] == b'\x7fELF',
      'the embedded menu, with its version and credits, is the original one')
for text, value, what in (('Vehicle', 'x' * 121, 'too long'), ('~b~Hi %s', 'Hi %s', 'code lost'), ('Jason is here', 'He is here', 'name lost'),
                          (' (off)', '(aus)', 'space lost'), ('Off', 'A\nus', 'control character'), ('Off', 'a > b', '> in a text')):
    check(problems(text, value), f'RED: the checker notices: {what}')

print('\n-- which language is used --')
LETTERS = "the game's fonts have no letters for it"
for code in LIBRARIES:
    for n in (1, 10):
        r = done['game', code, n]
        if code:
            check(table(r) == table(r, 1) == built_in[code] and f': {code}\n' in r.log and f'language: {code}, built in' in r.log,
                  f'game in {code}, console {n}: {code}, {len(built_in[code])} texts reach the menu')
        else:
            check(english(r) and (LETTERS in r.log) == (n == 10), f'game with Latin letters, console {n}: English')
for n, code in CONSOLE.items():
    r = done['console', n]
    if code == 'de':
        check(table(r) == built_in[code], f'console language {n}, game with Latin letters: {code}')
    else:
        check(english(r) and (LETTERS in r.log) == bool(code), f'console language {n}, game with Latin letters: English')
    check((f'console language {n} -> {code or "en"}' in r.log) == (n >= 0) and r.lines.count('LIBRARY libSceSystemService.sprx lock 1') == 1,
          f'console language {n}: asked once, with the kernel lock held, and written to the log')
check('did not tell its language (error, 0x80a10003)' in done['console', -1].log and '(no function' in done['console', -2].log
      and '(no function' in done['console', -100].log, 'a console that does not answer is written to the log')
for wanted in B.LANGUAGES:
    works = {code for code in LIBRARIES if wanted != 'en' and not english(done['setting', wanted, code])}
    check(works == {'en': set(), 'de': set(LIBRARIES)}.get(wanted, {wanted}) and all(table(done['setting', wanted, c]) == built_in[wanted] for c in works)
          and all((LETTERS in done['setting', wanted, c].log) == (wanted not in ('en', 'de') and c != wanted) for c in LIBRARIES)
          and not any('LIBRARY' in x for c in LIBRARIES for x in done['setting', wanted, c].lines),
          f'lang.txt "{wanted}": used when the game has the letters, without asking the console')
for name in MOVED:
    r = done['moved', name]
    check(english(r) and 'font table of the game was not found' in r.log and r.end == 'END language 0', f'game memory with {name}: English, no unreadable text')
check(table(done['moved name']) == built_in['zh-Hans'], 'library name not readable: the name of the font decides')
for name, code in {'newline': None, 'mark': None, 'upper': None, 'two words': 'de', 'auto': 'zh-Hans', 'unknown': 'zh-Hans',
                   'prefix': 'zh-Hans', 'longer': 'zh-Hans', 'empty': 'zh-Hans', 'long': 'zh-Hans'}.items():
    r = done['text', name]
    check(table(r) == built_in[code] if code else english(r) and f"language: {dict(newline='ja', mark='zh-Hant', upper='ko')[name]}: " in r.log,
          f'lang.txt with {name}: understood')
check(english(done['text', 'english']), 'lang.txt "en": English in a Chinese game')
check("lang.txt says 'klingon'" in done['text', 'unknown'].log, 'an unknown word in lang.txt is written to the log')

print('\n-- the German file of the 0.7.1 package is not an own file --')
sample = Path(sys.argv[1]).parent / 'data/leonida/language.json'
if sample.exists():
    raw = sample.read_bytes()
    changed = raw.replace(b'Fahrzeug', b'FAHRZEUG', 1)
    assert len(changed) == len(raw) and changed != raw
    a, b = (Run(new, chinese, 'language', files={FOLDER + 'language.json': x}) for x in (raw, changed))
    check(table(a) == built_in['zh-Hans'], 'untouched: the language of the game is used')
    check('your own language.json' in b.log and len(table(b)) > 3000 and table(b) != built_in['de'], 'one word changed: it is used')
else:
    print('SKIPPED: data/leonida/language.json is not next to the loader')

print('\n-- own files --')
mine = {fnv1a(k): v for k, v in custom.items()}
check(table(done['own', 'file']) == mine == table(before), 'own language.json: used as in 0.7.1')
check(table(done['own', 'old place']) == mine, 'own language.json in the old folder: still moved and used')
check(table(done['own', 'setting first']) == built_in['de'], 'lang.txt wins over language.json')
check(table(done['own', 'code']) == mine and 'zh-Hans from /data/leonida/lang/zh-Hans.json' in done['own', 'code'].log, 'zh-Hans.json replaces the built-in Chinese')
check(table(done['own', 'other code']) == built_in['zh-Hans'], 'ja.json does not matter in a Chinese game')
check(table(done['own', 'english']) == mine, 'en.json works too')
check('LANGUAGE -86 0' in done['own', 'broken'].lines and 'not valid JSON' in done['own', 'broken'].log, 'a broken own file is reported as before, not hidden')
check('LANGUAGE -27 0' in done['own', 'too large'].lines and 'over 1048576 bytes' in done['own', 'too large'].log, 'a too large own file is refused as before')
check(none.lines.count('LANGUAGE -2 0') == 2 and not (none.box / 'table0.bin').exists(), 'RED: 0.7.1 without a file has no texts of its own')
check(all(len(v.encode()) <= 120 for code in B.LANGUAGES for v in built_in[code].values())
      and not any("without the menu's name" in r.log for r in done.values()), 'the parser of the loader rejects none of our texts')

finish()
