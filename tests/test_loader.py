#!/usr/bin/env python3
"""The loader as a whole, the script hook and the guards.

Everything runs the real machine code: the loader in tests/simulator.c, the
trampoline natively in tests/trampoline.c. Checks marked RED run a version that
is broken or incomplete on purpose and must see the difference."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile

from common import B, LIBRARIES, ORIGINAL, ROOT, WORK, Run, check, compile_simulator, finish, fonts, quad

CODE_LO, CODE_HI = 0x400000, 0x92cc000
IMAGE, CONTROL, PAGE = 0x9200400000, 0x9200000000, 0x4000
HEAP, ENTRY = IMAGE + 0x196ed8, IMAGE + 0x35f
SITE, SLOT, FUNCTION = 0x6f98edb, 0xa70cb90, 0x710f2d0
DATA_HOOKS = {0xa746878, 0xa626ec0, 0xa73b690}
LOADED, NOTHING = 'Menu 0.7.1+fix4 by Hikaru loaded (original by AlexZero). Open: R3 + Right.', 'Menu 0.7.1+fix4 loaded, but options do nothing'
as_before = lambda popup: popup.replace('Menu 0.7.1+fix4 by Hikaru loaded (original by AlexZero).', 'Menu v0.7.1 loaded.').replace('Menu 0.7.1+fix4 loaded, but', 'Menu v0.7.1 loaded, but')


def fingerprint(i):
    """Region i of the loader's own table: address and expected bytes."""
    entry = 0x99d3e0 + 24 * i
    address, length = struct.unpack_from('<QI', ORIGINAL, B.OFFSET + entry)
    rela = B.OFFSET + 0x210ee40
    target = next(struct.unpack_from('<q', ORIGINAL, o + 16)[0] for o in range(rela, rela + 0x4b918, 24)
                  if struct.unpack_from('<Q', ORIGINAL, o)[0] == entry + 16)
    return address, ORIGINAL[B.OFFSET + target:B.OFFSET + target + length]


def game(changes=None, *more, hidden=True):
    """Game 01.003.001 in story mode. hidden: code reads as zeros (FW 14.42)."""
    regions = {i: list(fingerprint(i)) for i in range(6)}
    if hidden:
        for i in (0, 1):
            regions[i][1] = bytes(len(regions[i][1]))
    for i, value in (changes or {}).items():
        regions[i][1] = value
    root, lst, h, m, v, s, t, w, x, y = [0xb2eee90] + [0x1200010000 + 0x10000 * i for i in range(9)]
    call = b'\xe8' + struct.pack('<i', 0x401040 - (SITE + 5))
    return '\n'.join([
        *(f'mem {a:#x} {b.hex()}' for a, b in regions.values()),
        *([] if hidden else [f'mem {SITE:#x} {call.hex()}']),
        quad(0xdff8000, 0x1154085400), quad(0x1154085400, 0xa700000), quad(0xea8bc00, root), f'mem {root + 0x1c:#x} 01000000',
        quad(root + 0x20, lst), quad(lst, h), quad(h + 0x1348, m), quad(m + 0xc0, v), quad(v + 0x48, s), quad(s + 0x68, t),
        f'mem {t:#x} {b"x,824569,y".hex()}', quad(v + 0x58, w), quad(w + 0xd8, x), quad(x, y), quad(y + 0xe0, 24),
        quad(0xa746878, 0x81fb871a0), quad(0xa626ec0, 0x1d4fbf0), quad(0xa73b690, 0x905b5f0), quad(SLOT, FUNCTION),
        'language 11', *more]) + '\n'


def variant(name, file, *changes):
    """A copy of src/ with changes in one file: old, new or several (old, new)."""
    if isinstance(changes[0], str): changes = [changes]
    source = WORK / name.replace(' ', '-')
    shutil.copytree(ROOT / 'src', source)
    text = (source / file).read_text()
    for old, new in changes:
        assert text.count(old) == 1, name
        text = text.replace(old, new)
    (source / file).write_text(text)
    return source


