// The detector: runs the game an instruction at a time and notes every step that leaves the known code.
#pragma once
#include "console.h"

// One byte for each byte of PRG ROM, made from rob's listing.
enum { MARK_CODE = 1, MARK_INSIDE = 2, MARK_ENDING = 0x80 };  // MARK_INSIDE: second or third byte of an instruction
static vector<u8> marks;
static vector<u8> covered;  // known code that has run
static u32 covered_count;

enum Kind {
    E_RAM,      // jump into the console's 2 KB of RAM
    E_WRAM,     // jump into cartridge RAM
    E_IO,       // jump to registers or to an address where nothing answers
    E_ROMDATA,  // ROM bytes that the listing does not call code
    E_ROMMID,   // the middle of an instruction
    E_JAM,      // an opcode that stops the CPU
    E_STACK,    // the stack pointer wrapped around
    E_ENDING,   // a routine whose name says ending (only with --labels)
    E_RAMFAR    // code in RAM jumps far away inside RAM
};
static const char* KIND_NAME[] = {"ram", "saveram", "io", "romdata", "rommid", "jam", "stack", "ending", "ramfar"};

struct Event {
    int kind;
    u32 from, to;        // see place()
    u16 from_pc, to_pc;  // the same as CPU addresses
    u8 op, a, x, y, sp;
    u16 ptr;             // JMP (ptr): the pointer's address. Stack: the old stack pointer
    u8 bytes[16];        // what the CPU is about to run
    int frame;
};
static vector<Event> events;  // of the current stretch of play
static int event_frame;       // frame number written into new events
static u32 undoc_count;       // undocumented opcodes run outside the known code
static bool in_ram;           // running outside ROM now
static u16 ram_entry;         // where it went in
static u16 ram_entry_at_int;  // the same, at the last interrupt
static u16 int_return[8];     // return addresses of the latest interrupts
static int int_count;
static u64 pages_run[4];      // which 256-byte pages of code ran: tells new situations from old ones

enum { REGION_RAM = 1, REGION_WRAM = 2, REGION_IO = 3 };

// A place in the console: an offset into PRG ROM, or an address with its region in the top byte.
static u32 place(Nes& n, u16 pc) {
    if (pc >= 0x6000) {
        int slot = (pc >> 13) - 3;
        if (n.s->prg_kind[slot] == PAGE_ROM) return rom_offset(n, pc);
        if (n.s->prg_kind[slot] != PAGE_NONE) return REGION_WRAM << 24 | pc;
        return REGION_IO << 24 | pc;
    }
    if (pc < 0x2000) return REGION_RAM << 24 | (pc & 0x7FF);
    if (pc >= 0x5C00 && rom.ci.mapper == 5) return REGION_WRAM << 24 | pc;  // MMC5 has 1 KB of its own
    return REGION_IO << 24 | pc;
}

static void add_event(Nes& n, Cpu& c, int kind, u16 from_pc, u32 from, u8 op, u16 ptr) {
    if (events.size() > 60) return;
    u32 to = place(n, c.pc);
    for (auto& e : events)
        if (e.kind == kind && e.from == from && (e.to == to || kind == E_STACK)) return;
    Event e;
    e.kind = kind;
    e.from = from;
    e.to = to;
    e.from_pc = from_pc;
    e.to_pc = c.pc;
    e.op = op;
    e.a = c.a;
    e.x = c.x;
    e.y = c.y;
    e.sp = c.sp;
    e.ptr = ptr;
    e.frame = event_frame;
    for (int i = 0; i < 16; i++) e.bytes[i] = bus_peek(n, (u16)(c.pc + i));
    events.push_back(e);
}

static bool undocumented(u8 op) {
    if ((op & 3) == 3) return true;
    static const u8 list[] = {0x04, 0x0C, 0x14, 0x1A, 0x1C, 0x34, 0x3A, 0x3C, 0x44, 0x54, 0x5A, 0x5C, 0x64, 0x74, 0x7A,
                              0x7C, 0x80, 0x82, 0x89, 0x9C, 0x9E, 0xC2, 0xD4, 0xDA, 0xDC, 0xE2, 0xF4, 0xFA, 0xFC};
    for (u8 u : list)
        if (u == op) return true;
    return (op & 0x1F) == 0x12 || (op & 0x9F) == 0x02;
}

enum { BRK = 0x00, PHP = 0x08, JSR = 0x20, PLP = 0x28, RTI = 0x40, PHA = 0x48, JMP = 0x4C, RTS = 0x60, PLA = 0x68, JMP_IND = 0x6C };

static bool is_jump(u8 op) { return op == JMP || op == JMP_IND || op == JSR || op == RTS || op == RTI || op == BRK; }

static void forget_events() {
    events.clear();
    undoc_count = 0;
    in_ram = false;
}

