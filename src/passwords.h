// passwords: random passwords straight into a game's own check.
// The game is stopped at the start of its password routine, random letters are written into the bytes that the
// routine reads, and the game goes on. Passwords that take a rare path are played on with random pads.
#pragma once
#include "hits.h"
#include "job.h"
#include "pads.h"

struct Entry {
    u32 offset;
    string name;
    int n = 0;  // times reached
};
// The console at some moment, and how it got there.
struct Moment {
    Snap snap;
    vector<u16> pads;
    bool cheat;
    string root;
};
// Letters for one buffer of one routine.
struct Target {
    int entry;
    vector<int> buffer;  // addresses
    vector<u8> letters;  // values to try
    std::map<u64, int> endings;  // situations after the check, and how often
    long tries = 0, rare = 0, accepted = 0;
    int plays = 0;
    vector<u32> times_run;  // per ROM byte
};

struct PasswordFuzzer {
    Job job;
    double budget;
    Rng rng;
    string out_path;
    FILE* out;

    vector<Entry> entries;
    vector<u8> entry_at, password_code;       // per ROM byte: entry number + 1; belongs to the password screen
    vector<pair<int, string>> named_buffers;  // RAM addresses the listing calls a password
    std::map<int, vector<Moment>> reached;    // up to 40 moments per entry
    vector<Moment> on_screen, elsewhere;      // moments where password code ran, and others early in the game
    bool ran_password_code = false;
    vector<Target> targets;
    std::map<Key, string> how;
    vector<u32> stamp;
    u32 stamp_now = 0;

    // Lines: "E offset name" password routine, "C offset name" other code of that screen, "R address name" its RAM. Hex.
    void read_entries(const string& path) {
        size_t size = rom.prg.size();
        entry_at.assign(size, 0);
        password_code.assign(size, 0);
        stamp.assign(size + 8192 * 4, 0);
        std::ifstream in(path);
        string line;
        while (std::getline(in, line)) {
            std::istringstream ss(line);
            char kind = 0;
            u32 a = 0;
            string name;
            ss >> kind >> std::hex >> a >> name;
            if (kind == 'E' && a < size && entries.size() < 200) {
                entries.push_back({a, name});
                entry_at[a] = entries.size();
            }
            if ((kind == 'E' || kind == 'C') && a < size) password_code[a] = 1;
            if (kind == 'R') named_buffers.push_back({(int)a, name});
        }
    }

    // One frame, watching for the password code.
    void watch_frame(Nes& n, u32 pads, Moment& now) {
        played_cycles += CYCLES_PER_FRAME;
        State& s = *n.s;
        set_pads(s, pads);
        now.pads.push_back(pads);
        ran_password_code = false;
        while (!s.cpu.frame_done && !s.cpu.jammed) {
            if (s.cpu.pc >= 0x8000) {
                u32 off = rom_offset(n, s.cpu.pc);
                if (off < password_code.size()) {
                    if (password_code[off]) ran_password_code = true;
                    if (entry_at[off]) note_entry(entry_at[off] - 1, now);
                }
            }
            Cpu c = s.cpu;
            step(n, c);
            s.cpu = c;
        }
    }

    void note_entry(int e, const Moment& now) {
        auto& list = reached[e];
        int n = ++entries[e].n;
        Moment m{cur, now.pads, now.cheat, now.root};
        if (list.size() < 40) list.push_back(std::move(m));
        else if (n % 7 == 0) list[n / 7 % 40] = std::move(m);
    }

    // Step 1: the scripts, as in the scan.
    void play_scripts() {
        for (size_t i = 0; i <= scripts.size() && played_frames() < budget * 0.3; i++) {
            Script script = i < scripts.size() ? scripts[i] : idle_script(200);
            Moment now{Snap(), {}, script.cheat, script.name};
            double start = played_frames();
            int f = 0;
            play_script(script, [&](u32 pads) {
                Nes n = view(cur);
                watch_frame(n, pads, now);
                if (ran_password_code && f % 5 == 0 && on_screen.size() < 300)
                    on_screen.push_back({cur, now.pads, now.cheat, now.root});
                else if (f % 97 == 0 && elsewhere.size() < 300 && f < 6000)
                    elsewhere.push_back({cur, now.pads, now.cheat, now.root});
                bool stop = cur.st.cpu.jammed || f > 40000 || (f % 128 == 0 && played_frames() - start > budget * 0.08);
                f++;
                return !stop;
            });
        }
    }