def trampoline(source=ROOT / 'src'):
    module, symbols = B.link_module(source)
    return module[symbols['trampoline'] - B.MODULE:symbols['trampoline_end'] - B.MODULE], symbols


def only_trampoline(source):
    """The same bytes as trampoline() without building the rest: for the broken variants."""
    with tempfile.TemporaryDirectory(dir=WORK) as folder:
        objects = B.compile_files(Path(folder), [source / 'trampoline.S'])
        subprocess.run([B.tool('llvm-objcopy'), '-O', 'binary', '-j', '.rodata.trampoline', objects[0], f'{folder}/code'], check=True)
        return Path(folder, 'code').read_bytes()


def run_trampoline(code):
    """fs:[0] cannot be used on a Mac: read the thread block from page + 0x3000. Rosetta cannot
    run code from a page that several threads write to: the lock moves up by one page, too."""
    fs = bytes.fromhex('64488b042500000000')
    assert code.count(fs) == 1
    at = code.index(fs)
    code = code.replace(fs, b'\x48\x8b\x05' + struct.pack('<i', 0x3000 - at - 7) + b'\x90\x90')
    for access in (b'\x87\x05', b'\xc7\x05', b'\xff\x05'):     # xchg [busy], eax; mov dword ptr [busy], 0; inc dword ptr [runs]
        for m in re.finditer(re.escape(access) + b'(....)', code, re.S):
            code = code[:m.start(1)] + struct.pack('<i', struct.unpack('<i', m[1])[0] + 0x4000) + code[m.end(1):]
    path = Path(tempfile.mkdtemp(dir=WORK)) / 'code'
    path.write_bytes(code.ljust(0x4000, b'\0'))
    return subprocess.run([WORK / 'trampoline', path], capture_output=True, text=True, timeout=60).stdout


