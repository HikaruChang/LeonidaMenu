#!/usr/bin/env python3
"""Which language the menu gets: the loader's real reader and parser, in both programs."""
from concurrent.futures import ThreadPoolExecutor

from common import (B, BASE, FONTLIB, FONTMAP, LIBRARIES, MARKED, MOVIES, ORIGINAL, TABLE, Path, Run, check, finish, fnv1a, fonts, image, json, quad, shown,
                    sys, texts)

FOLDER = '/data/leonida/lang/'
new, old = image('new.elf', B.build_loader(ORIGINAL)), image('old.elf', ORIGINAL)
custom = {'Vehicle': 'MY VEHICLE', 'Player': 'MY PLAYER'}
mine = {fnv1a(k): v for k, v in custom.items()}
as_file = lambda d: json.dumps(d).encode()
CONSOLE = {0: 'ja', 1: None, 2: None, 4: 'de', 9: 'ko', 10: 'zh-Hant', 11: 'zh-Hans', 18: None, 30: None, -1: None, -2: None, -100: None}
CODES = ('en', *B.LANGUAGES)
TWICE = '\nread 80000\nread 100000'        # the menu and the online menu ask

jobs = {}


def job(*name, program, code='zh-Hans', console=1, files=None, more='', loader=new):
    jobs[(*name, program)] = loader, program, f'language {console}\nfound\n' + fonts(*LIBRARIES[code], program) + '\n' + more + TWICE, files


for p in (0, 1):
    for n in CONSOLE:
        job('console', n, program=p, code=None, console=n)
    for code in LIBRARIES:
        for n in (1, 10):
            job('game', code, n, program=p, code=code, console=n)
    for wanted in CODES:
        for code in LIBRARIES:
            job('setting', wanted, code, program=p, code=code, files={FOLDER + 'lang.txt': wanted.encode()})
    for name, raw in {'newline': b'  ja\r\n', 'mark': b'\xef\xbb\xbfzh_hant\n', 'upper': b'KO', 'two words': b'de please', 'auto': b'auto\n',
                      'english': b'en\n', 'unknown': b'klingon\n', 'prefix': b'zh\n', 'longer': b'dead\n', 'empty': b'', 'long': b'x' * 500}.items():
        job('text', name, program=p, files={FOLDER + 'lang.txt': raw})
    for name, files in {'file': {'language.json': as_file(custom)}, 'setting first': {'language.json': as_file(custom), 'lang.txt': b'de'},
                        'code': {'zh-Hans.json': as_file(custom)}, 'other code': {'ja.json': as_file(custom)},
                        'broken': {'language.json': b'{"a": '}, 'too large': {'language.json': b' ' * 0x200001}, 'empty': {'language.json': b''}}.items():
        job('own', name, program=p, files={FOLDER + k: v for k, v in files.items()})
    job('own', 'old place', program=p, files={'/data/leonida/language.json': as_file(custom)})
    job('own', 'english', program=p, code=None, files={FOLDER + 'en.json': as_file(custom)})
    # a table that is not what we expect must not be used, whatever the console says
    for name, line in {'no list': quad(MOVIES[p], 0), 'other object': quad(FONTMAP + 8, 0x16 << 32), 'other library': quad(FONTLIB + 8, 0x13 << 32),
                       'odd size': quad(TABLE, 24, 30), 'huge': quad(TABLE, 24, 2**32 - 1), 'empty': quad(TABLE, 0, 31), 'overfull': quad(TABLE, 33, 31),
                       'no texts': '\n'.join(quad(TABLE + 0x10 + 0x40 * i, 2**64 - 2) for i in range(32)),
                       'an unreadable table': f'bad {TABLE:#x} 1000', 'an unreadable list': f'bad {MOVIES[p]:#x} 8',
                       # RED: the address belongs to this version of the game and moves with it
                       'the list of the other version': quad(MOVIES[p], 0) + '\n' + quad(MOVIES[1 - p], 0x1300004100),
                       'the list without the slide': quad(MOVIES[p], 0) + '\n' + quad(MOVIES[p] - BASE, 0x1300004100)}.items():
        job('moved', name, program=p, console=11, more=line)
    job('moved name', program=p, more=quad(FONTLIB + 0x490, 0))
    # the game is somewhere else every time it is started
    job('other slide', program=p, more='\n'.join(('base 1d5a8000', quad(MOVIES[p] - BASE + 0x1d5a8000, 0x1300004100), quad(MOVIES[p], 0))))
    job('no memory', program=p, more='no-memory')
    job('debugger', program=p, more='kernel 0')
    job('before', program=p, files={FOLDER + 'language.json': as_file(custom)}, loader=old)
    job('before, none', program=p, loader=old)
