#!/usr/bin/env python3
"""make_roms.py FOLDER: assembles the test games, each with the planted bug and with the bug fixed.
The assembler is the small one that comes with rob's example. The games are ours and have no graphics.
Lines marked @bug or @fixed are only in that version."""
import os
import re
import sys

MAPPERS = {'jump': 0, 'password': 0, 'irq': 4, 'jsr': 0, 'stack': 0, 'cartram': 0, 'cartread': 0, 'branch': 0}
NES_2 = {'cartread'}               # a header that states the size of the RAM on the cartridge: none
HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(HERE, '..', 'third_party', 'rob', 'example'))
import asm  # noqa: E402


def assemble(name, version):
    """-> the program's bytes and its names with their addresses"""
    with open(os.path.join(HERE, name + '.s')) as f:
        source = f.read()
    other = 'fixed' if version == 'bug' else 'bug'
    source = re.sub(rf'^@{other}.*$', '', source, flags=re.M).replace('@' + version, '')
    return asm.assemble(source)


def build(name, version):
    header = b'NES\x1a' + bytes([1, 1, MAPPERS[name] << 4, 8 if name in NES_2 else 0]) + bytes(8)
    return header + assemble(name, version)[0] + bytes(8192)


def main(folder):
    os.makedirs(folder, exist_ok=True)
    for name in MAPPERS:
        for version in ('bug', 'fixed'):
            with open(os.path.join(folder, f'{name}-{version}.nes'), 'wb') as f:
                f.write(build(name, version))


if __name__ == '__main__':
    main(sys.argv[1])
