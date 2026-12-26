#!/usr/bin/env python3
"""Auto-load: the finished payload on a made-up console (auto_host.c, macOS only)."""
from concurrent.futures import ThreadPoolExecutor
import re
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path

import kernel_model as M
from common import B, ORIGINAL, ROOT, WORK, check, finish

GTA, OTHER = f'{B.GAME_AUTHID:x}', '4400001234560001'
WORD, SEED = b'\x37\x91\x5c\x02', bytes(range(20))
FORCED = (struct.pack('>I', (int.from_bytes(B.SEED[:4], 'big') - int.from_bytes(WORD, 'big')) % 2**32) + B.SEED[4:])


def data(name, **changes):
    path = WORK / name
    path.write_bytes(M.kernel_data(WORD, **changes))
    return path


def variant(name, old, new):
    """The payload with one thing broken on purpose."""
    source = WORK / name
    shutil.copytree(ROOT / 'src', source)
    text = (source / 'auto/auto.c').read_text()
    assert text.count(old) == 1, name
    (source / 'auto/auto.c').write_text(text.replace(old, new))
    return save(name, B.build_auto(LOADER, source))


def save(name, image):
    path = WORK / f'{name}.elf'
    path.write_bytes(image)
    return path


class Run:
    def __init__(self, scenario, seconds=400, payload=None, kernel=None, box=None):
        self.box = box or Path(tempfile.mkdtemp(dir=WORK))
        (self.box / 'data').mkdir(exist_ok=True)
        (self.box / 'scenario').write_text(scenario)
        self.text = subprocess.run([WORK / 'host', payload or PAYLOAD, WORK / 'loader.elf', kernel or KERNEL, self.box / 'scenario',
                                    self.box, str(seconds)], capture_output=True, text=True, timeout=300).stdout
        find = lambda pattern: re.findall(pattern, self.text, re.M)
        self.bases = {int(p): M.base_for(bytes.fromhex(s)) for p, s in find(r'^START (\d+) at \d+ seed (\w+)')}
        self.sent = [int(t) / 1000 for t in find(r'^SENT at (\d+) whole')]
        self.spoiled = 'WRONG' in self.text        # a file that is not the loader was sent
        self.popups = find(r'^POPUP at \d+ (.*)')
        self.seed = bytes.fromhex(find(r'^SEED (\w+)')[0])
        self.writes = int(find(r'^SEED-WRITES (\d+)')[0])
        self.end = find(r'^END (.*) at')[0]
        wrong = re.search(r'^(CRASH|PANIC|SYSCALL|SYSCTL|CONNECT|KERNEL-WRITE data|POPUP.*BAD).*', self.text, re.M)
        assert not wrong, f'{wrong[0]}\n{self.text[-3000:]}'
        shutil.rmtree(self.box / 'data/leonida/auto', ignore_errors=True) if not box else None

    def has(self, *words):
        return all(any(w in p for p in self.popups) for w in words)