without = lambda *names: [p for p in B.PATCHES if p[3] not in names]
subprocess.run(['clang', '-arch', 'x86_64', '-O1', str(ROOT / 'tests/trampoline.c'), '-o', str(WORK / 'trampoline')], check=True)
compile_simulator()
(code, symbols), new = trampoline(), B.build_loader(ORIGINAL)
CALL, JUMP = '        call thunk\n', '        jmp qword ptr [rip + original]\n'
# one mistake each, and what the native test has to say about it
broken = {
    'game function first': ('must come before the game function', (CALL, ''), (JUMP, '        call qword ptr [rip + original]\n        push rax\n        push rax\n        call thunk\n        pop rax\n        pop rax\n        ret\n')),
    'called, not jumped to': ("its caller's stack", (JUMP, '        call qword ptr [rip + original]\n        ret\n')),
    **{f'{x} lost': ('registers changed', (f'        pop {x}\n', '        pop rax\n')) for x in ('rdi', 'rsi', 'rdx', 'rcx', 'r8', 'r9', 'r10', 'r11')},
    'rax lost': ('registers changed', ('1:      pop rax\n', '1:      add rsp, 8\n')),
    **{f'xmm{i} lost': ('xmm registers changed', (f'        movaps xmm{i}, [rsp' + (f' + {16 * i:#x}' if i else '') + ']\n', '')) for i in range(8)},
    'stack not aligned': ('stack alignment', (CALL, '        push rax\n        call thunk\n        pop rax\n')),
    # without the check of an address the test itself crashes: no output at all
    'thread not checked': ('', ('        test rax, rax\n        jz 1f\n        mov rax, qword ptr [rax - 0x180]\n', '        mov rax, qword ptr [rax - 0x180]\n')),
    'context not checked': ('', ('        test rax, rax\n        jz 1f\n        cmp qword ptr [rax], CONTEXT\n', '        cmp qword ptr [rax], CONTEXT\n')),
    'script not checked': ('', ('        test rax, rax\n        jz 1f\n        cmp qword ptr [rax], SCRIPT\n', '        cmp qword ptr [rax], SCRIPT\n')),
    'kind of context not checked': ('menu calls', ('        cmp qword ptr [rax], CONTEXT\n        jne 1f\n', '')),
    'kind of script not checked': ('menu calls', ('        cmp qword ptr [rax], SCRIPT\n        jne 1f\n', '')),
    'handler not checked': ('menu calls', ('        cmp qword ptr [rax + HANDLER], 0\n        je 1f\n', '')),
    **{f'{name}, bar': (what, *changes) for name, what, *changes in (
        ('not kept off', 'must see the bar as taken', ('        lock cmpxchg byte ptr [rcx], dl\n        je 3f\n', '')),
        ('not put back', 'must be 0 again', ('        jz 5f\n', '        jmp 5f\n')),
        ('put back at once', 'must see the bar as taken', ('3:      mov [rsp + 0x80], rcx\n', '3:      mov [rsp + 0x80], rcx\n        test rcx, rcx\n        jz 6f\n        mov byte ptr [rcx], 0\n6:\n')),
        ('the game\'s taken away', "the game's own bar must stay", ('        je 3f\n', '        jmp 3f\n'), ('        mov eax, OURS                   /*', '        movzx eax, byte ptr [rcx]       /*')),
        ('put back over the game\'s', 'turned on meanwhile', ('        mov eax, OURS                   /*', '        movzx eax, byte ptr [rcx]       /*')),
        ('no object, not checked', 'must see the bar as taken', ('        jae 2f\n', '        jmp 2f\n')),
        ('alignment not checked', 'address not aligned', ('        test al, 7\n        jnz 2f\n', '')),
        ('wrong field', 'must see the bar as taken', ('.equ BAR, 0xe2', '.equ BAR, 0xe3')),
        ('wrong argument', 'argument or stack', ('[rax - 8]', '[rax]')),
        ('no lock', 'only one at a time', ('        test eax, eax\n        jnz 4f\n', '')),
        ('lock kept', 'free again', ('5:      mov dword ptr [rip + busy], 0\n', '5:\n')),
    )},
    'Master key left on': ('must find the option Master key off', ('        mov dword ptr [rax], 0\n', '')),
    'Master key off too late': ('must find the option Master key off', ('        mov dword ptr [rax], 0\n' + CALL, CALL + '        mov rax, qword ptr [rip + key]\n        mov dword ptr [rax], 0\n')),
    'Master key, more than the switch': ('only its switch', ('        mov dword ptr [rax], 0\n', '        mov qword ptr [rax], 0\n')),
    'other return address': ('return address the menu looks for', ('thunk:  push rax\n', 'thunk:  nop\n        push rax\n')),
}
OLD = 'firmware 12000001'
SCRIPT = f'script {SLOT:x} {HEAP:x}'
hide = f'poke {symbols["code_hidden"]:x} 01'
flip = lambda b: b[:-1] + bytes([b[-1] ^ 1])
other_mod = f'mem {SITE:#x} e911223344'
no_guards = B.build_loader(ORIGINAL, without('write_guard', 'protect_guard', 'direct_guard'))
jobs = {
    'fw1442': (new, game(None, SCRIPT)),
    'no script': (new, game()),
    'slot taken': (new, game(None, SCRIPT, quad(SLOT, 0x9200612345))),
    'slot not checked': (B.build_loader(ORIGINAL, source=variant('slot not checked', 'script_hook.c', ' || now != ORIGINAL', '')), game(None, SCRIPT, quad(SLOT, 0x9200612345))),
    'page lost': (new, game(None, SCRIPT, f'lose {PAGE:x}')),
    'slot lost': (new, game(None, SCRIPT, f'lose {SLOT:x}')),
    'readable': (new, game(None, OLD, hidden=False)), 'readable 0.7.1': (ORIGINAL, game(None, OLD, hidden=False)),
    'starting': (new, game(None, OLD)), 'starting 0.7.1': (ORIGINAL, game(None, OLD)),
    'other mod': (new, game(None, OLD, other_mod, hidden=False)), 'other mod 0.7.1': (ORIGINAL, game(None, OLD, other_mod, hidden=False)),
    'fw1442 0.7.1': (ORIGINAL, game()),
    'without hook': (B.build_loader(ORIGINAL, without('script_hook_or_not', 'site_unknown')), game(None, SCRIPT)),
    'not executable': (new, game(None, SCRIPT, 'noexec')),
    'refused': (new, game(None, SCRIPT, 'refuse 3')),
    'always refused': (new, game(None, SCRIPT, 'refuse 1000')),
    'refused, one try': (B.build_loader(ORIGINAL, source=variant('one try', 'patches.S', 'TRIES, 20', 'TRIES, 1')), game(None, SCRIPT, 'refuse 1')),
    'refused, other firmware': (new, game(None, OLD, 'refuse 1', hidden=False)),
    'refused, other firmware 0.7.1': (ORIGINAL, game(None, OLD, 'refuse 1', hidden=False)),
    'dropped': (new, game(None, SCRIPT, 'drop 2', 'refuse 1')),
    'dropped, no new connection': (B.build_loader(ORIGINAL, source=variant('no new connection', 'patches.S', '        call debugger_connect ', '        nop ')), game(None, SCRIPT, 'drop 1')),
    'second loader': (new, game(None, SCRIPT, 'gave-up')),
    'guard hidden': (new, hide, 'guard'), 'guard open': (new, '', 'guard'), 'guard 0.7.1': (ORIGINAL, '', 'guard'),
    'guard none': (no_guards, hide, 'guard'),
}
# The menu, played by the scenario: it sets up its theme, asks for its language, then the user changes fonts.
BOX, WORDS, MOVIE = 0x8000, 0x1400000000, 0x1200040000
THEME, REQUEST, REDRAW, VERSION = BOX + 0xf008, BOX + 0xf800 + 0x450, IMAGE + 0x196a9c, IMAGE + 0x196ec4
five = lambda *v: struct.pack('<5I', *v).hex()
event = lambda ms, address, data: f'at {ms} {address:#x} {data}'
PLAY = [event(4900, THEME - 8, struct.pack('<II', 0x4d485454, 0x101d4).hex() + five(25, 30, 30, 26, 30)), event(4900, VERSION, 'a1000000'),
        event(5000, WORDS, b'LAG1'.hex()), event(5000, REQUEST, struct.pack('<4sIIIQI', b'HOF1', 5, 2, 0, WORDS, 0x80000).hex())]
