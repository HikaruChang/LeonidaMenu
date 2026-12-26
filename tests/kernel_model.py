"""How FW 14.42 chooses the address a program is loaded at.

At every randomised program start the kernel draws 20 bytes from a seed in its
data and advances the seed; the first 4 bytes go to the new process, are drawn
from once more with a fixed key, and the result modulo the number of possible
places gives the base. The base is 0x400000 exactly when that is 0, so a seed can
be searched for that always gives it. The game's size decides how many places
there are, so the seed fits this game version only."""
import struct

BASE, WINDOW, PAGE = 0x400000, 0x80000000, 0x4000
GAME_SIZE = 0xe6e4000                   # PPSA01547 01.003.001
PROC_KEY = bytes.fromhex('0052420173ff505304').ljust(20, b'\0')
OFF_PROC_KEY, OFF_SEED_WORD, OFF_SEED_TABLE = 0xa73370, 0xda415c, 0x2c6b730
OFF_BOOT_DRAW, OFF_LIST, DATA_SIZE = 0x2c6b784, 0x20a4690, 0x2c70000


def rol(x, n):
    return (x << n | x >> 32 - n) & 0xffffffff


def sha1_block(block):
    """One SHA-1 compression from the standard start values."""
    start = (0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0)
    w = list(struct.unpack('>16I', block))
    for i in range(16, 80):
        w.append(rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1))
    a, b, c, d, e = start
    for i in range(80):
        f, k = ((b & c | ~b & d, 0x5a827999) if i < 20 else (b ^ c ^ d, 0x6ed9eba1) if i < 40 else
                (b & c | b & d | c & d, 0x8f1bbcdc) if i < 60 else (b ^ c ^ d, 0xca62c1d6))
        a, b, c, d, e = (rol(a, 5) + (f & 0xffffffff) + e + k + w[i]) & 0xffffffff, a, rol(b, 30), c, d
    return struct.pack('>5I', *((x + y) & 0xffffffff for x, y in zip(start, (a, b, c, d, e))))


def draw(key, word):
    mixed = (int.from_bytes(key, 'big') + int.from_bytes(word.ljust(20, b'\0'), 'big')) % (1 << 160)
    return sha1_block(mixed.to_bytes(20, 'big') + bytes(44))


def base_for(process_seed, size=GAME_SIZE):
    value = struct.unpack('<I', draw(PROC_KEY, process_seed)[:4])[0]
    places = (WINDOW - (BASE + (size + PAGE - 1 & -PAGE))) // PAGE
    return BASE + value % places * PAGE


def kernel_data(word=b'\x37\x91\x5c\x02', seed=bytes(range(20))):
    """The few fields the payload looks at; everything else is zero."""
    data = bytearray(DATA_SIZE)
    for offset, value in ((OFF_PROC_KEY, PROC_KEY), (OFF_SEED_WORD, word), (OFF_SEED_TABLE, seed),
                          (OFF_BOOT_DRAW, draw(bytes(20), word)),
                          (OFF_LIST, struct.pack('<Q4Q', 4, *(0x4400000000000001 + i for i in range(4))))):
        data[offset:offset + len(value)] = value
    return bytes(data)