ROUNDS = f'start 60000 500 {GTA} 300 eboot.bin\nstop 200000 500\nstart 300000 501 {GTA} 0 eboot.bin\n'
LOADER = B.build_loader(ORIGINAL)
(WORK / 'loader.elf').write_bytes(LOADER)
IMAGE = B.build_auto(LOADER)
PAYLOAD, KERNEL = save('auto', IMAGE), data('kernel')
subprocess.run(['clang', '-arch', 'x86_64', '-O1', '-w', '-o', str(WORK / 'host'), str(ROOT / 'tests/auto_host.c')], check=True)
once = save('once', B.build_auto(LOADER, more=['-DNO_REARM']))
broken = {
    'no signal': variant('no signal', 'call(SYS_sigaction, 13, (long)ignore, 0);', '(void)ignore;'),
    'no check': variant('no check', 'file_ok() || (note("the loader\'s file is damaged", NO_NUMBER), 0) ? send_loader() : -1', 'send_loader()'),
    'own header': variant('own header', 'io(fd, (void *)first, sizeof first, 1)', 'io(fd, loader_part1, sizeof first, 1)'),
    'last only': variant('last only', 'for (u64 i = 0; !result && i + ENTRY', 'for (u64 i = 0; i + ENTRY'),
    'old list': variant('old list', 'name[4] = {1, 14, 8, 0}', 'name[4] = {1, 14, 0, 0}'),
    'old message': variant('old message', '''!(g_notify = sdk_symbol(-1, 1, "sceKernelSendNotificationRequest"))) g_notify = sdk_symbol(-1, 0x2001, "sceKernelSendNotificationRequest");''',
                           '''(*(int (**)(int, const char *, void *))g_args)(0x2001, "sceKernelSendNotificationRequest", &g_notify)) g_notify = 0;'''),
    'keeps old seed': variant('keeps old seed', 'if (same(saved, target, 20)) {', 'if (0) {'),
    'connection': variant('connection', 'for (int t = 0; t < 10 && !loader', 'for (int t = 10; t < 10 && !loader'),
    'any seed': variant('any seed', 'if (same(got, expect, 4)) load_menu(pid);', 'if (1) load_menu(pid);'),
}
same_box = Path(tempfile.mkdtemp(dir=WORK))
damaged_box = Path(tempfile.mkdtemp(dir=WORK))
two = f'start 1000 400 {GTA} 0 eboot.bin\nstart 1000 401 {OTHER} 0 eboot.bin\n'
jobs = {
    'normal': (ROUNDS,),
    'others start too': ('every 37\n' + ROUNDS,), 'written once': ('every 37\n' + ROUNDS, 400, once),
    'missed': (f'start 60000 499 {OTHER} 0 helper.elf\n' + ROUNDS,), 'missed, any seed': (f'start 60000 499 {OTHER} 0 helper.elf\n' + ROUNDS, 400, broken['any seed']),
    'too early': (f'start 0 499 {GTA} 0 eboot.bin\nstop 30000 499\n' + ROUNDS,),
    'early, pinned': (f'start 0 499 {GTA} 0 eboot.bin\n', 100, None, data('forced', seed=FORCED)),
    'left behind': (ROUNDS, 400, None, data('left', seed=FORCED)), 'left behind, kept': (ROUNDS, 400, broken['keeps old seed'], data('left2', seed=FORCED)),
    'no list': ('nolist\n' + ROUNDS,), 'old list': (ROUNDS, 400, broken['old list']), 'old message': (ROUNDS, 400, broken['old message']),
    'other game first': (f'start 5000 400 {OTHER} 0 eboot.bin\n' + ROUNDS,), 'two games': (two, 100), 'two games, last only': (two, 100, broken['last only']),
    'only another game': (f'start 5000 400 {OTHER} 0 eboot.bin\n',),
    'firmware 12.40': ('firmware 1240\n' + ROUNDS,), 'firmware 15.00': ('firmware 1500\n' + ROUNDS,),
    'second one': ('locked\n' + ROUNDS,),
    'elfldr late': ('elfldr 0 100000\n' + ROUNDS,), 'elfldr never': ('elfldr 0 200000\n' + ROUNDS,),
    'loader fails twice': ('loader 5000 14\nloader 5000 3\n' + ROUNDS,), 'loader fails always': ('loader 5000 14\n' * 4 + ROUNDS,),
    'menu already there': ('loader 3000 15\n' + ROUNDS,),
    'loader before ends': ('loader 500 17\n' + ROUNDS,), 'loader of somebody else': ('loader 500 17\n' * 2 + ROUNDS,),
    'connection stays': ('holds\n' + ROUNDS,), 'connection stays, fails': ('holds\nloader 5000 14\n' + ROUNDS,), 'connection only': (ROUNDS, 400, broken['connection']),
    'fails late': ('loader 60000 14\n' + ROUNDS,), 'another payload': (f'start 30000 450 4800000000000010 0 payload.elf\n' + ROUNDS,),
    'nobody listens': ('gone\n' + ROUNDS,), 'nobody listens, no signal': ('gone\n' + ROUNDS, 400, broken['no signal']),
    'closed at once': (f'start 60000 500 {GTA} 0 eboot.bin\nstop 70000 500\nstart 90000 501 {GTA} 0 eboot.bin\n', 200),
    'damaged': ('damage 70000\n' + ROUNDS, 250, None, None, damaged_box),
    'damaged, no check': ('damage 70000\n' + ROUNDS, 250, broken['no check']),
    'storage full': ('nospace\n' + ROUNDS,), 'own header': (ROUNDS, 400, broken['own header']),
    'access lost': ('lost 30000\n' + ROUNDS,),
    'three hours': (f'start 10800000 500 {GTA} 0 eboot.bin\n', 10900),
    'first start': (ROUNDS, 100, None, None, same_box),
}
with ThreadPoolExecutor(8) as pool:
    r = dict(zip(jobs, pool.map(lambda j: Run(*j), jobs.values())))