    // Step 2: random menu play, mostly from where password code ran.
    void play_menus() {
        double start = played_frames();
        while (played_frames() - start < budget * 0.25) {
            auto& list = !on_screen.empty() && rng.n(8) ? on_screen : elsewhere;
            if (list.empty()) break;
            Moment now = list[rng.n(list.size())];
            if (now.pads.size() > 20000 && rng.n(4)) continue;
            cur = now.snap;
            Nes n = view(cur);
            int len = 100 + rng.n(900);
            int mode = rng.n(3) ? MODE_MENU : MODE_CHAOS;
            u64 seed = rng.seed();
            vector<u16> pads = random_pads(seed, mode, len);
            for (int f = 0; f < len && !cur.st.cpu.jammed; f++) {
                watch_frame(n, pads[f], now);
                if (!ran_password_code || rng.n(40)) continue;
                Moment m{cur, now.pads, now.cheat, now.root};
                if (on_screen.size() < 400) on_screen.push_back(std::move(m));
                else on_screen[rng.n(400)] = std::move(m);
            }
        }
    }

    // The address an instruction reads or writes, or -1.
    static int data_address(Nes& n, const Cpu& c, u8 op, bool& reads) {
        if (op == JSR || op == JMP || op == JMP_IND) return -1;
        int column = op & 0x1F;
        int zp = bus_peek(n, c.pc + 1);
        int abs16 = zp | bus_peek(n, c.pc + 2) << 8;
        const u8* ram = n.s->ram;
        bool store = (op & 0xE0) == 0x80 && ((column & 3) != 0 || op == 0x84 || op == 0x8C || op == 0x94);
        bool by_y = (op & 0xC0) == 0x80;  // STX and LDX use Y where the others use X
        reads = !store;
        switch (column) {
        case 0x04: case 0x05: case 0x06: return zp;
        case 0x14: case 0x15: return (zp + c.x) & 255;
        case 0x16: return (zp + (by_y ? c.y : c.x)) & 255;
        case 0x0C: case 0x0D: case 0x0E: return abs16;
        case 0x19: return (abs16 + c.y) & 0xFFFF;
        case 0x1C: case 0x1D: return (abs16 + c.x) & 0xFFFF;
        case 0x1E: return (abs16 + (op == 0xBE ? c.y : c.x)) & 0xFFFF;
        case 0x01: { u8 p = zp + c.x; return ram[p] | ram[(u8)(p + 1)] << 8; }
        case 0x11: return ((ram[zp] | ram[(u8)(zp + 1)] << 8) + c.y) & 0xFFFF;
        }
        return -1;
    }

    // Runs a routine to its return, or for two frames at most. `path`: the ROM bytes that ran as code.
    // `inputs`: RAM that it read before writing it. Returns false when the CPU stopped.
    bool run_routine(Nes& n, vector<u32>& path, std::map<int, int>* inputs) {
        u64 start = n.s->cpu.cyc;
        bool fine = run_routine_steps(n, path, inputs);
        played_cycles += n.s->cpu.cyc - start;
        return fine;
    }

    bool run_routine_steps(Nes& n, vector<u32>& path, std::map<int, int>* inputs) {
        State& s = *n.s;
        u8 first_sp = s.cpu.sp;
        int frames = 0;
        std::set<int> written;
        path.clear();
        stamp_now++;
        for (int i = 0; i < 90000; i++) {
            Cpu c = s.cpu;
            if (c.jammed) return false;
            if (c.pc >= 0x8000) {
                u32 off = rom_offset(n, c.pc);
                if (stamp[off] != stamp_now) {
                    stamp[off] = stamp_now;
                    path.push_back(off);
                }
            }
            if (inputs) note_input(n, c, *inputs, written);
            step(n, c);
            if (c.frame_done) {
                c.frame_done = 0;
                if (++frames >= 2) {
                    s.cpu = c;
                    return true;
                }
            }
            s.cpu = c;
            if (c.sp > first_sp && c.sp - first_sp < 0x40) return true;
        }
        return true;
    }

    static void note_input(Nes& n, const Cpu& c, std::map<int, int>& inputs, std::set<int>& written) {
        bool reads = true;
        int a = data_address(n, c, bus_peek(n, c.pc), reads);
        if (a < 0 || (a >= 0x2000 && a < 0x6000) || a >= 0x8000) return;
        if (a < 0x2000) a &= 0x7FF;
        if (!reads) written.insert(a);
        else if (!written.count(a) && !inputs.count(a)) inputs[a] = bus_peek(n, a);
    }