STEPS = [((26, 30, 30, 26, 30), (13, 12, 12, 12, 13)),      # a theme of the menu
         ((23, 0, 7, 12, 31), (23, 0, 12, 12, 13)),         # its own choice where possible, never a number that does not exist
         ((24, 30, 11, 13, 13), (27, 27, 11, 13, 13)),      # one step up from 23, one step down from 0
         ((26, 28, 10, 14, 13), (23, 0, 1, 14, 13)),        # one step down from 27, up from 27, down from 11 (3 and 7 are no text fonts)
         ((16, 17, 18, 20, 21), (16, 17, 18, 20, 21))]
PLAY += [event(8000 + 3000 * i, THEME, five(*asked)) for i, (asked, _) in enumerate(STEPS)]
# The menu sets its version switch: defaults, then twice its saved settings, much later the user.
LAYOUT, SWITCH = CONTROL + 0x860, CONTROL + 0x89c
START = [event(4900, SWITCH, '01000000'), event(4900, LAYOUT, b'LAY2'.hex()), event(5300, SWITCH, '01000000'), event(6000, SWITCH, '01000000')]
play = lambda code, *more, **k: game(None, SCRIPT, fonts(*LIBRARIES[code], MOVIE), *PLAY, *more, **k)
jobs['version'] = new, game(None, SCRIPT, *START)
jobs['version, user'] = new, game(None, SCRIPT, *START, event(12000, SWITCH, '01000000'))
jobs['version, other firmware'] = new, game(None, OLD, *START, hidden=False)
jobs['version, off'] = new, game(None, SCRIPT, event(4900, LAYOUT, b'LAY2'.hex()))
jobs['version, one look'] = B.build_loader(ORIGINAL, source=variant('one look', 'version.c', 'CALM        8', 'CALM        1')), game(None, SCRIPT, *START)
jobs['chinese'] = new, play('zh-Hans')
jobs['chinese, other firmware'] = new, play('zh-Hans', OLD, hidden=False)
jobs['latin'] = new, play(None)
jobs['chinese without poll'] = B.build_loader(ORIGINAL, without('helper_round')), play('zh-Hans')
jobs['english text'] = new, play('zh-Hans'), 'main', 60, {'/data/leonida/lang/lang.txt': b'en'}
jobs['own text'] = new, play('zh-Hans'), 'main', 60, {'/data/leonida/lang/language.json': b'{"Vehicle": "MY VEHICLE"}'}
jobs['no theme yet'] = new, play('zh-Hans').replace(struct.pack('<I', 0x4d485454).hex(), '00000000')
for i in range(2, 6):
    jobs['zero', i] = new, game({i: bytes(len(fingerprint(i)[1]))})
    jobs['flip', i] = new, game({i: flip(fingerprint(i)[1])})