def good(run, *pids):
    return all(run.bases[p] == M.BASE for p in pids)


n = r['normal']
check(good(n, 500, 501) and n.end == 'time 0', 'two rounds: GTA VI is at 0x400000 both times')
check(len(n.sent) == 2 and 80 <= n.sent[0] < 81 and 320 <= n.sent[1] < 321, 'the whole loader file is sent once per round, 20 s after the start')
check(n.seed == SEED and len(n.popups) == 1 and n.has('is on'), 'the old seed is back, and there is one message, at the beginning')
check(sum(int(x, 16) for x in re.findall(r'^MUNMAP \S+ (\S+)', n.text, re.M)) > 55 << 20, 'more than 55 MB are given back')
o = r['others start too']
check(good(o, 500, 501) and len(o.sent) == 2, 'other programs start all the time: still 0x400000')
o = r['written once']
check(o.bases[500] != M.BASE and not o.sent and o.has('Close GTA VI and start it again'), 'RED: seed written only once: missed, says so, sends nothing')
o = r['missed']
check(o.bases[500] != M.BASE and good(o, 501) and len(o.sent) == 1 and o.sent[0] > 300 and o.has('start it again'), 'one start missed: message, nothing sent, the next start is right')
check(len(r['missed, any seed'].sent) == 2, 'RED: without the look at the seed the loader is sent to a game at another base')
o = r['too early']
check(o.bases[499] != M.BASE and good(o, 500, 501) and len(o.sent) == 2 and o.has('started before'), 'GTA VI was already running: message, right from the next start')
o = r['early, pinned']
check(good(o, 499) and len(o.sent) == 1 and o.writes == 0, 'GTA VI was already running at 0x400000: loader sent, seed not touched')
o = r['left behind']
check(good(o, 500, 501) and len(o.sent) == 2 and o.seed not in (FORCED, SEED), 'one that was ended left its seed behind: works, and the seed is a new one afterwards')
check(r['left behind, kept'].seed == FORCED, 'RED: without the new one every later program would get the same base')
o = r['no list']
check(o.writes == 0 and o.has('cannot see which programs run') and o.end == 'exit 1', 'the list of programs is refused: message, writes nothing')
o = r['old list']
check(not o.sent and o.writes == 0 and o.has('cannot see which programs run'), 'RED: the request of the first version is refused, as on the console, and that is noticed now')
o = r['old message']
check(not o.popups and len(o.sent) == 2 and 'messages on the screen are not possible' in o.text, 'RED: looked up as in the first version there is no message, as on the console; the menu still loads')
o = r['other game first']
check(good(o, 500, 501) and len(o.sent) == 2, 'another game runs all the time: GTA VI is still found')
check(good(r['two games'], 400) and len(r['two games'].sent) == 1, 'GTA VI is found whatever its place in the list')
check(not r['two games, last only'].sent, 'RED: looking only at the last game misses it')
o = r['only another game']
check(not o.sent and len(o.popups) == 1 and o.end == 'time 0', 'another game alone: nothing is sent')
for name in ('firmware 12.40', 'firmware 15.00'):
    check(r[name].writes == 0 and 'works only on firmware 14.42' in r[name].text and r[name].end == 'exit 1', f'{name}: refuses, writes nothing')
