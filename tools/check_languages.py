#!/usr/bin/env python3
"""Check translation files with the same rules as the loader and the menu.

  python3 tools/check_languages.py [file.json ...]     default: languages/*.json

The loader leaves an entry in English when it breaks one of these rules, so a
mistake is easy to miss on the console:
  - at most 120 bytes (UTF-8) per translation
  - codes like ~n~ ~INPUT_...~ %s must be the same as in the English text
  - product and character names must appear as often as in the English text
And for good looking results: same spaces at both ends, no control characters,
no < or > (the loader turns them into brackets).
"""
import collections
import json
import re
import sys
from pathlib import Path

MAX_TEXT, MAX_ENTRIES, MAX_TABLE, MAX_FILE = 120, 8192, 0x80000, 0x100000
# from the loader: names that must be kept in every sentence
NAMES = ['Leonida', 'LEONIDA', 'LeonidaVI', 'LeonidaLoader', 'Leonida Player', 'VI2GETHER', 'VI-Patches', 'AirPlay',
         'Discord', 'Jason', 'Lucia', 'Leonida Web', 'example.com', '/data/leonida/player', '/data/leonida/images']


def words(name, text):
    """How often the name appears as a word (not followed by a letter, digit or _)."""
    return len(re.findall(re.escape(name.encode()) + rb'(?![A-Za-z0-9_])', text.encode()))


def codes(text):
    return collections.Counter(re.findall(r'~[A-Za-z_]+~|%[a-z]', text))


def edges(text):
    return text[:len(text) - len(text.lstrip())], text[len(text.rstrip()):]


def problems(key, value):
    found = []
    if len(value.encode()) > MAX_TEXT:
        found.append(f'{len(value.encode())} bytes, at most {MAX_TEXT}')
    if codes(key) != codes(value):
        found.append('codes differ')
    found += [f'name "{n}" missing or added' for n in NAMES if words(n, key) != words(n, value)]
    if edges(key) != edges(value):
        found.append('spaces at the ends differ')
    if '<' in value or '>' in value:
        found.append('< and > are shown as ( and ), write it differently')
    if any(ord(c) < 32 for c in key + value):
        found.append('control character')
    return found


def fnv1a(text):
    value = 0x811c9dc5
    for byte in text.encode():
        value = (value ^ byte) * 0x01000193 & 0xffffffff
    return value


def check_file(path):
    raw = Path(path).read_bytes()
    pairs = json.loads(raw.decode('utf-8'), object_pairs_hook=list)
    texts = [(k, v) for k, v in pairs if not k.startswith('_')]
    found = [f'{k!r}: {p}' for k, v in texts if v and v != k for p in problems(k, v)]
    found += [f'{k!r}: twice' for k, n in collections.Counter(k for k, _ in texts).items() if n > 1]
    hashes = collections.defaultdict(set)
    for k, _ in texts:
        hashes[fnv1a(k)].add(k)
    found += [f'same hash: {sorted(ks)}' for ks in hashes.values() if len(ks) > 1]
    used = [(k, v) for k, v in texts if v and v != k]
    if len(used) > MAX_ENTRIES:
        found.append(f'{len(used)} entries, at most {MAX_ENTRIES}')
    if 16 + sum(8 + len(v.encode()) + 1 for _, v in used) > MAX_TABLE:
        found.append('table too large for the menu')
    if len(raw) > MAX_FILE:
        found.append(f'{len(raw)} bytes, at most {MAX_FILE}')
    return found


def main():
    files = sys.argv[1:] or sorted((Path(__file__).resolve().parents[1] / 'languages').glob('*.json'))
    bad = 0
    for path in files:
        found = check_file(path)
        bad += bool(found)
        print(f'{Path(path).name}: {"ok" if not found else f"{len(found)} problem(s)"}')
        for line in found:
            print('  ', line)
    return bad > 0


if __name__ == '__main__':
    sys.exit(main())
