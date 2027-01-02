#!/usr/bin/env python3
"""Build 0.8+lang1 from the original LeonidaLoader_v0.8.elf: the same loader with the
menu's languages built in.  Hikaru (i@rua.moe)

  python3 build.py path/to/LeonidaLoader_v0.8.elf [-o folder]

Needs Python 3.9+, clang, llvm-readelf and ld.lld (LLVM 15 or newer; set LLVM to
their folder if they are not in PATH). Nothing is sent to a console.

The new code (src/) and the languages are added as one more segment; five places in
each of the loader's two programs (one for each game version) lead to it. The embedded
menu images with their version, credits and seal stay byte for byte the same. Who changed
what is told by texts that can be translated: every language adds "0.8+lang1 by Hikaru" to
the title of the main menu and "+lang1 by Hikaru" to the message after loading.
"""
import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
NAME = '0.8+lang1'
ADDED = NAME[NAME.index('+'):]        # behind the menu's own version
OUTPUT = 'LeonidaLoader_v0.8_lang1.elf'
SHA256 = '82c8c1a32d545c7845594c3561317cbd27a6d206c98a32e7a3ea5b2d03a003f5'
LANGUAGES = ('de', 'ja', 'ko', 'zh-Hans', 'zh-Hant')        # English is the menu's own but for these two:
TITLE, LOADED = 'Main Menu', '~s~ loaded~n~Press '
OFFSET = 0x4000                     # file offset of address 0
MODULE = 0x5700000                  # behind the loader's last segment (ends at 0x56c4fc0)
MENU = 0x9200400000                 # the menu's image in the game

COMMON = {                          # the loader's SDK and its imports (global offset table)
    'sdk_dlopen': 0x73980, 'sdk_dlsym': 0x739a0,
    'libc_fopen': 0xa72800, 'libc_fread': 0xa72890, 'libc_ferror': 0xa72938, 'libc_fclose': 0xa72810,
    'libc_errno': 0xa727c0, 'libc_memcpy': 0xa72788, 'libc_lock': 0xa72830, 'libc_unlock': 0xa72838,
    'libc_malloc': 0xa72918, 'libc_free': 0xa728c0,
}
# (names in the loader, places in the game and the menu, {address: (original bytes, instruction, target)})
PROGRAMS = {
    '01.002.001': ({
        'loader_log': 0x12330, 'game_read': 0x23d00, 'kernel_copy': 0x278e0, 'proc_write': 0x16f90, 'helper_poll': 0x1aba0,
        'game_pid': 0x368a870, 'game_base': 0x368a8a8, 'kernel_lock': 0x3688860, 'settings_mailbox': 0x369a9c0,
        'kernel_access': 0x369a9cc, 'language_read': 0x35015, 'language_failed': 0x35000,
    }, {'MOVIES': 0xeb6f4d0, 'REDRAW': MENU + 0x2cb9bc, 'REDRAWS': MENU + 0x2cebb0}, {
        0x130dd: ('e84ef2ffff', 'call', 'game_found'),          # log "game image at ..."
        0x34f51: ('488d3d5ca5a400', 'jmp', 'read_language'),    # open language.json
        0x11f70: ('e82b8c0000', 'call', 'helper_round'),        # settings and log of the menu, every 250 ms
        0x11a8a: ('488d3d529ea700', 'lea rdi', 'text_loaded'),  # "Menu %s loaded. Open: %s."
        0x11a83: ('488d056d1baa00', 'lea rax', 'text_idle'),    # "Menu %s loaded, but options do nothing ..."
    }),
    '01.003.001': ({
        'loader_log': 0x7eef0, 'game_read': 0x908c0, 'kernel_copy': 0x944a0, 'proc_write': 0x83b50, 'helper_poll': 0x87760,
        'game_pid': 0x4460d90, 'game_base': 0x4460dc8, 'kernel_lock': 0x445ed80, 'settings_mailbox': 0x4470ee0,
        'kernel_access': 0x4470eec, 'language_read': 0xa1bd5, 'language_failed': 0xa1bc0,
    }, {'MOVIES': 0xea8bc00, 'REDRAW': MENU + 0x2cb9cc, 'REDRAWS': MENU + 0x2cebb0}, {
        0x7fc9d: ('e84ef2ffff', 'call', 'game_found'),
        0xa1b11: ('488d3d9cd99d00', 'jmp', 'read_language'),
        0x7eb2d: ('e82e8c0000', 'call', 'helper_round'),
        0x7e647: ('488d3d95d2a000', 'lea rdi', 'text_loaded'),
        0x7e640: ('488d05b04fa300', 'lea rax', 'text_idle'),
    }),
}


