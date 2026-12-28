#!/usr/bin/env python3
"""Build the 0.7.1+fix4 payloads from the original LeonidaLoader_v0.7.1.patched.elf.
Additions since 0.7.1: Hikaru (i@rua.moe)

  python3 build.py path/to/LeonidaLoader_v0.7.1.patched.elf [-o folder]

  LeonidaLoader_v0.7.1_fix4.elf the loader
  LeonidaBasePin_FW14.42.elf    FW 14.42 only, sent before the game is started
  LeonidaAuto_FW14.42.elf       FW 14.42 only, both in one: sent once, stays in the background

Needs Python 3.9+, clang, llvm-readelf and ld.lld (LLVM 15 or newer; set LLVM to
their folder if they are not in PATH). Nothing is sent to a console.

The new code (src/) and the languages are added as one more segment; the places
in PATCHES jump to it. The embedded menu image is not changed: it checks its own
hash, so its own "v0.7.1" and credits stay. The title of the main menu is a text
that can be translated, as is the message after loading: the languages add "0.7.1+fix4 by Hikaru".
"""
import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / 'tools'))
from check_languages import check_file                              # noqa: E402

SHA256 = 'c851bd05202df662716bf8c20f30a33bddf11391a12db0976df77b125b3a735f'
LANGUAGES = ('en', 'de', 'ja', 'ko', 'zh-Hans', 'zh-Hant')
OFFSET = 0x4000                     # file offset of address 0
MODULE = 0x3500000                  # behind the loader's last segment (ends at 0x34c7ec0)

SYMBOLS = {
    # functions
    'loader_log': 0x10a60, 'proc_read': 0x11e60, 'proc_write': 0x12b40, 'hook_slot': 0x155d0,
    'game_read': 0x268a0, 'game_write': 0x216c0, 'helper_poll': 0x15fd0,
    'debugger_connect': 0x10e50,
    'sdk_dlopen': 0x67200, 'sdk_dlsym': 0x67220, 'sdk_firmware': 0x20e0,
    # variables
    'game_pid': 0x219dd20, 'kernel_lock': 0x219bd18, 'language_buffer': 0x21dff30, 'settings_mailbox': 0x21ade00,
    'debugger_lost': 0x219dd44,
    'sdk_text_base': 0x219b540, 'sdk_allproc': 0x219b550, 'sdk_security_flags': 0x219b560, 'sdk_rootvnode': 0x219b558,
    # imports (global offset table)
    'libc_fopen': 0x9d7930, 'libc_fread': 0x9d79c0, 'libc_ferror': 0x9d7aa0, 'libc_fclose': 0x9d7940,
    'libc_errno': 0x9d7908, 'libc_memcpy': 0x9d78d8, 'libc_usleep': 0x9d7980,
    'libc_lock': 0x9d7998, 'libc_unlock': 0x9d79a0,
    # texts
    'text_nothing': 0x9f154e,
    # where the patches continue
    'sdk_offsets_done': 0x2c42, 'sdk_offsets_next': 0x22cc,
    'fingerprint_next': 0xcaea,
    'site_unknown_done': 0xdfa7, 'site_unknown_log': 0xdf8f, 'script_hook_done': 0xf953,
    'language_read': 0x2e3c6, 'language_failed': 0x2eb32,
    'write_resume': 0x12b46, 'protect_resume': 0x12976, 'direct_resume': 0x6e76,
}
BASEPIN_SYMBOLS = {
    'sdk_syscall_init': 0x380, 'sdk_kernel_init': 0x2130, 'sdk_klog_init': 0x790, 'sdk_patch_init': 0x6d60,
    'sdk_get_proc': 0x31f0, 'sdk_copyout': 0x2fc0, 'sdk_copyin': 0x2dd0,
}
# Auto-load: the loader's file with other headers and three more segments. Its code and
# the whole loader file, in two parts, go where nothing of the original is mapped.
AUTO, PART1, PART2 = 0x21a0000, 0x21c0000, 0x35d8000
SPARE, SPARE_SIZE = 0x8ec000, 0x1870000     # the loader's second segment: menu, texts, imports
SDK_END = 0x219e000                         # nothing of the kernel access is behind this
GAP = 0x8ebd00                      # free space behind the loader's code
GAME_AUTHID = 0x4400001084c2060b    # PPSA01547
SEED = bytes.fromhex('4c454f4e00000000000000000000000000062d88')   # gives base 0x400000, see tests/kernel_model.py
PROLOGUE = '554889e54157'           # push rbp; mov rbp, rsp; push r15
PATCHES = [                         # address, original bytes, jump/call/lea, target
    (0x22c5, '4181feffff1f12', 'jmp', 'fw1442_offsets'),        # cmp r14d, 0x121fffff
    (0xbf91, '488d3d0ac29c00', 'lea', 'text_version'),          # first line of loader.log
    (0xcae0, 'b8010000004889442430', 'jmp', 'zero_region'),     # region read as zeros: refuse
    (0xce07, 'be06000000', 'call', 'region_count'),             # mov esi, 6
    (0xce32, 'e8293c0000', 'call', 'fingerprint_ok'),           # log "fingerprint ok"
    (0xdf84, 'ff442428488d3dbf359e00', 'jmp', 'site_unknown'),  # count a warning, "OPTIONS WILL DO NOTHING"
    (0xf589, '488d05f05fa000', 'lea', 'text_idle'),             # popup "Menu %s loaded, but options do nothing"
    (0xf7f5, '488d057afc9d00', 'lea', 'text_loaded'),           # popup "Menu %s loaded. Open: %s."
    (0xf79d, '4531ede9ae010000', 'jmp', 'script_hook_or_not'),  # no script hook: go on without
    (0x2e331, '488d3da0579b00', 'jmp', 'read_language'),        # open language.json
    (0x106f7, 'e8d4580000', 'call', 'helper_round'),            # settings and log of the menu, every 250 ms
    (0x12b40, PROLOGUE, 'jmp', 'write_guard'),
    (0x12970, PROLOGUE, 'jmp', 'protect_guard'),
    (0x6e70, PROLOGUE, 'jmp', 'direct_guard'),
]


