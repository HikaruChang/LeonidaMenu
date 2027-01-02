#!/usr/bin/env python3
"""What is changed in the loader, and the fonts of the menu's theme."""
import re
import shutil

from common import B, BOX, LIBRARIES, MOVIES, ORIGINAL, ROOT, THEME, WORK, Run, check, finish, fonts, image, struct, words

new = B.build_loader(ORIGINAL)
print('-- the file --')
old_loads, new_loads = B.headers(ORIGINAL), B.headers(new)
check(new_loads[:len(old_loads)] == old_loads and len(new_loads) == len(old_loads) + 1, 'the original segments are where they were, one is added')
added = new_loads[-1]
end = max(h[3] + h[6] for h in old_loads if h[0] == 1)
check(added[0] == 1 and added[3] >= end and added[5] == added[6] and not added[2] % 0x4000, 'the new one is behind them and has no memory outside the file')
places = {B.OFFSET + a: len(bytes.fromhex(old)) for _, _, patches in B.PROGRAMS.values() for a, (old, _, _) in patches.items()}
start = struct.unpack_from('<Q', ORIGINAL, 32)[0]
allowed = set(range(40, 48)) | set(range(56, 58)) | set(range(60, 62)) | set(range(start + 56 * len(old_loads), start + 56 * len(new_loads)))
allowed |= {at + i for at, n in places.items() for i in range(n)}
differ = {i for at in range(0, len(ORIGINAL), 4096) if ORIGINAL[at:at + 4096] != new[at:at + 4096] for i in range(at, min(at + 4096, len(ORIGINAL))) if ORIGINAL[i] != new[i]}
check(differ <= allowed and len(places) == 10, f'of the original file only the headers and {len(places)} places are changed ({len(differ)} bytes)')
images = [m.start() for m in re.finditer(b'\x7fELF\x02\x01\x01', ORIGINAL)][1:]
check(len(images) == 3 and min(images) > max(places) + 16 and min(images) > max(differ), 'both menu images, with version, credits and seal, are behind the last change')
tag = ORIGINAL.index(b'LTAG', min(images))
check(new[tag:tag + 0x70] == ORIGINAL[tag:tag + 0x70], "the loader's tag for the menu images is the original one")
code = ORIGINAL[B.OFFSET:B.OFFSET + 0xef000]
twins = [[a for a, (_, _, t) in patches.items() if t == target] for _, _, patches in B.PROGRAMS.values() for target in ('game_found', 'read_language', 'helper_round', 'text_loaded', 'text_idle')]
check(all(len(t) == 1 for t in twins) and all(twins[i + 5][0] - twins[i][0] == (0x6cbc0 if i < 2 else 0x6cbbd) for i in range(5)),
      'each program has the five places, at the same distance')
NUMBERS = [numbers for _, numbers, _ in B.PROGRAMS.values()]
SYMBOLS = [symbols for symbols, _, _ in B.PROGRAMS.values()]
relocations, dynamic = {}, next(h for h in old_loads if h[0] == 2)
at, table = dynamic[2], {}
while (pair := struct.unpack_from('<QQ', ORIGINAL, at))[0]:
    table[pair[0]] = pair[1]
    at += 16
offset = lambda a: next(h[2] + a - h[3] for h in old_loads if h[0] == 1 and h[3] <= a < h[3] + h[5])
text = lambda a: ORIGINAL[offset(a):ORIGINAL.index(b'\0', offset(a))].decode()
for i in range(0, table[8], 24):
    where, info, _ = struct.unpack_from('<QQq', ORIGINAL, offset(table[7] + i))
    if info >> 32:
        relocations[where] = text(table[5] + struct.unpack_from('<I', ORIGINAL, offset(table[6] + 24 * (info >> 32)))[0])
POPUP = {'text_loaded': (b'\x48\x8d\x3d', 'Menu %s loaded. Open: %s.', 'Menu v0.8+lang1 by Hikaru loaded (original by AlexZero). Open: R3 + Right.'),
         'text_idle': (b'\x48\x8d\x05', 'Menu %s loaded, but options do nothing (another mod took the script hook). Open: %s.',
                       'Menu v0.8+lang1 by Hikaru loaded (original by AlexZero), but options do nothing (another mod took the script hook). Open: R3 + Right.')}


def pointed(data, address, start):
    """The text a 7-byte lea at address points to."""
    assert data[B.OFFSET + address:][:3] == start
    a = address + 7 + struct.unpack_from('<i', data, B.OFFSET + address + 3)[0]
    at = next(h[2] + a - h[3] for h in B.headers(data) if h[0] == 1 and h[3] <= a < h[3] + h[5])
    return bytes(data[at:data.index(b'\0', at)]).decode()