o = r['second one']
check(o.writes == 0 and o.popups == ['Leonida: auto-load is already on.'] and o.end == 'exit 0', 'started twice: the second one ends')
o = r['elfldr late']
check(len(o.sent) == 2 and 100 <= o.sent[0] < 120 and len(o.popups) == 1, 'elfldr does not answer at first: sent later')
o = r['elfldr never']
check(o.has('could not be loaded') and [t > 300 for t in o.sent] == [True], 'elfldr does not answer: message, next round is right')
o = r['loader fails twice']
check(len(o.sent) == 4 and len(o.popups) == 1, 'the loader gives up twice: sent again')
o = r['loader fails always']
check(len([t for t in o.sent if t < 200]) == 4 and o.has('could not be loaded') and len(o.sent) == 5, 'the loader always gives up: four times, message, next round is right')
check(len(r['menu already there'].sent) == 2, 'the menu is already there: not sent again')
o = r['loader before ends']
check(len(o.sent) == 3 and 60 <= o.sent[1] - o.sent[0] < 75 and len(o.popups) == 1, 'the loader of the game before still runs: sent again a minute later')
o = r['loader of somebody else']
check(len([t for t in o.sent if t < 200]) == 2 and len(o.popups) == 1, 'a loader sent by hand keeps running: left alone, no message')
check(len(r['connection stays'].sent) == 2 and len(r['connection stays, fails'].sent) == 3, 'elfldr keeps the connection as long as the loader runs: the same')
check(len(r['connection only'].sent) > 2, 'RED: going by the connection sends again while the loader runs, as on the console')
o = r['fails late']
check(len(o.sent) == 3 and 75 <= o.sent[1] - o.sent[0] < 80, 'the loader gives up after a minute: that is noticed, sent again')
check(len(r['another payload'].sent) == 2, 'another payload runs all the time: not taken for the loader')
check(len(r['nobody listens'].sent) == 2, 'whoever started it has gone: goes on')
check(r['nobody listens, no signal'].end.startswith('killed'), 'RED: without ignoring SIGPIPE it would be killed')
o = r['closed at once']
check(good(o, 500, 501) and len(o.sent) == 1 and o.sent[0] > 110, 'closed after ten seconds: nothing sent, next round is right')
o = r['damaged']
check(not o.sent and o.has('could not be loaded'), 'the unpacked file was changed: not sent')
check([k for k in r if r[k].spoiled] == ['damaged, no check'], 'RED: without the check it would be sent; nothing else than the loader is sent in any other run')
file = damaged_box / 'data/leonida/auto/loader.elf'
o = Run(ROUNDS, 250, box=damaged_box)
check(len(o.sent) == 1 and file.read_bytes() == LOADER, 'the next start of auto-load repairs it')
o = r['storage full']
check(o.writes == 0 and o.has('storage full') and o.end == 'exit 1', 'storage full: message, writes nothing')
check(r['own header'].has('could not write') and not r['own header'].sent, 'RED: a wrong first part of the file is noticed')
o = r['access lost']
check(o.has('lost its access') and o.end == 'exit 1' and not o.sent, 'kernel access stops working: message, ends')
o = r['three hours']
check(good(o, 500) and len(o.sent) == 1 and o.seed == SEED, 'three hours of waiting change nothing')
file = same_box / 'data/leonida/auto/loader.elf'
before = file.stat()
o = Run(ROUNDS, 100, box=same_box)
check(len(o.sent) == 1 and (file.stat().st_ino, file.stat().st_mtime_ns) == (before.st_ino, before.st_mtime_ns), 'started again later: the file is not written again')
check((same_box / 'data/leonida/logs/auto.log.old').exists(), 'the log of the time before is kept')

last = [h for h in B.headers(IMAGE) if h[0] == 1]
first = [h for h in B.headers(LOADER) if h[0] == 1]
check(IMAGE[0x200:0x2274a48 // 0x4000 * 0x4000] == LOADER[0x200:0x2274a48 // 0x4000 * 0x4000] and last[2][5] == first[2][5]
      and max(h[3] + h[6] for h in last) < 73 << 20, 'payload file: the loader is in it once, unchanged behind the headers; 73 MB at most')

finish()