    // Step 3: which bytes hold the password? Runs of neighboring addresses that the routine reads.
    void find_buffers() {
        for (auto& [e, moments] : reached) {
            const char* name = entries[e].name.c_str();
            std::map<int, int> inputs;
            vector<u32> path;
            for (int k = 0; k < 3; k++) {
                cur = moments[rng.n(moments.size())].snap;
                Nes n = view(cur);
                run_routine(n, path, &inputs);
            }
            vector<vector<int>> runs;
            for (auto& input : inputs) {
                int a = input.first;
                if (a >= 0x1C0 && a < 0x200) continue;  // the stack
                if (runs.empty() || a > runs.back().back() + 2) {
                    runs.push_back({a});
                    continue;
                }
                if (a == runs.back().back() + 2) runs.back().push_back(a - 1);
                runs.back().push_back(a);
            }
            vector<pair<int, int>> best;  // -score, run
            for (size_t i = 0; i < runs.size(); i++) {
                int points = std::min<int>(runs[i].size(), 40);
                if (points < 3) continue;
                for (auto& b : named_buffers)
                    if (b.first >= runs[i][0] - 1 && b.first <= runs[i].back()) points += 100;
                best.push_back({-points, (int)i});
            }
            std::sort(best.begin(), best.end());
            if (best.empty()) fprintf(out, " %s: no buffer (%zu reads)\n", name, inputs.size());
            for (size_t i = 0; i < best.size() && i < 3; i++) {
                int points = -best[i].first;
                if (i && points < 100) break;  // more than one only if the listing names them
                add_target(e, runs[best[i].second], points > 100, moments);
            }
        }
    }

    void add_target(int e, vector<int> buffer, bool named, const vector<Moment>& moments) {
        Target t;
        t.entry = e;
        if (named) {  // start at the first named byte
            int low = 1 << 30;
            for (auto& b : named_buffers)
                if (b.first >= buffer[0] - 1 && b.first <= buffer.back()) low = std::min(low, b.first);
            buffer.erase(std::remove_if(buffer.begin(), buffer.end(), [&](int a) { return a < low; }), buffer.end());
        }
        if (buffer.size() > 64) buffer.resize(64);
        if (buffer.empty()) return;
        t.buffer = buffer;
        // Letters: the values seen there. If there are too few, a guess at the alphabet.
        std::set<int> letters;
        for (auto& m : moments) {
            cur = m.snap;
            Nes n = view(cur);
            for (int a : t.buffer) letters.insert(bus_peek(n, a));
        }
        if (letters.size() < 6) {
            int low = *letters.begin(), high = *letters.rbegin();
            if (high - low < 4 || high - low > 70) {
                low = 0;
                high = 31;
            }
            for (int i = low; i <= high; i++) letters.insert(i);
        }
        t.letters.assign(letters.begin(), letters.end());
        t.times_run.assign(stamp.size(), 0);
        fprintf(out, " %s: buf %x-%x (%zu) letters %zu %02x..%02x cheat%d\n", entries[e].name.c_str(), t.buffer[0], t.buffer.back(),
                t.buffer.size(), t.letters.size(), t.letters[0], t.letters.back(), moments[0].cheat);
        targets.push_back(t);
    }

    // Step 4: the passwords.
    void fuzz() {
        for (u64 i = 0; !targets.empty() && played_frames() < budget; i++) try_password(targets[i % targets.size()]);
    }

    void try_password(Target& t) {
        auto& moments = reached[t.entry];
        const Moment& from = moments[rng.n(moments.size())];
        cur = from.snap;
        Nes n = view(cur);
        vector<u8> password;
        bool partly = rng.n(4) == 0;  // change only a third of the letters
        for (int a : t.buffer) {
            u8 letter = partly && rng.n(3) ? bus_peek(n, a) : t.letters[rng.n(t.letters.size())];
            poke(n, a, letter);
            password.push_back(letter);
        }
        vector<u32> path;
        run_routine(n, path, nullptr);
        t.tries++;
        bool rare = false;
        for (u32 off : path) {
            if (t.times_run[off] * 60 < t.tries) rare = true;
            t.times_run[off]++;
        }
        // Play on after the first 30, after rare paths, and after one in 200 of the others.
        if (!rare || t.tries <= 30) {
            bool one_in_200 = rng.n(200) == 0;
            if (t.tries > 30 && !one_in_200) return;
        }
        t.rare += rare;
        if (rare && t.plays > 400 && rng.n(4)) return;
        t.plays++;
        play_on(t, from, password);
    }

    void play_on(Target& t, const Moment& from, const vector<u8>& password) {
        Nes n = view(cur);
        forget_events();
        u64 seed = rng.seed();
        int len = 230, mode = 0;
        bool jam = false;
        vector<u16> random;
        u32 coverage = covered_count;
        for (int f = 0; f < len; f++) {
            u32 pads = 0;
            if (f < 200) {
                // Confirm: A and Start in turn.
                if (f >= 16) pads = confirm(f, 24, 48, (f / 24) % 2);
            } else if (f < 230) {
                // Where did the password lead? A situation not seen often is worth playing on.
                if (f == 200) memset(pages_run, 0, sizeof pages_run);
                if (f == 229) {
                    u64 where = 7;
                    for (u64 p : pages_run) where = mix64(where, p);
                    int before = t.endings[where]++;
                    bool new_place = before * 6 < t.plays;
                    if (new_place || rng.n(12) == 0) {
                        t.accepted += new_place;
                        len = 3000;
                    }
                }
            } else {
                int i = f - 230;
                if (i % 500 == 0) {
                    static const int modes[] = {MODE_MENU, MODE_WALK, MODE_OPPOSITES, MODE_WALK, MODE_CHAOS, MODE_MENU, MODE_OPPOSITES};
                    mode = modes[(i / 500 + seed) % 7];
                    random = random_pads(seed + f, mode, 500);
                    if (i == 0 && covered_count == coverage && t.accepted > 150) break;
                }
                if (f < 1100 && f / 20 % 3 == 0) pads = confirm(f, 20, 60, true);
                else pads = random[i % 500];
            }
            event_frame = f;
            frame(n, pads);
            if (cur.st.cpu.jammed) {
                jam = true;
                break;
            }
        }
        record(t, from, password, seed, mode, jam);
    }