def tool(name):
    folder = os.environ.get('LLVM')
    for where in (folder, None, '/opt/homebrew/opt/llvm/bin', '/opt/homebrew/bin', '/usr/lib/llvm/bin'):
        found = shutil.which(name, path=where) if where or where is None else None
        if found:
            return found
    raise SystemExit(f'{name} not found, set LLVM to the folder of your LLVM tools')


def run(*command):
    return subprocess.run([str(c) for c in command], check=True, capture_output=True, text=True).stdout


def headers(elf):
    phoff, count = struct.unpack_from('<Q', elf, 32)[0], struct.unpack_from('<H', elf, 56)[0]
    return [struct.unpack_from('<IIQQQQQQ', elf, phoff + 56 * i) for i in range(count)]


def pack_language(code):
    """The JSON the loader's parser gets: no notes, no unchanged texts, no spaces."""
    path = ROOT / 'languages' / f'{code}.json'
    problems = check_file(path)
    if problems:
        raise SystemExit('\n'.join([f'{path.name}: not usable', *problems[:20]]))
    texts = json.loads(path.read_text(encoding='utf-8'))
    texts = {k: v for k, v in texts.items() if not k.startswith('_') and v and v != k}
    return json.dumps(texts, ensure_ascii=False, separators=(',', ':')).encode()


def compile_files(work, files, *flags):
    """Compile to objects that work at any address: everything runs relocated."""
    objects = []
    for path in files:
        objects.append(work / (path.name + '.o'))
        run(tool('clang'), '--target=x86_64-unknown-none-elf', '-O2', '-fPIC', '-ffreestanding', '-fno-builtin',
            '-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-mno-red-zone', '-Wall', '-Wextra', '-Werror',
            *flags, '-I', work, '-c', path, '-o', objects[-1])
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
    """The code and languages added to the loader."""
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        for code in LANGUAGES:
            (work / f'{code}.min.json').write_bytes(pack_language(code))
        files = ('fw1442_offsets.S', 'patches.S', 'languages.S', 'trampoline.S', 'language.c', 'fonts.c', 'script_hook.c', 'version.c')
        return link(compile_files(work, [source / f for f in files]), SYMBOLS, MODULE)


def patch(data, patches, names):
    for address, old, kind, target in patches:
        old, at = bytes.fromhex(old), OFFSET + address
        assert data[at:at + len(old)] == old, f'{address:#x}: other bytes'
        code = {'jmp': b'\xe9', 'call': b'\xe8', 'lea': old[:3]}[kind]
        code += struct.pack('<i', names[target] - (address + len(code) + 4))
        data[at:at + len(old)] = code.ljust(len(old), b'\x90')


def add_header(data, flags, offset, address, size):
    """One more PT_LOAD: its header goes into the free space behind the others."""
    old = headers(data)
    assert all(address >= h[3] + h[6] or address + size <= h[3] for h in old if h[0] == 1)
    slot = struct.unpack_from('<Q', data, 32)[0] + 56 * len(old)
    assert not any(data[slot:slot + 56]) and slot + 56 <= OFFSET
    struct.pack_into('<IIQQQQQQ', data, slot, 1, flags, offset, address, address, size, size, 0x4000)
    struct.pack_into('<H', data, 56, len(old) + 1)


