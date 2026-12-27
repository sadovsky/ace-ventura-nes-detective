// The console: one game on the multitap core, snapshots, a clock and a random number generator.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "cart.h"
#include "emu.h"

using std::pair;
using std::string;
using std::vector;

// SplitMix64. Everything random in this program comes from here, so a seed repeats a run.
struct Rng {
    u64 s;

    u32 next() {
        s += 0x9E3779B97F4A7C15ull;
        u64 z = s;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return (u32)((z ^ (z >> 31)) >> 16);
    }
    u32 n(u32 k) { return next() % k; }
    u64 seed() {
        u64 high = next();
        u64 low = next();
        return high << 32 | low;
    }
};

// The clock counts emulated time, not real time: a run is the same on a slow and on a fast computer.
static const u64 CYCLES_PER_FRAME = 29781;
static u64 played_cycles;

static double played_frames() { return (double)played_cycles / CYCLES_PER_FRAME; }

static Rom rom;

// multitap gives every cartridge RAM at $6000-$7FFF, also those that have none. With size 0 nothing answers there.
static void remove_cart_ram() { rom.ci.prg_ram_size = 0; }

// A complete state of the console.
struct Snap {
    State st;
    vector<u8> prg_ram, chr_ram;
};
static Snap cur;

static Nes view(Snap& s) {
    Nes n;
    n.s = &s.st;
    n.prg = rom.prg.data();
    n.chr = rom.chr.data();
    n.prg_ram = s.prg_ram.data();
    n.chr_ram = s.chr_ram.data();
    n.fb = nullptr;
    n.c = &rom.ci;
    return n;
}

static void power_on(Snap& s) {
    memset(&s.st, 0, sizeof s.st);
    s.prg_ram.assign(rom.ci.prg_ram_size, 0);
    s.chr_ram.assign(rom.ci.chr_ram_size, 0);
    Nes n = view(s);
    nes_power(n);
}

// Real consoles start with leftovers in RAM. This is the pattern FCEUX uses: 00 00 00 00 FF FF FF FF ...
static void fill_ram_pattern(Snap& s) {
    for (int a = 0; a < 2048; a++) s.st.ram[a] = a & 4 ? 255 : 0;
}

static void set_pads(State& s, u32 pads) {
    s.pads.buttons[0] = (u8)pads;
    s.pads.buttons[1] = (u8)(pads >> 8);
    s.pads.polled = 0;
    s.cpu.frame_done = 0;
}

static u16 peek16(Nes& n, u16 a) { return bus_peek(n, a) | bus_peek(n, (u16)(a + 1)) << 8; }

static void poke(Nes& n, int a, int v) {
    if (a < 0x2000) {
        n.s->ram[a & 0x7FF] = v;
    } else if (a >= 0x6000 && n.s->prg_kind[(a >> 13) - 3] == PAGE_RAM) {
        n.prg_ram[n.s->prg_off[(a >> 13) - 3] + (a & 0x1FFF)] = v;
    }
}

static bool in_rom(Nes& n, u16 pc) { return pc >= 0x6000 && n.s->prg_kind[(pc >> 13) - 3] == PAGE_ROM; }

static u32 rom_offset(Nes& n, u16 pc) { return n.s->prg_off[(pc >> 13) - 3] + (pc & 0x1FFF); }

static vector<u8> read_file(const string& path) {
    std::ifstream f(path, std::ios::binary);
    return vector<u8>(std::istreambuf_iterator<char>(f), {});
}

// A pads file is two bytes a frame from power-on: controller 1, controller 2.
// Bits: A 80, B 40, Select 20, Start 10, Up 08, Down 04, Left 02, Right 01.
static vector<u16> read_pads(const string& path) {
    vector<u8> b = read_file(path);
    vector<u16> pads(b.size() / 2);
    for (size_t i = 0; i < pads.size(); i++) pads[i] = b[2 * i] | b[2 * i + 1] << 8;
    return pads;
}

static bool write_pads(const string& path, const vector<u16>& pads) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    for (u16 p : pads) {
        fputc(p & 255, f);
        fputc(p >> 8, f);
    }
    return fclose(f) == 0;
}