for version, (_, _, patches) in B.PROGRAMS.items():
    for target, (start, was, now) in POPUP.items():
        (a,) = [a for a, (_, _, t) in patches.items() if t == target]
        check(pointed(ORIGINAL, a, start) == was and pointed(new, a, start).count('%') == 2 and pointed(new, a, start) % ('v0.8', 'R3 + Right') == now,
              f"{version}: the loader's message says \"{now[:57]} ...\"")
WANT = {'libc_errno': '__error', 'libc_lock': 'pthread_mutex_lock', 'libc_unlock': 'pthread_mutex_unlock'}
check(all(relocations[a] == WANT.get(n, n[5:]) for n, a in B.COMMON.items() if n.startswith('libc_')), 'every libc function we use is the one with that name')


def menu_writes(offset):
    """Both places of the menu: 'lock or [REDRAW], edi; inc [REDRAWS]; ret', from the menu's own code."""
    phoff, = struct.unpack_from('<Q', ORIGINAL, offset + 32)
    q, v, fs = next((h[2], h[3], h[5]) for h in (struct.unpack_from('<IIQQQQQQ', ORIGINAL, offset + phoff + 56 * i) for i in range(8)) if h[0] == 1 and h[1] & 1)
    c = ORIGINAL[offset + q:offset + q + fs]
    (m,) = re.finditer(rb'\xf0\x09\x3d(....)\xff\x05(....)\xc3', c, re.S)
    return [B.MENU + v + m.start() + n + struct.unpack('<i', m[i])[0] for i, n in ((1, 7), (2, 13))]


check([menu_writes(images[i]) for i in (0, 1)] == [[n['REDRAW'], n['REDRAWS']] for n in NUMBERS], "the places for drawing again are the ones each menu's own code uses")
for (version, (_, numbers, _)), (lo, hi) in zip(B.PROGRAMS.items(), ((0xc000, 0x79000), (0x79000, 0xef000))):
    here = [m.start() for m in re.finditer(re.escape(b'\xbe' + struct.pack('<I', numbers['MOVIES'])), code)]
    check(here and all(lo <= a < hi for a in here), f'{version}: the list of movies is the one this program uses itself')

print('\n-- fonts of the theme --')
five = lambda *v: words(THEME + 8, *v)
START = words(THEME, 0x4d485454, 0x101d4, 25, 30, 30, 26, 30)
STEPS = [((26, 30, 30, 26, 30), (13, 12, 12, 12, 13)),      # a theme of the menu
         ((23, 0, 7, 12, 31), (23, 0, 12, 12, 13)),         # its own choice where possible, never a number that does not exist
         ((24, 30, 11, 13, 13), (27, 27, 11, 13, 13)),      # one step up from 23, one step down from 0
         ((26, 28, 10, 14, 13), (23, 0, 1, 14, 13)),        # one step down from 27, up from 27, down from 11 (3 and 7 are no text fonts)
         ((16, 17, 18, 20, 21), (16, 17, 18, 20, 21))]
WANTED = [(13, 12, 12, 12, 13)] + [after for asked, after in STEPS if asked != after]


def play(program, code='zh-Hans', files=None, loader=None, more='', theme=START, redraws=0xa1):
    return Run(loader or NEW, program, '\n'.join((fonts(*LIBRARIES[code], program), theme, words(NUMBERS[program]['REDRAWS'], redraws), more, 'language 1\nfound\nread 80000\nround 3',
               *(five(*asked) + '\nround 3' for asked, _ in STEPS))), files)