    static u32 confirm(int f, int period, int swap, bool on) {
        if (!on || f % period >= 3) return 0;
        return f / swap % 2 ? START_ : A_;
    }

    void record(const Target& t, const Moment& from, const vector<u8>& password, u64 seed, int mode, bool jam) {
        std::set<Key> done;
        bool first = true;
        for (auto& e : events) {
            Key k = key_of(e);
            if (!done.insert(k).second) continue;
            Hit& h = hits[k];
            h.n++;
            h.primary += first;
            if (first) {
                h.jams += jam;
                h.undoc += undoc_count > 0;
            }
            first = false;
            if (h.n > 1 && !(from.cheat < h.cheat)) continue;
            h.e = e;
            h.cheat = from.cheat;
            char text[200];
            snprintf(text, sizeof text, "%s f%d seed %llx mode %d prefix %zu pw ", entries[t.entry].name.c_str(), e.frame,
                     (unsigned long long)seed, mode, from.pads.size());
            string s = text;
            for (u8 letter : password) {
                snprintf(text, sizeof text, "%02x", letter);
                s += text;
            }
            how[k] = s + " | " + from.root.substr(0, 60);
            // The pads up to the password routine. The password itself has to be typed.
            if (e.kind == E_RAM || e.kind == E_IO || e.kind == E_JAM || e.kind == E_WRAM || jam) {
                snprintf(text, sizeof text, ".%s.%x-%x.pads", KIND_NAME[e.kind], e.from, e.to);
                write_pads(out_path + text, from.pads);
            }
        }
    }

    void print_reached() {
        fprintf(out, "%s m%d entries", job.name.c_str(), rom.ci.mapper);
        for (auto& e : entries) fprintf(out, " %s:%d", e.name.c_str(), e.n);
        fprintf(out, " | pwpool %zu\n", on_screen.size());
    }

    void print_hits() {
        for (auto& t : targets)
            fprintf(out, " %s tries %ld rare %ld played %d accepted %ld\n", entries[t.entry].name.c_str(), t.tries, t.rare, t.plays, t.accepted);
        vector<pair<int, Key>> order;
        for (auto& [k, h] : hits) {
            int rank = k.kind == E_RAM || k.kind == E_IO ? 0 : k.kind == E_JAM ? 1 : k.kind == E_WRAM ? 2 : 3;
            order.push_back({rank * 10 + !(h.jams || h.undoc), k});
        }
        std::sort(order.begin(), order.end());
        for (auto& [rank, k] : order) {
            const Hit& h = hits[k];
            fprintf(out, "HIT %s %x (%04x) %02x -> %x n%d/%d jam%d un%d c%d ", KIND_NAME[k.kind], h.e.from, h.e.from_pc, h.e.op, h.e.to, h.n,
                    h.primary, h.jams, h.undoc, h.cheat);
            for (int i = 0; i < 12; i++) fprintf(out, "%02x", h.e.bytes[i]);
            fprintf(out, " %s\n", how[k].c_str());
        }
    }
};

// passwords JOB ENTRIES FRAMES SEED OUT.txt
static int passwords_main(int argc, char** argv) {
    if (argc != 5) return 2;
    PasswordFuzzer fuzzer;
    fuzzer.job = read_job(argv[0]);
    fuzzer.budget = atof(argv[2]);
    fuzzer.rng.s = strtoull(argv[3], nullptr, 10);
    fuzzer.out_path = argv[4];
    string error = load_job(fuzzer.job);
    if (!error.empty()) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    fuzzer.out = fopen(argv[4], "w");
    if (!fuzzer.out) {
        perror(argv[4]);
        return 1;
    }
    fuzzer.read_entries(argv[1]);
    fuzzer.play_scripts();
    fuzzer.play_menus();
    fuzzer.print_reached();
    fuzzer.find_buffers();
    fuzzer.fuzz();
    fuzzer.print_hits();
    fclose(fuzzer.out);
    return 0;
}