def tool(name):
    folder = os.environ.get('LLVM')
    for where in (folder, None, '/opt/homebrew/opt/llvm/bin', '/opt/homebrew/bin', '/usr/lib/llvm/bin'):
        found = shutil.which(name, path=where) if where or where is None else None
        if found:
            return found
    raise SystemExit(f'{name} not found, set LLVM to the folder of your LLVM tools')


def run(*command):
    return subprocess.run([str(c) for c in command], check=True, stdout=subprocess.PIPE, text=True).stdout


def headers(elf):
    phoff, count = struct.unpack_from('<Q', elf, 32)[0], struct.unpack_from('<H', elf, 56)[0]
    return [struct.unpack_from('<IIQQQQQQ', elf, phoff + 56 * i) for i in range(count)]


def pack_language(code):
    """The JSON the loader's parser gets: no notes, no unchanged texts, no spaces."""
    texts = {TITLE: TITLE, LOADED: LOADED}
    if code != 'en':
        read = json.loads((ROOT / 'languages' / f'{code}.json').read_text(encoding='utf-8'))
        texts = {k: v for k, v in read.items() if not k.startswith('_') and v and v != k}
    assert texts[LOADED].startswith('~s~') and 'Hikaru' not in texts[TITLE] + texts[LOADED], code
    texts[TITLE] += f' - {NAME} by Hikaru'
    texts[LOADED] = f'~s~{ADDED} by Hikaru' + texts[LOADED][3:]
    return json.dumps(texts, ensure_ascii=False, separators=(',', ':')).encode()


def compile_files(work, files, numbers=None):
    """Compile to objects that work at any address: everything runs relocated."""
    objects = []
    for path in files:
        objects.append(work / (path.name + '.o'))
        run(tool('clang'), '--target=x86_64-unknown-none-elf', '-O2', '-fPIC', '-ffreestanding', '-fno-builtin',
            '-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-mno-red-zone', '-Wall', '-Wextra', '-Werror',
            f'-DVERSION_NAME="{NAME}"', f'-DVERSION_ADDED="{ADDED}"', *[f'-D{k}={v:#x}UL' for k, v in (numbers or {}).items()], '-I', work, '-c', path, '-o', objects[-1])
        relocations = run(tool('llvm-readelf'), '-rW', objects[-1])
        if 'R_X86_64_64' in relocations or 'R_X86_64_32' in relocations:
            raise SystemExit(f'{path.name}: absolute address\n{relocations}')
    return objects


def link(objects, symbols, start):
    """Link to one segment at start. Returns (its bytes, {symbol: address})."""
    linked = objects[0].with_name('linked.elf')
    run(tool('ld.lld'), '-m', 'elf_x86_64', '-z', 'max-page-size=0x4000', '-T', ROOT / 'src/module.ld', '-e', start,
        *[f'--defsym={k}={v:#x}' for k, v in {**symbols, 'START': start}.items()], *objects, '-o', linked)
    elf = linked.read_bytes()
    loads = [h for h in headers(elf) if h[0] == 1 and h[5]]
    assert len(loads) == 1 and loads[0][3] == start and loads[0][5] == loads[0][6], loads
    table = [line.split() for line in run(tool('llvm-readelf'), '-sW', linked).splitlines()]
    names = {row[7]: int(row[1], 16) for row in table if len(row) == 8 and row[0].rstrip(':').isdigit()}
    return elf[loads[0][2]:loads[0][2] + loads[0][5]], names


