#!/usr/bin/env python3
"""The tests: the detective must find the planted bugs and must stay silent when they are fixed. No commercial game needed.
The groups run side by side, JOBS at a time (default: one per processor, at most 6)."""
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(HERE, '..'))
import make_roms  # noqa: E402
from lib import listing, tables  # noqa: E402

SHORT = ('--listing-frames', '600')
SCAN = (*SHORT, '--frames', '15000')


class Group:
    """Checks that build on each other, with a work folder of their own."""

    def __init__(self, tmp, name):
        self.tmp, self.work = tmp, os.path.join(tmp, name)
        self.failed, self.lines = 0, []

    def check(self, what, good, detail=''):
        self.lines.append(('ok    ' if good else 'FAILED') + '  ' + what)
        if not good:
            self.failed += 1
            self.lines.append(detail)

    def rom(self, name):
        return os.path.join(self.tmp, name + '.nes')

    def detective(self, command, rom, *args):
        r = subprocess.run([sys.executable, os.path.join(HERE, '..', 'detective'), command, self.rom(rom), *args, '--work', self.work],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        return r.stdout if r.returncode == 0 else f'exit code {r.returncode}\n{r.stdout}'

    def hits(self, rom):
        with open(listing.Game(self.rom(rom), self.work).file('hits.jsonl')) as f:
            return f.read()


# ---- the jump table without a check

def jump_scan(g):
    out = g.detective('scan', 'jump-bug', *SCAN)
    g.check('scan finds the jump to RAM', re.search(r' 1\. ram: .*\n +JMP \(\) at c\w+.* goes to RAM \$0310', out) and 'DOUBTFUL' not in out.split(' 2. ')[0], out)
    g.check('the hit comes again from power-on', 'again from power-on: yes' in out, out)


def jump_again(g):
    g.detective('scan', 'jump-bug', *SCAN)


def jump_other_seed(g):
    out = g.detective('scan', 'jump-bug', *SCAN, '--seed', '8')
    g.check('another seed finds the bug, too', 'goes to RAM $0310' in out, out)
    picture, movie = os.path.join(g.tmp, 'x.png'), os.path.join(g.tmp, 'x.fm2')
    out = g.detective('replay', 'jump-bug', '1', '--ram', '02', '--picture', picture)
    g.check('replay shows the jump, with Left and Right held', re.search(r'pads \w\w\w[37bf]: ram from .*\[02\]=03', out), out)
    g.check('replay writes a picture', os.path.exists(picture) and os.path.getsize(picture) > 100, out)
    out = g.detective('trace', 'jump-bug', '1')
    g.check('trace starts at the jump', 'into 0310' in out, out)
    out = g.detective('movie', 'jump-bug', '1', movie)
    back = [listing.pads_of(m) for m, _ in listing.cdl.movie_steps(movie)][1:]
    folder = listing.Game(g.rom('jump-bug'), g.work).file('pads')
    pads = [os.path.join(folder, p) for p in os.listdir(folder) if p.endswith('-1000310.pads')]
    with open(pads[0], 'rb') as f:
        raw = f.read()
    g.check('the movie holds the same presses', len(pads) == 1 and back == [raw[i] | raw[i + 1] << 8 for i in range(0, len(raw), 2)], out)
    out = g.detective('tables', 'jump-bug', *SHORT)
    g.check('tables finds the unchecked index', 'index from $0002' in out and out.count('index from') == 1, out)


def jump_fixed(g):
    out = g.detective('scan', 'jump-fixed', *SCAN)
    g.check('scan is silent on the fixed game', 'No hits.' in out and g.hits('jump-fixed').count('\n') == 1, out)
    out = g.detective('tables', 'jump-fixed', *SHORT)
    g.check('tables is silent on the fixed game', '0 jumps with' in out, out)


# ---- the core: an MMC3 interrupt after rendering is turned on (patches/mmc3-irq-after-2001.patch)

def irq_fixed(g):
    out = g.detective('scan', 'irq-fixed', *SCAN)
    g.check('no false hit from an interrupt that the core delivers late', 'No hits.' in out, out)


def irq_bug(g):
    out = g.detective('scan', 'irq-bug', *SCAN)
    g.check('the same game with a really late interrupt is reported', 'goes to RAM $0300' in out, out)


# ---- the core: JSR reads the high byte of its target after the pushes (patches/jsr-operand-order.patch)

def jsr_fixed(g):
    out = g.detective('scan', 'jsr-fixed', *SCAN)
    g.check('no false hit from a JSR that overwrites its own target', 'No hits.' in out, out)


def jsr_bug(g):
    out = g.detective('scan', 'jsr-bug', *SCAN)
    g.check('the same game with a jump to RAM where the JSR really goes is reported', 'goes to RAM $0300' in out, out)


# ---- the core: a branch into another page reads the old page with the new low byte (patches/neshawk-3-cpu-dummy-reads.patch)

def branch_to_ram(g, version):
    out = g.detective('scan', 'branch-' + version, *SCAN, '--no-cart-ram')
    hits = g.hits('branch-' + version)
    return '"tpc":"7fcd"' in hits, '"to":"1000300"' in hits, out


def branch_fixed(g):
    there, ram, out = branch_to_ram(g, 'fixed')
    g.check('no false jump to RAM after a branch to where nothing answers', there and not ram, out)


def branch_bug(g):
    there, ram, out = branch_to_ram(g, 'bug')
    g.check('the same game with a jump to RAM where that byte really leads is reported', there and ram, out)


# ---- the core: five boards (patches/mmc6-and-nina.patch, maxi-15-reads.patch, cnrom-bus-conflicts.patch, mmc2-sprite-order.patch)

def mmc6_fixed(g):
    out = g.detective('scan', 'mmc6-fixed', *SCAN)
    g.check('no false hit from an MMC6 taken for an MMC3', 'No hits.' in out, out)


def mmc6_bug(g):
    out = g.detective('scan', 'mmc6-bug', *SCAN)
    g.check('the same game with a wrong comparison is reported', 'goes to RAM $0300' in out, out)


def nina_fixed(g):
    out = g.detective('scan', 'nina-fixed', *SCAN)
    g.check('no false hit from a write that the NINA board ignores', 'No hits.' in out, out)


def nina_bug(g):
    out = g.detective('scan', 'nina-bug', *SCAN)
    g.check('the same game with a real bank switch is reported', 'goes to RAM $0300' in out, out)


def maxi_fixed(g):
    out = g.detective('scan', 'maxi-fixed', *SCAN)
    g.check('no false hit from a bank switch by reading', 'No hits.' in out, out)


def maxi_bug(g):
    out = g.detective('scan', 'maxi-bug', *SCAN)
    g.check('the same game with a jump to RAM in both banks is reported', 'goes to RAM $0300' in out, out)


def cnrom_fixed(g):
    out = g.detective('scan', 'cnrom-fixed', *SCAN)
    g.check('no false hit from a write with a bus conflict', 'No hits.' in out, out)


def cnrom_bug(g):
    out = g.detective('scan', 'cnrom-bug', *SCAN)
    g.check('the same game with a wrong comparison after the conflict is reported', 'goes to RAM $0300' in out, out)


def mmc2_fixed(g):
    out = g.detective('scan', 'mmc2-fixed', *SCAN)
    g.check('no false hit from sprites fetched in the wrong order', 'No hits.' in out, out)


def mmc2_bug(g):
    out = g.detective('scan', 'mmc2-bug', *SCAN)
    g.check('the same game with a wrong comparison after the sprites is reported', 'goes to RAM $0300' in out, out)


# ---- probable false alarms

def stack_real(g):
    g.detective('scan', 'stack-bug', *SCAN)
    out = g.detective('show', 'stack-bug', '--all')  # it is seen often and does no harm, so the short list leaves it out
    g.check('a stack that wraps only with a press is a plain hit', ' stack: ' in out and 'false alarm' not in out, out)


def stack_normal(g):
    g.detective('scan', 'stack-fixed', *SCAN)
    out = g.detective('show', 'stack-fixed', '--all')  # it is seen often and does no harm, so the short list leaves it out
    g.check('in a game that always wraps its stack the hit is kept, with a note', ' stack: ' in out and 'also wraps when nobody presses' in out, out)


def doubts(g):
    def doubt(quiet=0, jumps=(), **changes):
        return bool(tables.doubt({'kind': 'romdata', 'from': '1e6d8', 'fpc': 'e6d8', 'op': '60', 'jams': 0, 'undoc': 0, **changes}, quiet, jumps))
    g.check('a harmless jump to unknown ROM is doubted', doubt())
    g.check('not if the CPU stopped or undocumented opcodes ran', not doubt(jams=1) and not doubt(undoc=1))
    g.check('not if it is a JMP ()', not doubt(op='6c'))
    g.check('not if the jump comes from RAM', not doubt(**{'from': '1007f00', 'fpc': '7f00'}))
    g.check('not near a table jump with an unchecked index', not doubt(jumps=[0xe6d0]) and doubt(jumps=[0xe600]))
    g.check('a wrapped stack only if it also wraps without presses', not doubt(kind='stack') and doubt(kind='stack', quiet=5)
            and not doubt(kind='stack', quiet=5, jams=1))
    g.check('RAM that runs as code is never doubted', not doubt(kind='ram', quiet=5))


# ---- a cartridge without RAM

def cart_ram(g):
    out = g.detective('scan', 'cartram-bug', *SCAN)
    g.check('a jump that needs RAM on the cartridge is marked as doubtful', 'goes to RAM $0300' in out and 'DOUBTFUL: the jump needs RAM' in out, out)


def cart_ram_off(g):
    out = g.detective('scan', 'cartram-bug', *SCAN, '--no-cart-ram')
    g.check('with --no-cart-ram the false hit is gone', 'No hits.' in out, out)


def cart_read(g):
    out = g.detective('scan', 'cartread-bug', *SCAN)
    g.check('a jump after a read of RAM that the header rules out is marked as doubtful',
            'goes to RAM $0300' in out and 'the header says that this cartridge has none' in out, out)


def cart_read_off(g):
    out = g.detective('scan', 'cartread-bug', *SCAN, '--no-cart-ram')
    g.check('with --no-cart-ram that false hit is gone, too', 'No hits.' in out, out)


def cart_read_never(g):
    out = g.detective('scan', 'cartread-fixed', *SCAN)
    first = out.split(' 2. ')[0]
    g.check('a jump that does not need that RAM is not marked', 'goes to RAM $0300' in first and 'again from power-on: yes' in first and 'DOUBTFUL' not in first, out)


# ---- passwords

def passwords(g, version):
    names = make_roms.assemble('password', version)[1]
    out = g.detective('passwords', 'password-' + version, *SHORT, '--frames', '30000', '--check', f'{names["CheckPassword"]:04x}',
                      '--script', 'idle*60 a*2 idle*4 right*2 idle*4 a*2 idle*4 start*2 idle*20')
    return re.search(r'buf 400-407 .*tries [1-9]\d', out, re.S), out


def password_bug(g):
    tried, out = passwords(g, 'bug')
    g.check('passwords finds a password that runs as code', tried and re.search(r'HIT ram .*-> 1000400 ', out), out)


def password_fixed(g):
    tried, out = passwords(g, 'fixed')
    g.check('passwords is silent on the fixed game', tried and 'HIT' not in out, out)


def movies(g):
    path, key = os.path.join(g.tmp, 'two.bk2'), 'LogKey:#Reset|Power|'
    for p in 'P1 ', 'P2 ':
        key += '#' + ''.join(f'{p}{b}|' for b in ('Up', 'Down', 'Left', 'Right', 'Start', 'Select', 'B', 'A'))
    with zipfile.ZipFile(path, 'w') as z:
        z.writestr('Input Log.txt', f'[Input]\n{key}\n|..|.......A|U.....B.|\n|..|........|....S...|\n[/Input]\n')
    pads = [listing.pads_of(m) for m, _ in listing.cdl.movie_steps(path)]
    g.check('a .bk2 movie keeps both controllers', pads == [0x4880, 0x1000], str(pads))


def main():
    jobs = int(os.environ.get('JOBS') or min(os.cpu_count() or 1, 6))
    tests = [jump_other_seed, jump_scan, jump_again, jump_fixed, irq_fixed, irq_bug, jsr_fixed, jsr_bug, branch_fixed, branch_bug, mmc6_fixed, mmc6_bug, nina_fixed, nina_bug, maxi_fixed, maxi_bug, cnrom_fixed, cnrom_bug, mmc2_fixed, mmc2_bug, stack_real, stack_normal, doubts, movies, cart_ram, cart_ram_off, cart_read, cart_read_off, cart_read_never,
             password_bug, password_fixed]
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(jobs) as pool:
        make_roms.main(tmp)
        groups = {t: Group(tmp, t.__name__) for t in tests}
        running = [(groups[t], pool.submit(t, groups[t])) for t in tests]
        for g, job in running:
            job.result()
            print('\n'.join(g.lines), end='\n' if g.lines else '', flush=True)
        last = Group(tmp, 'last')
        first, again, other = (groups[t].hits('jump-bug') for t in (jump_scan, jump_again, jump_other_seed))
        last.check('the same seed gives the same result', first == again)
        last.check('another seed plays differently', first != other)
        print('\n'.join(last.lines))
        failed = last.failed + sum(g.failed for g in groups.values())
    print('all tests passed' if not failed else f'{failed} tests failed')
    return bool(failed)


if __name__ == '__main__':
    sys.exit(main())