for i in range(2):
    jobs['flip', i] = new, game({i: flip(fingerprint(i)[1])})
with ThreadPoolExecutor(12) as pool:
    results = {k: pool.submit(lambda k, v: run_trampoline(only_trampoline(variant(k, 'trampoline.S', *v[1:]))), k, v) for k, v in broken.items()}
    done = dict(zip(jobs, pool.map(lambda j: Run(*j), jobs.values())))
in_code = lambda r: [o for o in r.ops if o[0] != 'ALLOC' and o[1] < CODE_HI and o[1] + o[2] > CODE_LO]
writes = lambda r: {o[1] for o in r.ops if o[0] == 'WRITE'}
# without the helper's periodic reports to the menu, whose number depends on timing
simple = lambda r: sorted(o[:3] for o in r.ops if not (o[0] == 'DIRECT-WRITE' and 0x17800 <= o[1] < 0x18000))
# the simulated controller library is unknown to the loader: one warning in every run
warnings = lambda r: int((re.search(r'(\d+) warnings', r.log) or [0, 0])[1]) - 1

print('-- the file --')
loads = [h for h in B.headers(new) if h[0] == 1]
check(all(a[3] + a[6] <= b[3] for a, b in zip(loads, loads[1:])) and loads[-1][3] == B.MODULE, 'the new segment lies behind the others')
patched = [(B.OFFSET + a, B.OFFSET + a + len(bytes.fromhex(old))) for a, old, *_ in B.PATCHES]
header = [(40, 48), (56, 58), (60, 62), (64 + 56 * 4, 64 + 56 * 5)]
changed = [i for i in range(len(ORIGINAL)) if new[i] != ORIGINAL[i]]
check(all(any(a <= i < b for a, b in patched + header) for i in changed), f'the original bytes changed only at the {len(patched)} listed places and in the header')
at = ORIGINAL.index(b'\x7fELF', 4)
check(all(i < at or i >= len(ORIGINAL) for i in changed if i > 0x8f0000), 'nothing behind the loader\'s own code changed, so the menu image is untouched')

# what the trampoline relies on: the search for the wheel, how its result is used, and
# "cmp byte ptr [r12 + 0xe2], 0; jne (leave out the bar)" in front of the only place that turns it on
MENU_CODE = 0xa6b160 + 0x1000
for address, code_there in {0xe8f5e: '488d3d33fe0b00be9c63e9aae9dd000000', 0x1fc05: 'e854930c0031db4885c074134883c0f8b9c03cf9084889c7ffd14989c4eb03',
                            0x20146: '4180bc24e2000000000f85a0030000', 0x20165: 'c6055c8c180001',
                            0x784e: '833df37c190000740d833dd2f5180000'}.items():
    code_there = bytes.fromhex(code_there)
    check(new[MENU_CODE + address:][:len(code_there)] == code_there, f'the menu has the expected code at {address:#x}')
# the menu's list of options: name, switch
name, switch = struct.unpack_from('<2Q', new, MENU_CODE - 0x1000 + 0x116ed8)
check(switch == 0x19f548 and new[MENU_CODE + name:].startswith(b'Master key (unlock doors)\0'), 'the switch belongs to the option "Master key (unlock doors)"')