def link_module(source=ROOT / 'src'):
    """The added segment: the code for each program, behind the first one the languages."""
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        for code in ('en', *LANGUAGES):
            (work / f'{code}.min.json').write_bytes(pack_language(code))
        texts = compile_files(work, [source / 'languages.S'])
        module, found, common = b'', {}, {}
        for version, (symbols, numbers, _) in PROGRAMS.items():
            code = compile_files(work, [source / f for f in ('patches.S', 'language.c', 'fonts.c')], numbers)
            part, names = link(code + (texts if not module else []), {**COMMON, **symbols, **common}, MODULE + len(module))
            common = common or {k: names[k] for k in ('languages', 'language_count', 'shared')}
            module += part + bytes(-len(part) % 0x1000)
            found[version] = names
        return module, found


def patch(data, patches, names):
    for address, (old, kind, target) in patches.items():
        old, at = bytes.fromhex(old), OFFSET + address
        assert data[at:at + len(old)] == old, f'{address:#x}: other bytes'
        code = {'jmp': b'\xe9', 'call': b'\xe8', 'lea rdi': b'\x48\x8d\x3d', 'lea rax': b'\x48\x8d\x05'}[kind]
        code += struct.pack('<i', names[target] - (address + len(code) + 4))
        data[at:at + len(old)] = code.ljust(len(old), b'\x90')


def add_segment(data, address, content):
    """One more PT_LOAD: its header goes into the free space behind the others."""
    old = headers(data)
    assert all(address >= h[3] + h[6] or address + len(content) <= h[3] for h in old if h[0] == 1)
    slot = struct.unpack_from('<Q', data, 32)[0] + 56 * len(old)
    assert not any(data[slot:slot + 56]) and slot + 56 <= OFFSET
    shoff = struct.unpack_from('<Q', data, 40)[0]
    shsize, shcount = struct.unpack_from('<HH', data, 58)
    sections = bytes(data[shoff:shoff + shsize * shcount])
    data += bytes(-len(data) % 0x4000)
    offset = len(data)
    data += content
    struct.pack_into('<IIQQQQQQ', data, slot, 1, 7, offset, address, address, len(content), len(content), 0x4000)
    struct.pack_into('<H', data, 56, len(old) + 1)
    data += bytes(-len(data) % 8)
    struct.pack_into('<Q', data, 40, len(data))
    struct.pack_into('<H', data, 60, shcount + 1)
    data += sections + struct.pack('<IIQQQQIIQQ', 0, 1, 7, address, offset, len(content), 0, 0, 16, 0)


def build_loader(original, skip=(), source=ROOT / 'src'):
    """skip (addresses not to patch) and source exist for the tests, which break things on purpose."""
    if hashlib.sha256(original).hexdigest() != SHA256:
        raise SystemExit('This is not the original LeonidaLoader_v0.8.elf.')
    module, names = link_module(source)
    data = bytearray(original)
    for version, (_, _, patches) in PROGRAMS.items():
        patch(data, {k: v for k, v in patches.items() if k not in skip}, names[version])
    add_segment(data, MODULE, module)
    return bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('original', type=Path, help='LeonidaLoader_v0.8.elf')
    parser.add_argument('-o', '--output', type=Path, default=ROOT / 'dist', help='folder (default: dist)')
    args = parser.parse_args()
    image = build_loader(args.original.read_bytes())
    args.output.mkdir(parents=True, exist_ok=True)
    (args.output / OUTPUT).write_bytes(image)
    print(hashlib.sha256(image).hexdigest(), len(image), args.output / OUTPUT)


if __name__ == '__main__':
    main()