NEW, OLD = image('new.elf', new), image('old.elf', ORIGINAL)
themes = lambda r: [struct.unpack('<5I', d) for _, a, d in r.writes if a == THEME + 8]
for p, version in enumerate(B.PROGRAMS):
    for name, how, more in (('kernel', 'WRITE', ''), ('ps5debug', 'DEBUG-WRITE', 'kernel 0')):
        r = play(p, more=more)
        check(themes(r) == WANTED and {k for k, _, _ in r.writes} == {how},
              f'{version}, {name}: every font without the letters is replaced, also after a change in the menu, nothing else')
        check([(a, d) for _, a, d in r.writes if a != THEME + 8] == [x for i in range(len(WANTED)) for x in (
              (NUMBERS[p]['REDRAW'], struct.pack('<I', 0x1f)), (NUMBERS[p]['REDRAWS'], struct.pack('<I', 0xa1 + 0x10000 * (i + 1))))],
              f'{version}, {name}: after each the menu is told to draw again')
        check('theme fonts 25 30 30 26 30 have no letters' in r.log, f'{version}, {name}: written to the log')
    lang = '/data/leonida/lang/'
    for name, r in {'Latin game': play(p, None), 'English text': play(p, files={lang + 'lang.txt': b'en'}), 'German text': play(p, files={lang + 'lang.txt': b'de'}),
                    'no theme yet': play(p, theme=words(THEME, 0, 0)), 'game gone': play(p, more='unreachable'),
                    'theme not readable': play(p, more=f'bad {THEME:#x} 8')}.items():
        check(not r.writes and 'polls 18' in r.end, f'{version}, {name}: nothing is written to the game')
    r = play(p, files={lang + 'language.json': b'{"Vehicle": "X"}'})
    check(themes(r) == WANTED, f'{version}: an own language.json in a Chinese game gets the fonts too')
    r = play(p, loader=OLD, files={lang + 'language.json': b'{"Vehicle": "X"}'})
    check(not r.writes and 'polls 18' in r.end and 'LANGUAGE 0' in '\n'.join(r.lines), f'RED: {version}: 0.8 itself keeps the Latin fonts')

print('\n-- RED: broken on purpose --')
patches = [list(x) for _, _, x in B.PROGRAMS.values()]
for p, version in enumerate(B.PROGRAMS):
    found, read, poll, loaded, idle = patches[p]
    kept = B.build_loader(ORIGINAL, skip=[loaded, idle])
    check([pointed(kept, a, s) for a, (s, _, _) in zip((loaded, idle), POPUP.values())] == [w for _, w, _ in POPUP.values()], f'{version}: without the last two changes the message is the old one')
    r = play(p, loader=image(f'no_poll{p}.elf', B.build_loader(ORIGINAL, skip=[poll])))
    check('zh-Hans, built in' in r.log and not r.writes, f'{version}: without the change in the helper the fonts stay')
    r = play(p, loader=image(f'no_read{p}.elf', B.build_loader(ORIGINAL, skip=[read])))
    check('LANGUAGE -2 0' in r.lines and 'built in by' in r.log, f'{version}: without the change in the reader there is no language')
    r = play(p, loader=image(f'no_found{p}.elf', B.build_loader(ORIGINAL, skip=[found])))
    check('this is LeonidaLoader with' not in r.log, f'{version}: without the change at the log line 0.8+lang1 is not in the log')


def variant(name, *changes):
    folder = WORK / name
    shutil.copytree(ROOT / 'src', folder)
    for file, before, after in changes:
        source = (folder / file).read_text()
        assert source.count(before) == 1, before
        (folder / file).write_text(source.replace(before, after))
    return image(f'{name}.elf', B.build_loader(ORIGINAL, source=folder))


broken = variant('no_slide', ('fonts.c', 'follow(game_base + MOVIES, 0)', 'follow(MOVIES, 0)'))
check(all('font table of the game was not found' in r.log and 'language: en, built in' in r.log for r in (play(p, loader=broken) for p in (0, 1))), 'without the slide of the game the fonts are not found')
broken = variant('no_mask', ('fonts.c', '  game_write(REDRAW, &all, 4);\n', '  (void)all;\n'))
check(all(NUMBERS[p]['REDRAW'] not in [a for _, a, _ in play(p, loader=broken).writes] for p in (0, 1)), 'without the first write the check for drawing again fails')
nothing = 'language.c', 'if (l->size >= size) return -NO_FILE;', 'if (size) return -NO_FILE;'
for p in (0, 1):
    r = play(p, loader=variant(f'nothing{p}', nothing))
    check('LANGUAGE -2 0' in r.lines and r.end.split()[4] == r.end.split()[6], 'no text at all: the answer for a missing file, the buffer is freed')
    r = play(p, loader=variant(f'leak{p}', nothing, ('patches.S', '        call qword ptr [rip + libc_free]\n', '')))
    check('LANGUAGE -2 0' in r.lines and r.end.split()[4] != r.end.split()[6], 'a buffer that is not freed is noticed')
try:
    variant('absolute', ('language.c', 'shared.announced = 1;', 'shared.announced = 1; static void *volatile p = &shared; (void)p;'))
    raise SystemExit('FAILED: an absolute address got through the build')
except SystemExit as error:
    check('absolute address' in str(error), 'an address that would not move with the loader stops the build')

finish()
