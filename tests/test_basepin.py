#!/usr/bin/env python3
"""The base pin payload: its own C code against made-up kernel data."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import re
import struct
import subprocess

import kernel_model as M
from common import B, ORIGINAL, ROOT, WORK, check, finish

DATA = WORK / 'kernel-data'
DATA.write_bytes(M.kernel_data())
defines = [f'-DGAME_AUTHID={B.GAME_AUTHID:#x}UL', '-DSEED_BYTES=' + ','.join(map(str, B.SEED)), '-DTICKS=4000']


def compile_host(name, *more):
    subprocess.run(['clang', '-O2', '-w', *defines, *more, str(ROOT / 'tests/basepin_host.c'), '-o', str(WORK / name)], check=True)


def run(program, steal=0, launch=0, scenario='normal', authid=B.GAME_AUTHID):
    out = subprocess.run([WORK / program, DATA, str(steal), str(launch), f'{authid:x}', scenario],
                         capture_output=True, text=True, timeout=60).stdout
    seed = bytes.fromhex(re.search(r'^SEED (\w+)', out, re.M)[1])
    return dict(text=out, ok='RC 0' in out, changed=int(re.search(r'CHANGED (\d+)', out)[1]), base=M.base_for(seed))


compile_host('pin')
compile_host('pin-once', '-DNO_REARM')
jobs = {
    'alone': ('pin', 0, 900), 'others start too': ('pin', 7, 905), 'written once': ('pin-once', 7, 905),
    'no game': ('pin', 7, 0), 'other game': ('pin', 7, 905, 'normal', 0x4400000000001234),
    'running': ('pin', 0, 900, 'running'), 'other key': ('pin', 0, 900, 'other key'), 'other list': ('pin', 0, 900, 'other list'),
}
with ThreadPoolExecutor(4) as pool:
    r = dict(zip(jobs, pool.map(lambda j: run(*j), jobs.values())))
    image = pool.submit(B.build_basepin, ORIGINAL).result()

data = hashlib.sha1(b'').digest()
check(M.sha1_block(b'\x80' + bytes(63)) == data, 'the model\'s SHA-1 is right')
check(M.base_for(M.draw(B.SEED, b'')[:4]) == M.BASE, 'the seed in build.py gives 0x400000')
check(M.base_for(M.draw(bytes(20), b'')[:4]) != M.BASE, 'RED: another seed does not')
for name in ('alone', 'others start too'):
    check(r[name]['ok'] and r[name]['base'] == M.BASE and r[name]['changed'] == 0, f'{name}: the game gets 0x400000, kernel data is as before')
check(not r['written once']['ok'] and r['written once']['base'] != M.BASE and 'seed missed' in r['written once']['text'],
      'RED: writing the seed only once misses, and it says so')
check(not r['no game']['ok'] and r['no game']['changed'] == 0 and 'put back' in r['no game']['text'], 'game not started: everything put back')
check(not r['other game']['ok'] and r['other game']['changed'] == 0, 'another game does not count')
for name in ('running', 'other key', 'other list'):
    check(not r[name]['ok'] and r[name]['changed'] == 0 and 'REFUSED' in r[name]['text'] and 'ARMED' not in r[name]['text'], f'{name}: refuses, writes nothing')
last = B.headers(image)[-1]
check(struct.unpack_from('<Q', image, 24)[0] == B.MODULE == last[3] and image[B.OFFSET + 0x9000:0x8ebce5] == ORIGINAL[B.OFFSET + 0x9000:0x8ebce5],
      'payload file: starts in its own segment, the rest is the original loader')

finish()