print('\n-- trampoline --')
said = run_trampoline(code)
check(only_trampoline(ROOT / 'src') == code, 'the broken variants below are built like the real one')
check(said == 'PASS\n', 'the menu comes first and only in a script of the older kind that has a handler, then the game function with its arguments, stack and caller unchanged ' + said.strip())
for name, result in results.items():
    said = result.result()
    check((said.endswith('FAILED\n') and broken[name][0] in said) if broken[name][0] else said == '', f'RED: noticed: {name}')

print('\n-- FW 14.42: game code reads as zeros --')
r = done['fw1442']
check(any(LOADED in p for p in r.popups) and not any('nothing' in p for p in r.popups), 'popup: ' + LOADED)
check('0.7.1+fix4 additions by Hikaru (i@rua.moe), menu v0.7.1' in r.log and 'fingerprint ok (4 regions' in r.log
      and 'the game code cannot be read here' in r.log and 'the menu runs with the scripts of the older kind' in r.log, 'the log says what happened')
check('OPTIONS WILL DO NOTHING' not in r.log and warnings(r) == warnings(done['readable']) == 0, 'no false warning')
check(('WRITE', SLOT, 8, struct.pack('<Q', PAGE + 0x70).hex()) in r.ops, 'the function table of the older scripts points to the trampoline')
written = bytes.fromhex(next(o[3] for o in r.ops if o[:2] == ('WRITE', PAGE)))
check(struct.unpack_from('<5Q', written, 0x40) == (ENTRY, FUNCTION, IMAGE + 0xe8f5e, 0x8f93cc0, IMAGE + 0x19f548) and written[:0x40] == code[:0x40]
      and written[0x68:] == code[0x68:] and 'progress bar in the radio wheel stays off' in r.log and 'so does the option "Master key (unlock doors)"' in r.log,
      'the trampoline knows the menu, the game function, the radio wheel and the option "Master key"')
check(sum(o[1] < PAGE + len(code) and o[1] + o[2] > PAGE for o in r.ops if 'WRITE' in o[0]) == 1, 'nothing else is written over the trampoline')
asked = next(i for i, x in enumerate(r.lines) if 'libSceSystemService' in x)
check('console language 11 -> zh-Hans' in r.log and asked < next(i for i, x in enumerate(r.lines) if x.startswith('ALLOC')),
      'the console is asked for its language before anything in the game changes')
order = [o[1] for o in r.ops if o[0] == 'WRITE']
check(max(order.index(s) for s in DATA_HOOKS) < order.index(PAGE) < order.index(SLOT), 'the script hook comes last, the trampoline before the pointer')
check(not in_code(r), 'game code is neither written nor given other rights')
own = [(a, a + n) for k, a, n, _ in r.ops if k == 'ALLOC']
outside = {(k, a) for k, a, n, _ in r.ops if not any(s <= a and a + n <= e for s, e in own)}
check(outside == {('WRITE', a) for a in DATA_HOOKS | {SLOT}}, 'outside its own memory only the four pointers are written')
check(LOADED in ' '.join(done['no script'].popups) and 'no script call yet' in done['no script'].log, 'game paused: loads, and says that the menu starts later')
for name, text in {'slot taken': 'holds 0x9200612345', 'page lost': 'could not write the trampoline', 'slot lost': 'FAILED'}.items():
    r = done[name]
    check(text in r.log and any(NOTHING in p for p in r.popups) and warnings(r) == 1, f'{name}: reported, not shown as working')
