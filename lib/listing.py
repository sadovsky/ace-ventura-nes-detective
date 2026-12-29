"""Everything that comes from rob: the listing of a game, the code marks and the job file for the fast part."""
import hashlib
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROB = os.path.join(HERE, 'third_party', 'rob')
if not os.path.exists(os.path.join(ROB, 'cdl.py')):
    sys.exit('third_party/rob is empty. Run: git submodule update --init')
sys.path.insert(0, ROB)
import banked  # noqa: E402
import cdl     # noqa: E402
import disasm  # noqa: E402
import lab     # noqa: E402

ENDING = re.compile(r'ending|credits|epilogue|congrat|staffroll|gamewon|victoryscene', re.I)

# What is played before the random part, if the user gives nothing better: the title and demo, Start, Start and A.
DEFAULT_SCRIPTS = ['idle*2400',
                   'idle*900 (start*4 idle*50)*40',
                   'idle*900 (start*4 idle*90 a*4 idle*60)*30']


def slug(path):
    name = re.sub(r'\(.*?\)|\[.*?\]', '', os.path.splitext(os.path.basename(path))[0].lower())
    return re.sub(r'[^a-z0-9]+', '-', name).strip('-') or 'game'


class Game:
    """One ROM and its folder: WORK/<name>-<first digits of the PRG's MD5>/."""

    def __init__(self, rom_path, work):
        if not os.path.isfile(rom_path):
            sys.exit(f'{rom_path}: no such file')
        with open(rom_path, 'rb') as f:
            if f.read(4) != b'NES\x1a':
                sys.exit(f'{rom_path}: not a cartridge file with an iNES header')
        self.path = os.path.abspath(rom_path)
        self.rom = disasm.load_ines(rom_path)
        self.md5 = hashlib.md5(self.rom['prg']).hexdigest()
        self.name = slug(rom_path)
        self.dir = os.path.join(os.path.abspath(work), f'{self.name}-{self.md5[:6]}')
        os.makedirs(os.path.join(self.dir, 'pads'), exist_ok=True)

    def file(self, name):
        return os.path.join(self.dir, name)

    # ---- the listing

    def make_listing(self, frames=12000, labels=None):
        """rob plays the game to see which bytes are code (slow, once), then writes the listing."""
        out, log = self.file('listing.json'), self.file('log.cdl.json')
        if banked.supported(self.rom):
            tool = 'banked.py'
        elif disasm.supported(self.rom):
            tool = 'disasm.py'
        else:
            sys.exit(f'rob does not support this board: mapper {self.rom["mapper"]}, {len(self.rom["prg"]) // 1024} KB PRG')
        if not os.path.exists(log):
            print(f'rob plays the game for its listing ({frames} frames, some minutes, only once) ...', flush=True)
            self._rob('cdl.py', self.path, '--explore', str(frames), '-o', log + '.tmp')
            os.replace(log + '.tmp', log)
        if labels or not os.path.exists(out):
            print('rob writes the listing ...', flush=True)
            self._rob(tool, self.path, '--cdl', log, '--labels', os.path.abspath(labels) if labels else self.file('no-labels.json'),
                      '-o', self.file('listing.html'), '--json', out + '.tmp')
            os.replace(out + '.tmp', out)

    def _rob(self, tool, *args):
        r = subprocess.run([sys.executable, os.path.join(ROB, tool), *args], cwd=self.dir, stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, errors='replace')
        if r.returncode:
            sys.exit(f'rob\'s {tool} failed:\n' + r.stdout.replace('\r', '\n')[-1500:])

    def load_listing(self):
        path = self.file('listing.json')
        if not os.path.exists(path):
            self.make_listing()
        with open(path) as f:
            self.listing = json.load(f)
        if self.listing['rom']['prg_md5'] != self.md5:
            sys.exit(f'{path} is for another ROM; remove the folder and try again')
        return self.listing

    def ram_facts(self):
        """RAM that rob recognized by its behavior: {'0020': {'kind': 'joypad', ...}}"""
        with open(self.file('log.cdl.json')) as f:
            return json.load(f).get('ram') or {}

    # ---- addresses

    def offset(self, text):
        """'03:8f11' (bank:address as in the listing), 'c123' or '$c123' -> offset into the PRG ROM."""
        bank, _, addr = text.replace('$', '').rpartition(':')
        try:
            a, wanted = int(addr, 16), int(bank, 16) if bank else None
        except ValueError:
            sys.exit(f'{text}: write an address as c123 or 03:8123')
        found = [b for b in banks(self.listing) if (wanted is None or b['bank'] == wanted)
                 and 0 <= a - b['start'] < b['size']]
        if len(found) != 1:
            sys.exit(f'{text}: ' + ('in more than one bank, write bank:address' if found else 'not in the listing'))
        return found[0]['rom_offset'] + a - found[0]['start']

    def place(self, offset):
        """offset into the PRG ROM -> '03:8f11 (L03_8ef0+21)'"""
        for b in banks(self.listing):
            if not 0 <= offset - b['rom_offset'] < b['size']:
                continue
            a = b['start'] + offset - b['rom_offset']
            text = f'{b["bank"]:02x}:{a:04x}' if b['many'] else f'{a:04x}'
            near = None
            for x in b['listing']:
                at = int(x['addr'], 16)
                if at > a:
                    break
                if isinstance(x.get('label'), str) and x['kind'] == 'code':
                    near = (x['label'], a - at)
            if near and near[1] < 0x200:
                text += f' ({near[0]}' + (f'+{near[1]:x})' if near[1] else ')')
            return text
        return f'{offset:x}'

    # ---- files for the fast part

    def cart_ram(self):
        """What the header says about RAM at $6000-$7FFF: 'yes', 'no' or 'unknown'."""
        head = self.rom['header']
        if head[6] & 2:                 # a battery keeps something alive
            return 'yes'
        if head[7] & 0x0c == 8:         # NES 2.0 states the size
            return 'yes' if head[10] else 'no'
        return 'yes' if head[8] and not any(head[12:16]) else 'unknown'

    def write_job(self, texts=(), movies=(), cart_ram=True, old_start=False):
        prg, chr_ = self.rom['prg'], self.rom['chr']
        chr_ = chr_[:len(chr_) // 8192 * 8192]
        mapper, flags = self.rom['mapper'], self.rom['flags6'] & 0x0b
        if mapper > 255:
            sys.exit(f'mapper {mapper} is not supported')
        head = bytes([0x4e, 0x45, 0x53, 0x1a, len(prg) // 16384, len(chr_) // 8192, flags | (mapper & 15) << 4, mapper & 0xf0]) + bytes(8)
        old = self.rom['header']
        if old[7] & 0x0c == 8 and (mapper, old[8] >> 4) in ((4, 1), (3, 2)):    # NES 2.0: an MMC6, or bus conflicts
            head = head[:7] + bytes([head[7] | 8, old[8] & 0xf0]) + bytes(7)
        with open(self.file('game.nes'), 'wb') as f:
            f.write(head + prg + chr_)
        with open(self.file('game.marks'), 'wb') as f:
            f.write(code_marks(self.listing))
        scripts = []
        for m in movies:
            if not m.lower().endswith(('.fm2', '.bk2')):
                sys.exit(f'{m}: a movie must be .fm2 or .bk2')
            steps = cdl.movie_steps(m)
            if not steps:
                sys.exit(f'{m}: no input found')
            scripts.append((0, 'movie ' + os.path.basename(m), [(m, 'play', a, n) for a, n in steps]))
        for t in [*texts, *DEFAULT_SCRIPTS]:
            scripts.append((int('poke:' in t or 'hold:' in t), t[:80], lab.parse_script(t)))
        with open(self.file('game.job'), 'w') as f:
            f.write(f'{self.name}\n{self.file("game.nes")}\n{self.file("game.marks")}\n')
            if not cart_ram:
                f.write('o no-cart-ram\n')
            elif self.cart_ram() != 'yes':
                f.write('o check-cart-ram\n')
            if old_start:
                f.write('o old-start\n')
            for cheat, name, steps in scripts:
                f.write(f'S {cheat} {name}\n' + ''.join(tokens(steps)))
        return self.file('game.job')


def banks(listing):
    """The banks of a listing; a game without bank switching has one."""
    rom = listing['rom']
    many = bool(listing.get('banks'))
    rows = listing.get('banks') or [{'bank': 0, 'rom_offset': 0, 'addr': rom['base'], 'bytes': rom['prg_bytes'],
                                     'listing': listing['listing']}]
    return [dict(b, start=int(str(b['addr']), 16), size=b['bytes'], many=many) for b in rows]


def code_marks(listing):
    """One byte per PRG byte: 1 an instruction starts here, 2 inside an instruction, 0x80 a routine named as an ending."""
    n = listing['rom']['prg_bytes']
    marks = bytearray(n)
    for b in banks(listing):
        for x in b['listing']:
            if x['kind'] != 'code':
                continue
            o = b['rom_offset'] + int(x['addr'], 16) - b['start']
            if not 0 <= o < n:
                continue
            label = x.get('label')
            marks[o] |= 1 | (0x80 if isinstance(label, str) and ENDING.search(label) else 0)
            for i in range(1, len(x['bytes'].replace(' ', '')) // 2):
                if o + i < n:
                    marks[o + i] |= 2
    # Where two readings overlap, the start of an instruction wins.
    return bytes(m & 0x81 if m & 1 else m for m in marks)


def swap_bits(b):
    return int(f'{b:08b}'[::-1], 2)


def pads_of(mask):
    """rob writes A in bit 0, the game and the scanner have it in bit 7."""
    return swap_bits(mask & 255) | swap_bits(mask >> 8 & 255) << 8


def tokens(steps):
    """A rob input script as lines of a job file."""
    runs = []
    for text, kind, a, b in steps:
        if kind == 'play':
            if a >> 16:
                print('note: Reset presses in movies are ignored', file=sys.stderr)
            pads = pads_of(a)
            if runs and runs[-1][0] == 'p' and runs[-1][1] == pads:
                runs[-1][2] += b
            else:
                runs.append(['p', pads, b])
        elif kind in ('poke', 'hold'):
            runs.append([kind[0], a, b])
        elif kind == 'release':
            runs.append(['r', 0, 0])
        elif kind != 'region':
            sys.exit(f'{text}: not possible here (cartridges and pads only)')
    return [f'p {a:x} {b}\n' if k == 'p' else f'{k} {a:x} {b:x}\n' for k, a, b in runs]
