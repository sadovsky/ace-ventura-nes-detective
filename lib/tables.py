"""Jump tables whose index comes from RAM with no compare or mask before the jump.

A cheap reading of the listing, not a proof: only the straight code before the jump is looked at. An index that is
checked where it is written is reported, too, and a wrong index from a jump out of another routine is missed."""
import re

PADS = re.compile(r'pad|joy|button|ctrl|input|held|press', re.I)
PASSWORD = re.compile(r'passw|code_?buf|letter|entry', re.I)
INDEX = re.compile(r'stage|level|area|world|room|map|round|mission|scene|song|sound|sfx|music|type|state|mode|dir|item|weapon|kind|id\b|obj|task', re.I)
ORDER = ['pads', 'password', 'saveram', 'index', '']

LOADS = ('a5', 'ad', 'b5', 'bd', 'b9', 'a6', 'a4', 'ae', 'ac', 'b4', 'b6')  # LDA/LDX/LDY from a plain or indexed address
TABLE_READS = ('bd', 'b9', 'b1')


def operand(x):
    """The address in an instruction's bytes, as four hex digits."""
    b = x['bytes']
    return (b[2:4] if len(b) == 4 else b[4:6] + b[2:4]).zfill(4)


def is_jmp_ind(x):
    return x['op'] == 'jmp' and x['bytes'].startswith('6c')


def dispatchers(code):
    """Routines that pull their return address, read the table after the call and jump: a JSR to one is a dispatch."""
    found = set()
    for i, x in enumerate(code):
        if not is_jmp_ind(x):
            continue
        pulls = [j for j in range(max(0, i - 24), i) if code[j]['op'] == 'pla']
        if len(pulls) < 2:
            continue
        start = pulls[0]
        while start > 0 and code[start - 1]['op'] in ('asl', 'tay', 'tax', 'sty', 'stx', 'sta'):
            start -= 1
        found.add(code[start]['addr'])
    return found


def jump_kind(code, i, known_dispatchers):
    x = code[i]
    if is_jmp_ind(x) and int(x['addr'], 16):
        return 'jmp()'
    if x['op'] == 'jsr' and operand(x) in known_dispatchers:
        return 'dispatch'
    if x['op'] == 'rts' and i > 3 and [p['op'] for p in code[i - 4:i]].count('pha') == 2:
        return 'rts'
    return None


def code_before(code, i, kind):
    """Up to 25 instructions that run straight into the jump."""
    before = []
    for j in range(i - 1, max(-1, i - 26), -1):
        if code[j]['op'] in ('rts', 'rti', 'jmp'):
            break
        before.append(code[j])
        if code[j]['op'] == 'jsr' and kind != 'dispatch':
            break
    return before[::-1]


def unchecked_index(before, kind):
    """The RAM address that the jump's index comes from, or None if there is none or if something checks it."""
    dispatch = kind == 'dispatch'
    if not dispatch and not any(p['op'] == 'lda' and p['bytes'][:2] in TABLE_READS for p in before):
        return None
    source, checked, doubled = None, False, dispatch
    for p in before:
        if p['op'] in ('lda', 'ldx', 'ldy') and p['bytes'][:2] in LOADS:
            a = int(operand(p), 16)
            in_ram = a < 0x2000 or 0x6000 <= a < 0x8000
            if in_ram and (not doubled or p['op'] == 'lda' or dispatch):
                source, checked, doubled = operand(p), False, dispatch
        elif p['op'] in ('cmp', 'cpx', 'cpy', 'and', 'lsr'):
            checked = True
        elif p['op'] == 'asl':
            doubled = True
    return source if source and not checked and doubled else None


def doubt(hit, quiet_wraps, jumps):
    """Why a hit is probably a false alarm, or None. `quiet_wraps`: how often the stack wraps with no presses at all;
    `jumps`: the CPU addresses of the jumps that find() reports. Never for a hit that stopped the CPU or ran undocumented opcodes."""
    if hit['jams'] or hit['undoc']:
        return None
    if hit['kind'] == 'stack' and quiet_wraps:
        return 'the stack of this game also wraps when nobody presses anything'
    from_rom = int(hit['from'], 16) >> 24 == 0
    # JMP (ptr) stays: in several games the jump behind a real find also has harmless targets.
    if hit['kind'] == 'romdata' and from_rom and hit['op'] != '6c' and all(abs(int(hit['fpc'], 16) - j) > 16 for j in jumps):
        return "nothing bad follows: most likely the game's own code, which the listing does not know"
    return None


def who_sets(source, name):
    if PADS.search(name):
        return 'pads'
    if PASSWORD.search(name):
        return 'password'
    if int(source, 16) >= 0x6000:
        return 'saveram'
    return 'index' if INDEX.search(name) else ''


def find(listing, ram_facts=None):
    """-> rows, the most promising first. ram_facts: rob's record of RAM that behaves like a copy of the pads."""
    rows, parts = [], listing.get('banks') or [{'bank': 0, 'listing': listing['listing']}]
    code = [(b['bank'], [x for x in b['listing'] if x['kind'] == 'code']) for b in parts]
    known = set().union(*(dispatchers(c) for _, c in code))
    labels = listing.get('labels') or {}
    for bank, instructions in code:
        for i, x in enumerate(instructions):
            kind = jump_kind(instructions, i, known)
            source = kind and unchecked_index(code_before(instructions, i, kind), kind)
            if not source:
                continue
            label = labels.get(source)
            label = label if isinstance(label, dict) else {}
            name = label.get('name', '')
            who = who_sets(source, name)
            if ((ram_facts or {}).get(source) or {}).get('kind') == 'joypad':
                name, who = name or 'copy of the pads', 'pads'
            rows.append({'bank': bank, 'at': x['addr'], 'kind': kind, 'src': source, 'name': name, 'who': who,
                         'comment': (label.get('comment', '') or '')[:140]})
    rows.sort(key=lambda r: ORDER.index(r['who']))
    return rows