check(all(SLOT not in writes(done[k]) for k in ('slot taken', 'page lost')), 'slot taken or page lost: the pointer is not touched')
check(any(o[1] == SLOT for o in done['slot not checked'].ops), 'RED: without the check of the pointer it is replaced all the same')
check([o[3] for o in done['slot lost'].ops if o[1] == SLOT][-1] == struct.pack('<Q', FUNCTION).hex(), 'slot lost: the original pointer is put back')
r = done['not executable']
check(r.end == 'END exit 14' and not writes(r) & (DATA_HOOKS | {SLOT}), 'memory without execute right: nothing is hooked')
check('game is starting' in done['fw1442 0.7.1'].log and not done['fw1442 0.7.1'].ops, 'RED: 0.7.1 waits forever here')
asked = lambda r: sum(x.startswith(('REFUSED', 'DROPPED')) for x in r.lines)
r = done['refused']
check(asked(r) == 3 and simple(r) == simple(done['fw1442']) and any(LOADED in p for p in r.popups) and warnings(r) == 0
      and 'try 3 to change the rights of 0x9200400000 failed (refused)' in r.log and 'try 4' not in r.log, 'ps5debug refuses three times: asked again, then the same as without')
r = done['always refused']
kept = [x.split()[1] for x in r.lines if x.startswith('MAP')]
check(asked(r) == 20 and r.end == 'END exit 14' and not writes(r) & (DATA_HOOKS | {SLOT}) and f'{IMAGE:#x}' not in kept
      and 'try 20 to' in r.log, 'always refused: gives up after 20 tries, nothing is hooked, the image is freed')
check(done['refused, one try'].end == 'END exit 14', 'RED: with a single try one refusal ends the loader')
r = done['dropped']
check(asked(r) == 3 and simple(r) == simple(done['fw1442']) and any(LOADED in p for p in r.popups) and warnings(r) == 0
      and r.log.count('failed (connection lost)') == 2 and r.log.count('failed (refused)') == 1, 'ps5debug hangs up twice: connects and asks again, then the same as without')
check(done['dropped, no new connection'].end == 'END exit 14', 'RED: without a new connection the loader ends')
r = done['second loader']
control = lambda r: [o for o in simple(r) if o[:2] == ('ALLOC', CONTROL)]
check('(reused)' in r.log and any(LOADED in p for p in r.popups) and warnings(r) == 0 and control(done['fw1442']) and not control(r)
      and simple(r) == [o for o in simple(done['fw1442']) if o not in control(done['fw1442'])],
      'sent again after a loader that gave up: loads into the pages that were left, otherwise the same')
r = done['without hook']
check(any(NOTHING in p for p in r.popups) and SLOT not in writes(r), 'RED: without the new hook the options do nothing')

print('\n-- every other firmware: same as 0.7.1 --')
for name in ('readable', 'other mod'):
    a, b = done[name], done[name + ' 0.7.1']
    check(simple(a) == simple(b) and in_code(a) == in_code(b) and [as_before(p) for p in a.popups] == b.popups and a.end == b.end, f'{name}: the same {len(simple(a))} requests and popups as 0.7.1'  # except the name
          )
    check('fingerprint ok (6 regions' in a.log and SLOT not in writes(a), f'{name}: six regions compared, the new hook is not used')
a, b = done['refused, other firmware'], done['refused, other firmware 0.7.1']
check(asked(a) == asked(b) == 1 and simple(a) == simple(b) and a.end == b.end == 'END exit 14', 'a refused change of rights ends the loader as in 0.7.1')
a, b = done['starting'], done['starting 0.7.1']
check(not a.ops and not b.ops and 'game is starting' in a.log and a.end == b.end, 'zeros on FW 12.00 still mean "the game is starting": waits')
check(in_code(done['readable']) and any(LOADED in p for p in done['readable'].popups), 'readable: the author\'s script hook in game code is still used')
check('OPTIONS WILL DO NOTHING' in done['other mod'].log and any(NOTHING in p for p in done['other mod'].popups), 'other mod: still reported')

