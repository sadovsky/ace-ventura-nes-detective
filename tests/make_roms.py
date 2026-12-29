#!/usr/bin/env python3
"""make_roms.py FOLDER: assembles the test games, each with the planted bug and with the bug fixed.
The assembler is the small one that comes with rob's example. The games are ours and have no graphics.
Lines marked @bug or @fixed are only in that version."""
import os
import re
import sys

MAPPERS = {'jump': 0, 'password': 0, 'irq': 4, 'jsr': 0, 'stack': 0, 'cartram': 0, 'cartread': 0, 'branch': 0, 'mmc6': 4, 'nina': 79, 'maxi': 234, 'cnrom': 3, 'mmc2': 9}
NES_2 = {'cartread'}               # a header that states the size of the RAM on the cartridge: none
SUBMAPPER = {'mmc6': 1, 'cnrom': 2}        # NES 2.0: mapper 4 is an MMC6 here, mapper 3 has bus conflicts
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
    program = assemble(name, version)[0]
    if name == 'nina':             # two banks of 32 KB: the game twice, then NOPs with a JMP ($0002) at the end
        program = program * 2 + b'\xea' * 0x7ff7 + b'\x6c\x02\x00' + program[-6:]
    if name == 'maxi':             # two banks of 32 KB: in the second one the JMP ($0002) is only there in the version with the bug
        program = program * 2 + (program if version == 'bug' else program.replace(b'\x6c\x02\x00', b'\xea' * 3)) * 2
    mapper, nes_2 = MAPPERS[name], name in NES_2 or name in SUBMAPPER
    if name == 'mmc2':             # rob lists this board from 64 KB of program on
        program = program * 4
    chr_rom = b''.join(bytes([i]) * 8192 for i in range(4 if name == 'cnrom' else 1))
    if name == 'mmc2':             # its banks have 4 KB
        chr_rom = b''.join(bytes([i]) * 4096 for i in range(4))
    header = bytes([len(program) // 0x4000, len(chr_rom) // 8192, mapper % 16 << 4, mapper & 0xf0 | (8 if nes_2 else 0),
                    SUBMAPPER.get(name, 0) << 4, 0, 4 if name == 'mmc6' else 0])
    return b'NES\x1a' + header + bytes(5) + program + chr_rom


def main(folder):
    os.makedirs(folder, exist_ok=True)
    for name in MAPPERS:
        for version in ('bug', 'fixed'):
            with open(os.path.join(folder, f'{name}-{version}.nes'), 'wb') as f:
                f.write(build(name, version))


if __name__ == '__main__':
    main(sys.argv[1])
