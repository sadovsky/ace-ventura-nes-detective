// The job file: which ROM, its code marks, and input scripts that show ordinary play.
//
//   name
//   path of the ROM
//   path of the marks, one byte per PRG byte (detector.h)
//   o no-cart-ram  leave out the RAM at $6000-$7FFF
//   o check-cart-ram  leave it in, but test for each hit whether the jump needs it
//   o old-start    start the console as multitap does, not as NesHawk
//   S 0 name       a script starts; 1 = it writes to memory, so what it finds may be impossible for a player
//   p 80 12        hold these buttons (hex, controller 1 | controller 2 << 8) for 12 frames
//   k 45 3         write 3 to address $45 (hex)
//   h 45 3         keep writing it on every frame
//   r 0 0          stop that
#pragma once
#include "detector.h"

struct Token {
    char kind;
    int a, b;
};
struct Script {
    bool cheat = false;
    string name;
    vector<Token> tokens;
    int frames = 0;
};
struct Job {
    string name, rom_path, marks_path;
};
static vector<Script> scripts;
static bool no_cart_ram, check_cart_ram;

static Job read_job(const string& path) {
    std::ifstream in(path);
    Job job;
    string line;
    std::getline(in, job.name);
    std::getline(in, job.rom_path);
    std::getline(in, job.marks_path);
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        char kind = 0;
        ss >> kind;
        if (kind == 'o') {
            string option;
            ss >> option;
            if (option == "no-cart-ram") no_cart_ram = true;
            if (option == "check-cart-ram") check_cart_ram = true;
            if (option == "old-start") g_old_power = true;
        } else if (kind == 'S') {
            Script s;
            int cheat = 0;
            ss >> cheat;
            s.cheat = cheat;
            std::getline(ss, s.name);
            scripts.push_back(s);
        } else if (kind && !scripts.empty()) {
            Token t{kind, 0, 0};
            ss >> std::hex >> t.a;
            if (kind == 'p') {
                ss >> std::dec >> t.b;
                scripts.back().frames += t.b;
            } else {
                ss >> std::hex >> t.b;
            }
            scripts.back().tokens.push_back(t);
        }
    }
    // Real play before play with memory writes, short scripts before long ones.
    std::stable_sort(scripts.begin(), scripts.end(), [](const Script& a, const Script& b) {
        return a.cheat != b.cheat ? a.cheat < b.cheat : a.frames < b.frames;
    });
    return job;
}

// Loads the ROM and its marks. Returns an empty string, or what went wrong.
static string load_job(const Job& job) {
    string error = rom_load(rom, job.rom_path);
    if (!error.empty()) return error;
    if (no_cart_ram) remove_cart_ram();
    marks = read_file(job.marks_path);
    if (marks.size() != rom.prg.size())
        return "marks for " + std::to_string(marks.size()) + " bytes, but the PRG ROM has " + std::to_string(rom.prg.size());
    covered.assign(marks.size(), 0);
    return "";
}

static Script idle_script(int frames) {
    Script s;
    s.name = "power-on";
    s.tokens = {{'p', 0, frames}};
    s.frames = frames;
    return s;
}

// Movies were recorded on emulators that fill RAM with a pattern at power-on.
static bool is_movie(const Script& s) {
    return s.name.find(".fm2") != string::npos || s.name.find(".bk2") != string::npos;
}

// Plays a script. `play(pads)` runs one frame and returns false to stop.
template <class Play>
static void play_script(const Script& script, Play play) {
    power_on(cur);
    Nes n = view(cur);
    if (is_movie(script)) fill_ram_pattern(cur);
    vector<pair<int, int>> held;
    for (auto& t : script.tokens) {
        if (t.kind == 'k') poke(n, t.a, t.b);
        else if (t.kind == 'h') held.push_back({t.a, t.b});
        else if (t.kind == 'r') held.clear();
        else if (t.kind == 'p')
            for (int i = 0; i < t.b; i++) {
                for (auto& h : held) poke(n, h.first, h.second);
                if (!play((u32)t.a)) return;
            }
    }
}