SAMPLES = {'0.8 package': (B.ROOT / 'languages/template.json').read_bytes()}       # the same file
if len(sys.argv) > 2:
    SAMPLES['0.7.1 package'] = Path(sys.argv[2]).read_bytes()
for name, raw in SAMPLES.items():
    changed = raw.replace(b'"Vehicle": ""', b'"Vehicle": "V"', 1) if b'"Vehicle": ""' in raw else raw.replace(b'Fahrzeug', b'FAHRZEUG', 1)
    assert changed != raw
    job('sample', name, program=1, files={FOLDER + 'language.json': raw})
    job('sample changed', name, program=1, files={FOLDER + 'language.json': changed})
with ThreadPoolExecutor(6) as pool:
    done = dict(zip(jobs, pool.map(lambda j: Run(*j), jobs.values())))

built_in = {code: {fnv1a(k): v for k, v in shown(code).items()} for code in CODES}
NONE = ['LANGUAGE -2 0'] * 2                # what the original loader answers without a file
answers = lambda r: [x for x in r.lines if x.startswith('LANGUAGE')]
is_ = lambda r, code: [x.split()[1] for x in answers(r)] == ['0', '0'] and r.table(0) == r.table(1) == built_in[code]
english = lambda r: is_(r, 'en')
LETTERS = "the game's fonts have no letters for it"

print('-- the texts --')
check(all(len(built_in[c]) > 4900 for c in B.LANGUAGES), 'texts: ' + ', '.join(f'{c} {len(built_in[c])}' for c in B.LANGUAGES))
check(not any('Hikaru' in v or 'lang1' in v or 'fix4' in v for c in B.LANGUAGES for v in texts(c).values()), 'the files themselves name no version and no author')
check(all([v for v in built_in[c].values() if 'Hikaru' in v or 'lang1' in v] == [v for v in built_in[c].values() if v in MARKED[c]] and len(set(MARKED[c]) & set(built_in[c].values())) == 2
          for c in CODES) and len(built_in['en']) == 2, 'the version is in the title and in the message after loading, in all six languages, nowhere else')
AROUND = '~BLIP_EMOJI_FIRE~ ~b~Leonida Menu~b~ ~COLOR_BLUE~v0.8{}~INPUT_SCRIPT_RS~ + ~INPUT_SCRIPT_PAD_RIGHT~{}~n~~COLOR_GREY~Made By AlexZero'
longest = max(len(AROUND.format(MARKED[c][1], shown(c).get(' to open', ' to open')).encode()) for c in CODES)
check(longest < 222 < 480, f"the whole message is at most {longest} bytes: the author's name at its end is not cut off")
refused = {k[:2] for k, r in done.items() if "without the menu's name" in r.log}
check(refused == {('sample changed', '0.7.1 package')} & {k[:2] for k in done}, 'the parser of the loader rejects none of our texts (RED: it does reject some of the old German file)')