def add_segment(data, address, content):
    shoff = struct.unpack_from('<Q', data, 40)[0]
    shsize, shcount = struct.unpack_from('<HH', data, 58)
    sections = bytes(data[shoff:shoff + shsize * shcount])
    data += bytes(-len(data) % 0x4000)
    offset = len(data)
    data += content
    add_header(data, 7, offset, address, len(content))
    data += bytes(-len(data) % 8)
    struct.pack_into('<Q', data, 40, len(data))
    struct.pack_into('<H', data, 60, shcount + 1)
    data += sections + struct.pack('<IIQQQQIIQQ', 0, 1, 7, address, offset, len(content), 0, 0, 16, 0)


def check_original(original):
    if hashlib.sha256(original).hexdigest() != SHA256:
        raise SystemExit('This is not the original LeonidaLoader_v0.7.1.patched.elf (01.003.001).')


def build_loader(original, patches=PATCHES, source=ROOT / 'src'):
    """patches and source exist for the tests, which break things on purpose."""
    check_original(original)
    module, names = link_module(source)
    data = bytearray(original)
    patch(data, patches, names)
    add_segment(data, MODULE, module)
    return bytes(data)


def build_basepin(original):
    """The base pin payload uses the loader file as its library for kernel access:
    same file, only the FW 14.42 offsets patched in, and another entry point."""
    check_original(original)
    data = bytearray(original)
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        flags = f'-DGAME_AUTHID={GAME_AUTHID:#x}UL', '-DSEED_BYTES=' + ','.join(map(str, SEED))
        code, names = link(compile_files(work, [ROOT / 'src/fw1442_offsets.S']), SYMBOLS, GAP)
        end = GAP + len(code)
        assert end <= 0x8ec000 and not any(data[OFFSET + GAP:OFFSET + 0x8ec000])
        data[OFFSET + GAP:OFFSET + end] = code
        struct.pack_into('<QQ', data, struct.unpack_from('<Q', data, 32)[0] + 32, end, end)
        patch(data, PATCHES[:1], names)
        files = [ROOT / 'src/basepin' / f for f in ('basepin.c', 'start.S')]
        code, names = link(compile_files(work, files, *flags), BASEPIN_SYMBOLS, MODULE)
    add_segment(data, MODULE, code)
    struct.pack_into('<Q', data, 24, names['_start'])
    return bytes(data)


def build_auto(loader, source=ROOT / 'src', more=()):
    """The auto-load payload, from the finished loader: like the base pin it uses the
    loader's code for kernel access, and it carries the loader's file to send it."""
    data = bytearray(loader)
    size = MODULE - PART1
    code, menu, sdk, _, module = headers(data)
    phoff = struct.unpack_from('<Q', data, 32)[0]
    assert menu[3] == SPARE and menu[6] <= SPARE_SIZE and sdk[3] == SPARE + SPARE_SIZE and module[3] == MODULE
    assert phoff + 56 * 8 <= 0x200 and code[2] >= 0x200
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        (work / 'loader_file.h').write_text('\n'.join([
            f'#define LOADER_SIZE {len(loader)}UL', f'#define LOADER_CRC {zlib.crc32(loader):#x}U',
            f'#define LOADER_FIRST {",".join(map(str, loader[:0x200]))}',
            f'#define PART1_SIZE {size:#x}UL', f'#define SPARE_SIZE {SPARE_SIZE:#x}UL', '']))
        flags = f'-DGAME_AUTHID={GAME_AUTHID:#x}UL', '-DSEED_BYTES=' + ','.join(map(str, SEED))
        symbols = {**BASEPIN_SYMBOLS, 'sdk_symbol': 0x2d90, 'sdk_allproc': SYMBOLS['sdk_allproc'], 'spare': SPARE,
                   'loader_part1': PART1, 'loader_part2': PART2}
        program, names = link(compile_files(work, [source / 'auto/auto.c', source / 'basepin/start.S'], *flags, *more), symbols, AUTO)
    struct.pack_into('<Q', data, phoff + 56 * 2 + 40, SDK_END - sdk[3])
    add_segment(data, AUTO, program)
    add_header(data, 6, 0, PART1, size)
    add_header(data, 6, size, PART2, len(loader) - size)
    struct.pack_into('<Q', data, 24, names['_start'])
    return bytes(data)


def build_all(original):
    loader = build_loader(original)
    return {'LeonidaLoader_v0.7.1_fix4.elf': loader, 'LeonidaBasePin_FW14.42.elf': build_basepin(original),
            'LeonidaAuto_FW14.42.elf': build_auto(loader)}


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('original', type=Path, help='LeonidaLoader_v0.7.1.patched.elf')
    parser.add_argument('-o', '--output', type=Path, default=ROOT / 'dist', help='folder (default: dist)')
    args = parser.parse_args()
    original = args.original.read_bytes()
    args.output.mkdir(parents=True, exist_ok=True)
    for name, image in build_all(original).items():
        (args.output / name).write_bytes(image)
        print(hashlib.sha256(image).hexdigest(), len(image), args.output / name)


if __name__ == '__main__':
    main()