static void check_stack(Nes& n, Cpu& c, u16 pc, u8 op, u8 old_sp) {
    bool wrapped = false;
    if (op == RTS || op == RTI || op == PLA || op == PLP) wrapped = old_sp >= 0xFD && c.sp < 0x10;
    if (op == JSR || op == PHA || op == PHP) wrapped = old_sp <= 2 && c.sp >= 0xF0;
    if (wrapped) add_event(n, c, E_STACK, pc, place(n, pc), op, old_sp);
}

// If an interrupt was taken, remember where it came from, so that its RTI is not read as a wild jump.
static void note_interrupt(Nes& n, Cpu& c, u8 op, u8 old_sp) {
    if (op == JMP || op == JMP_IND || c.sp == old_sp || (u8)(old_sp - c.sp) > 6) return;
    if (c.pc != peek16(n, 0xFFFA) && c.pc != peek16(n, 0xFFFE)) return;
    const u8* ram = n.s->ram;
    int_return[int_count++ & 7] = ram[0x100 | (u8)(c.sp + 2)] | ram[0x100 | (u8)(c.sp + 3)] << 8;
    if (in_ram) ram_entry_at_int = ram_entry;
}

// The CPU arrived in ROM. `known`: it came from known code.
static void arrive_in_rom(Nes& n, Cpu& c, u16 pc, u8 op, u16 ptr, bool known) {
    u8 m = marks[rom_offset(n, c.pc)];
    if (m == MARK_CODE) {
        in_ram = false;
    } else if (m & MARK_ENDING) {
        in_ram = false;
        add_event(n, c, E_ENDING, pc, place(n, pc), op, ptr);
    } else {
        // Report the step off the known code, not every instruction after it.
        if (known || pc < 0x6000 || in_ram)
            add_event(n, c, m & MARK_INSIDE ? E_ROMMID : E_ROMDATA, pc, place(n, pc), op, ptr);
        in_ram = false;
    }
}

// The CPU arrived outside ROM.
static void arrive_elsewhere(Nes& n, Cpu& c, u16 pc, u8 op, u16 ptr, bool known) {
    u16 to = c.pc;
    int region = place(n, to) >> 24;
    if (!in_ram) {
        in_ram = true;
        ram_entry = to;
        // A plain JSR or JMP to RAM in known code is the game's own doing, and so is an interrupt handler in RAM.
        bool meant = known && (op == JSR || op == JMP) && region != REGION_IO;
        if ((to == peek16(n, 0xFFFA) || to == peek16(n, 0xFFFE)) && op != BRK) meant = true;
        int kind = region == REGION_RAM ? E_RAM : region == REGION_WRAM ? E_WRAM : E_IO;
        if (!meant) add_event(n, c, kind, pc, place(n, pc), op, ptr);
    } else if (region == REGION_IO && place(n, pc) >> 24 != REGION_IO) {
        add_event(n, c, E_IO, pc, place(n, pc), op, ptr);
    } else if (is_jump(op) && op != RTS && op != RTI && abs((int)to - (int)ram_entry) > 0x180) {
        add_event(n, c, E_RAMFAR, pc, place(n, pc), op, ptr);
    }
}

// One instruction. Returns false when the CPU has stopped for good.
static bool watched_step(Nes& n, Cpu& c) {
    u16 pc = c.pc;
    bool known = false;  // this instruction is in the listing
    u8 op;
    if (in_rom(n, pc)) {
        u32 off = rom_offset(n, pc);
        op = n.prg[off];
        known = marks[off] & MARK_CODE;
        if (known) {
            if (!covered[off]) {
                covered[off] = 1;
                covered_count++;
            }
            pages_run[(off >> 14) & 3] |= 1ull << ((off >> 8) & 63);
        }
    } else {
        op = bus_peek(n, pc);
    }
    if (!known && undocumented(op)) undoc_count++;

    u8 old_sp = c.sp;
    u16 ptr = op == JMP_IND ? peek16(n, pc + 1) : 0;
    bool was_jammed = c.jammed;
    step(n, c);
    if (c.jammed) {
        if (!was_jammed) add_event(n, c, E_JAM, pc, place(n, pc), op, 0);
        return false;
    }

    check_stack(n, c, pc, op, old_sp);
    note_interrupt(n, c, op, old_sp);
    if (op == RTI) {
        bool back = false;
        for (u16 r : int_return) back |= r == c.pc;
        if (back) {
            if (c.pc < 0x6000) {
                in_ram = true;
                ram_entry = ram_entry_at_int;
            }
            return true;
        }
    }
    if (in_rom(n, c.pc)) arrive_in_rom(n, c, pc, op, ptr, known);
    else arrive_elsewhere(n, c, pc, op, ptr, known);
    return true;
}

// One video frame with these buttons held (controller 1 | controller 2 << 8).
static void frame(Nes& n, u32 pads) {
    played_cycles += CYCLES_PER_FRAME;
    State& s = *n.s;
    set_pads(s, pads);
    Cpu c = s.cpu;  // the core is much faster with the registers in a local copy
    while (!c.frame_done && watched_step(n, c)) {
    }
    s.cpu = c;
}
