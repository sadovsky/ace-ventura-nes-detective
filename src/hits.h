// Hits: events of the same kind between the same two places, collected over the whole run.
#pragma once
#include "detector.h"

struct Key {
    int kind;
    u32 from, to;
    bool operator<(const Key& o) const { return std::tie(kind, from, to) < std::tie(o.kind, o.from, o.to); }
};

static Key key_of(const Event& e) {
    Key k{e.kind, e.from, e.to};
    if (e.from >> 24) k.from &= 0x3000000;  // from outside ROM: the region is enough
    if (e.kind == E_STACK || e.kind == E_JAM || e.kind == E_RAMFAR) k.to = 0;
    if (e.kind == E_IO) k.to &= 0x3FFF000;
    return k;
}

struct Hit {
    Event e;          // the best example so far
    int n = 0;        // times seen
    int primary = 0;  // times it was the first odd thing of its stretch of play
    int jams = 0;     // of those: the CPU stopped afterwards
    int undoc = 0;    // of those: undocumented opcodes ran afterwards
    int base = 0;     // seen in ordinary play, so it is normal
    int node = -1;    // starting state of the example, and the pads that follow
    u64 seed = 0;
    int mode = 0, frames = 0;
    int total = 1 << 30;  // frames from power-on
    bool cheat = true;    // the example's start used memory writes
};
static std::map<Key, Hit> hits;

// Seen often and nothing bad came of it: most likely code that the listing missed.
static bool benign(const Hit& h) { return h.base || (h.n >= 12 && !h.jams && !h.undoc); }

static int score(const Hit& h) {
    static const int by_kind[] = {60, 50, 55, 8, 25, 20, 15, 5, 45};  // in the order of enum Kind
    int s = by_kind[h.e.kind];
    if (h.jams) s += 20;
    if (h.undoc) s += 15;
    s += h.primary ? 25 : -40;
    if (benign(h)) s -= 60;
    if (h.cheat) s -= 10;
    return s;
}