print('\n-- fonts of the theme --')
themes = lambda r: [struct.unpack('<5I', bytes.fromhex(o[3])) for o in r.ops if o[0] == 'DIRECT-WRITE' and o[1] == THEME]
want = [(13, 12, 12, 12, 13)] + [after for asked, after in STEPS if asked != after]
for name in ('chinese', 'chinese, other firmware', 'own text'):
    r = done[name]
    check(themes(r) == want, f'{name}: every font without the letters is replaced, also after a change in the menu, nothing else')
    others = [o for o in r.ops if o[0] == 'DIRECT-WRITE' and IMAGE <= o[1] < IMAGE + 0x1b8000]
    check(others == [x for i in range(len(want)) for x in (('DIRECT-WRITE', REDRAW, 4, '1f000000'),
          ('DIRECT-WRITE', VERSION, 4, struct.pack('<I', 0xa1 + 0x10000 * (i + 1)).hex()))], f'{name}: after each the menu is told to draw again')
    check(f'theme fonts 25 30 30 26 30 have no letters' in r.log and warnings(r) == 0, f'{name}: written to the log')
check('language: zh-Hans, built in' in done['chinese'].log and '80000: ' not in done['chinese'].log and 'bytes, ok 0' in done['chinese'].log,
      'the menu\'s request for its language is answered')
for name in ('latin', 'english text', 'no theme yet', 'fw1442'):
    check(not themes(done[name]), f'{name}: the theme is left alone')
check(not themes(done['chinese without poll']) and 'zh-Hans, built in' in done['chinese without poll'].log, 'RED: without the new part Chinese text keeps the Latin fonts')

print('\n-- version text of the menu --')


def switch(run):
    """The switch at the end, and how often the loader wrote it."""
    value, count = 0, 0
    for word in (line.split() for line in run.lines):
        if word[:2] == ['EVENT', f'{SWITCH:#x}']:
            value = 1
        elif word[:2] == ['DIRECT-WRITE', f'{SWITCH:#x}']:
            value, count = int.from_bytes(bytes.fromhex(word[3]), 'little'), count + 1
    return value, count


for name in ('version', 'version, other firmware'):
    check(switch(done[name]) == (0, 3), f'{name}: off, also after the menu has loaded its saved settings')
check(switch(done['version, user']) == (1, 3), 'turned on by the user later: stays on')
check(switch(done['version, off']) == (0, 0) and switch(done['fw1442']) == (0, 0), 'already off, or menu not ready: nothing is written')
check(switch(done['version, one look'])[0] == 1, 'RED: with a single look the saved settings turn it on again')
check(not any('v0.7.1' in p for r in done.values() for p in r.popups if r.box and 'by Hikaru' in r.log), 'no popup gives only the version of the menu image')

print('\n-- wrong game --')
for i in range(2, 6):
    r = done['zero', i]
    check('fingerprint ok' not in r.log and not r.ops, f'data region {fingerprint(i)[0]:#x} reads as zeros: waits')
for i in range(6):
    r = done['flip', i]
    check('differs' in r.log and not r.ops and r.end == 'END exit 9', f'region {fingerprint(i)[0]:#x} one bit off: refused')

print('\n-- guards, called directly --')


def cases(run):
    result, case = {}, None
    for line in run.lines:
        word = line.split()
        if word[0] == 'CASE':
            case = result[line[5:]] = {'ops': [], 'ret': {}}
        elif word[0] == 'RET':
            case['ret'][word[1]] = int(word[2])
        elif word[0] in ('WRITE', 'PROTECT', 'DIRECT-WRITE') and case is not None:
            case['ops'].append(word[0])
    return result


hidden, open_, old, none = (cases(done['guard ' + n]) for n in ('hidden', 'open', '0.7.1', 'none'))
for case, got in hidden.items():
    if case == 'patcher':
        continue
    address, length = (int(x, 0) for x in case.split())
    refused = address + length >= 1 << 64 or (address < CODE_HI and address + length > CODE_LO)
    good = all(v == (-1 if refused else 0) for v in got['ret'].values()) and len(got['ops']) == (0 if refused else len(got['ret']))
    check(good, f'{address:#x}+{length}: {"refused" if refused else "sent"}')
check(hidden['patcher']['ret']['patcher'] == -1 and not hidden['patcher']['ops'], 'hidden code: "free space" full of zeros is not written')
check('WRITE' in none['patcher']['ops'], 'RED: without the guards it is')
real = [c for c in old if not c.startswith('0xfffffff')]
check(all(open_[c] == old[c] for c in real), 'readable code: all three functions work as in 0.7.1')

finish()