for p, version in enumerate(B.PROGRAMS):
    print(f'\n-- the program for game {version} --')
    get = lambda *name: done[(*name, p)]
    for code in LIBRARIES:
        for n in (1, 10):
            r = get('game', code, n)
            if code:
                check(is_(r, code) and f': {code}\n' in r.log and f'language: {code}, built in' in r.log, f'game in {code}, console {n}: {code}')
            else:
                check(english(r) and (LETTERS in r.log) == (n == 10), f'game with Latin letters, console {n}: English')
    for n, code in CONSOLE.items():
        r = get('console', n)
        check(is_(r, 'de' if code == 'de' else 'en') and (LETTERS in r.log) == (code not in (None, 'de')),
              f'console language {n}, game with Latin letters: {"de" if code == "de" else "English"}')
        check((f'console language {n} -> {code or "en"}' in r.log) == (n >= 0) and r.lines.count('LIBRARY libSceSystemService.sprx lock 1') == 1,
              f'console language {n}: asked once, with the kernel lock held, and written to the log')
    check('did not tell its language (error, 0x80a10003)' in get('console', -1).log and '(no function' in get('console', -2).log
          and '(no function' in get('console', -100).log, 'a console that does not answer is written to the log')
    for wanted in CODES:
        runs = {c: get('setting', wanted, c) for c in LIBRARIES}
        works = {c for c, r in runs.items() if not english(r)}
        check(works == {'en': set(), 'de': set(LIBRARIES)}.get(wanted, {wanted}) and all(is_(runs[c], wanted) for c in works)
              and all((LETTERS in r.log) == (wanted not in ('en', 'de') and c != wanted) for c, r in runs.items())
              and not any('LIBRARY' in x for r in runs.values() for x in r.lines),
              f'lang.txt "{wanted}": used when the game has the letters, without asking the console')
    for name in sorted({k[1] for k in jobs if k[0] == 'moved'}):
        r = get('moved', name)
        check(english(r) and 'font table of the game was not found' in r.log, f'game memory with {name}: English, no unreadable text')
    check(is_(get('moved name'), 'zh-Hans'), 'library name not readable: the name of the font decides')
    check(is_(get('other slide'), 'zh-Hans'), 'the game at another address: found')
    for name, code in {'newline': None, 'mark': None, 'upper': None, 'two words': 'de', 'auto': 'zh-Hans', 'unknown': 'zh-Hans',
                       'prefix': 'zh-Hans', 'longer': 'zh-Hans', 'empty': 'zh-Hans', 'long': 'zh-Hans', 'english': 'en'}.items():
        r = get('text', name)
        check(is_(r, code) if code else english(r) and f"language: {dict(newline='ja', mark='zh-Hant', upper='ko')[name]}: " in r.log,
              f'lang.txt with {name}: understood')
    check("lang.txt says 'klingon'" in get('text', 'unknown').log, 'an unknown word in lang.txt is written to the log')
    check(get('own', 'file').table() == mine == get('before').table(), 'own language.json: used as in 0.8')
    check(get('own', 'old place').table() == mine, 'own language.json in the old folder: still moved and used')
    check(is_(get('own', 'setting first'), 'de'), 'lang.txt wins over language.json')
    check(get('own', 'code').table() == mine and 'zh-Hans from /data/leonida/lang/zh-Hans.json' in get('own', 'code').log, 'zh-Hans.json replaces the built-in Chinese')
    check(is_(get('own', 'other code'), 'zh-Hans'), 'ja.json does not matter in a Chinese game')
    check(get('own', 'english').table() == mine, 'en.json works too')
    for name, answer, text in (('broken', -86, 'not valid JSON'), ('too large', -27, 'over 2097152 bytes')):
        check(answers(get('own', name)) == [f'LANGUAGE {answer} 0'] * 2 and text in get('own', name).log, f'a {name} own file is reported as before, not hidden')
    check(answers(get('own', 'empty'))[0].split()[1] != '0' and not english(get('own', 'empty')), 'an empty own file is an error as before')
    check(answers(get('no memory')) == ['LANGUAGE -12 0'] * 2, 'no memory for the file: the error the loader had for it')
    check(is_(get('debugger'), 'zh-Hans') and 'direct 1' in get('debugger').end and 'direct 0' in get('game', 'zh-Hans', 1).end,
          'game memory through ps5debug instead of the kernel: the same')
    check(answers(get('before, none')) == NONE and 'built in' not in get('before, none').log, 'RED: 0.8 itself has no texts of its own')
    check(get('game', 'zh-Hans', 1).log.count('this is LeonidaLoader with 0.8+lang1') == 1, 'loader.log tells once that this is 0.8+lang1')

print('\n-- files that only came with a package --')
for name in SAMPLES:
    check(is_(done['sample', name, 1], 'zh-Hans') and 'your own' not in done['sample', name, 1].log, f'{name}, untouched: the language of the game is used')
    check('your own language.json' in done['sample changed', name, 1].log and not is_(done['sample changed', name, 1], 'zh-Hans'), f'{name}, one word changed: it is used')
if len(SAMPLES) < 2:
    print('SKIPPED: the German language.json of the 0.7.1 package (second argument)')
for r in done.values():
    got = r.end.split()
    assert got[4] == got[6], r.end
check(True, f'the buffer of the file is freed every time ({len(done)} runs)')

finish()
