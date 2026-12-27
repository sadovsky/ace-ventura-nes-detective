// scan: ordinary play first, then random play from saved states, then every suspicious jump again.
#pragma once
#include "hits.h"
#include "job.h"
#include "pads.h"

// A saved state: `upto` frames of a script, or a stretch of random pads after another state.
struct Node {
    int parent = -1, script = -1, upto = 0;
    u64 seed = 0;
    int mode = 0, frames = 0;
    int total = 0;  // frames from power-on
    bool cheat = false;
    Snap snap;
    int used = 0;
};

struct Scan {
    Job job;
    double budget;  // frames to play in all
    Rng rng;
    string pads_dir;
    FILE* out;

    vector<Node> pool;
    std::unordered_set<u64> situations;
    u64 frames = 0;
    bool script_jammed = false;
    int bursts = 0;
    u32 script_coverage = 0;
    size_t script_states = 0;

    static u64 situation() {
        u64 h = 7;
        for (u64 p : pages_run) h = mix64(h, p);
        return h;
    }
    static void clear_pages() { memset(pages_run, 0, sizeof pages_run); }

    // Step 1. The scripts teach which jumps are normal and give states to start from.
    void play_scripts() {
        double start = played_frames(), limit = budget * 0.35;
        for (size_t i = 0; i < scripts.size() && played_frames() - start < limit; i++) {
            Script& script = scripts[i];
            forget_events();
            clear_pages();
            u32 seen = covered_count;
            int every = std::max(60, script.frames / 40), f = 0;
            bool jam = false;
            double script_start = played_frames();
            Nes n = view(cur);
            play_script(script, [&](u32 pads) {
                n = view(cur);
                event_frame = f;
                frame(n, pads);
                f++;
                frames++;
                if (cur.st.cpu.jammed) {
                    jam = true;
                    return false;
                }
                if (f % every == 0) {
                    bool fresh = situations.insert(situation()).second;
                    if ((fresh || covered_count != seen) && pool.size() < 1500) {
                        seen = covered_count;
                        Node node;
                        node.script = i;
                        node.upto = node.frames = node.total = f;
                        node.cheat = script.cheat;
                        node.snap = cur;
                        pool.push_back(std::move(node));
                    }
                    clear_pages();
                }
                if (f % 256) return true;
                return played_frames() - start <= limit && played_frames() - script_start <= budget * 0.12;
            });
            if (jam && !script.cheat) script_jammed = true;
            for (auto& e : events) {
                Hit& h = hits[key_of(e)];
                if (!h.n) h.e = e;
                h.n++;
                h.base += !script.cheat || !jam;
                h.jams += jam;
            }
        }
        // The first 40 frames after power-on count as known, too.
        Snap boot;
        power_on(boot);
        Nes n = view(boot);
        for (int i = 0; i < 40; i++) frame(n, 0);
        events.clear();
        if (pool.empty()) add_power_on_state();
        script_coverage = covered_count;
        script_states = pool.size();
    }

    void add_power_on_state() {
        const int wait = 120;
        power_on(cur);
        Nes n = view(cur);
        for (int i = 0; i < wait; i++) frame(n, 0);
        events.clear();
        scripts.push_back(idle_script(wait));
        Node node;
        node.script = scripts.size() - 1;
        node.upto = node.frames = node.total = wait;
        node.snap = cur;
        pool.push_back(std::move(node));
    }

    // Step 2. One stretch of random pads after another, each from a state of the pool.
    void play_random() {
        while (played_frames() < budget) play_burst();
    }

    void play_burst() {
        int start = -1;  // of five random states, the least used
        for (int i = 0; i < 5; i++) {
            int c = rng.n(pool.size());
            if (start < 0 || pool[c].used < pool[start].used) start = c;
        }
        pool[start].used++;
        cur = pool[start].snap;
        Nes n = view(cur);

        static const int modes[] = {MODE_WALK, MODE_WALK, MODE_WALK, MODE_OPPOSITES, MODE_OPPOSITES, MODE_CHAOS, MODE_CHAOS,
                                    MODE_MENU, MODE_MENU, MODE_SWEEP, MODE_HOLD2, MODE_HOLD2};
        int mode = modes[rng.n(12)];
        int longest = rng.n(3) ? 400 : 1200;
        int len = 60 + rng.n(longest);
        u64 seed = rng.seed();
        vector<u16> pads = random_pads(seed, mode, len);

        forget_events();
        clear_pages();
        u32 coverage = covered_count;
        int stop = len;
        int first = -1;  // the first suspicious event
        size_t seen = 0;
        for (int f = 0; f < stop; f++) {
            if (f == len - 30) clear_pages();  // the situation at the end is what counts
            event_frame = f;
            frame(n, pads[f]);
            frames++;
            for (; seen < events.size(); seen++) {
                if (first >= 0 || events[seen].kind == E_ENDING || benign(hits[key_of(events[seen])])) continue;
                // Something odd: play on for a while without new presses, to see whether the game survives it.
                first = seen;
                stop = std::min(len + 200, f + 300);
                if ((int)pads.size() < stop) pads.resize(stop, 0);
            }
            if (cur.st.cpu.jammed) break;
        }
        bool jam = cur.st.cpu.jammed;
        for (size_t i = 0; i < events.size(); i++) record(events[i], (int)i == first, jam, start, seed, mode, len);
        bursts++;
        if (first >= 0 || jam) return;

        // Keep the state if it brought new code or a new situation.
        bool fresh = situations.insert(situation()).second;
        bool keep = covered_count != coverage || (fresh && rng.n(2));
        if (!keep || pool.size() >= 5000 || pool[start].total + len >= 80000) return;
        Node node;
        node.parent = start;
        node.seed = seed;
        node.mode = mode;
        node.frames = len;
        node.total = pool[start].total + len;
        node.cheat = pool[start].cheat;
        node.snap = cur;
        pool.push_back(std::move(node));
    }

    void record(const Event& e, bool primary, bool jam, int start, u64 seed, int mode, int len) {
        Hit& h = hits[key_of(e)];
        h.n++;
        h.primary += primary;
        if (primary) {
            h.jams += jam;
            h.undoc += undoc_count > 0;
        }
        int total = pool[start].total + e.frame;
        bool cheat = pool[start].cheat;
        // Keep the best example: no memory writes, then the earliest.
        bool better = h.node < 0 || (h.cheat && !cheat) || (h.cheat == cheat && total < h.total && (primary || !h.primary));
        if (!better) return;
        h.e = e;
        h.node = start;
        h.seed = seed;
        h.mode = mode;
        h.frames = len;
        h.total = total;
        h.cheat = cheat;
    }

    // Step 3. Each suspicious jump again from power-on, then with changed pads.
    struct Check {
        int repeat = -1;          // 1: the same jump came again from power-on. -1: not tried
        int trials = 0, same = 0;  // tries with changed pads, and how many still jumped
        std::set<u32> targets;    // where those went
        u16 vary = 0;             // bit i: byte i at the target changed
        int without_ram = -1;     // 1: the jump comes without RAM at $6000-$7FFF, too. -1: not tried
    };

    void report() {
        vector<pair<Key, Hit*>> found;
        size_t normal = 0;
        for (auto& h : hits) {
            if (h.second.node >= 0 && !h.second.base) found.push_back({h.first, &h.second});
            else normal++;
        }
        std::sort(found.begin(), found.end(), [](auto& a, auto& b) { return score(*a.second) > score(*b.second); });
        size_t code = std::count_if(marks.begin(), marks.end(), [](u8 m) { return m & MARK_CODE; });
        fprintf(out,
                "{\"slug\":\"%s\",\"mapper\":%d,\"frames\":%llu,\"scripts\":%zu,\"basepool\":%zu,\"pool\":%zu,\"bursts\":%d,"
                "\"basecov\":%u,\"cov\":%u,\"codestarts\":%zu,\"basejam\":%d,\"keys\":%zu,\"basekeys\":%zu}\n",
                job.name.c_str(), rom.ci.mapper, (unsigned long long)frames, scripts.size(), script_states, pool.size(), bursts,
                script_coverage, covered_count, code, script_jammed, found.size(), normal);
        double start = played_frames(), limit = 150000 + budget * 0.2;
        for (size_t i = 0; i < found.size(); i++) {
            Hit& h = *found[i].second;
            Check check;
            if (i < 25 && played_frames() - start < limit && score(h) > 0) check = play_again(h);
            print_hit(h, check);
        }
    }

    // Goes to a pool state from power-on and returns the pads that lead there.
    vector<u16> go_to(int node) {
        vector<int> path;
        for (int i = node; i >= 0; i = pool[i].parent) path.push_back(i);
        std::reverse(path.begin(), path.end());
        const Node& root = pool[path[0]];
        vector<u16> all;
        play_script(scripts[root.script], [&](u32 pads) {
            if ((int)all.size() >= root.upto) return false;
            Nes n = view(cur);
            event_frame = all.size();
            frame(n, pads);
            all.push_back(pads);
            return true;
        });
        Nes n = view(cur);
        for (size_t i = 1; i < path.size(); i++) {
            const Node& p = pool[path[i]];
            for (u16 pads : random_pads(p.seed, p.mode, p.frames)) {
                frame(n, pads);
                all.push_back(pads);
            }
        }
        return all;
    }

    // Plays pads from `start` until an event like `like` comes.
    static bool provoke(const Snap& start, const vector<u16>& pads, const Event& like, Event& got) {
        cur = start;
        events.clear();
        in_ram = false;
        Nes n = view(cur);
        for (size_t f = 0; f < pads.size(); f++) {
            event_frame = f;
            frame(n, pads[f]);
            for (auto& e : events)
                if (e.kind == like.kind && (e.from == like.from || e.from >> 24)) {
                    got = e;
                    return true;
                }
            if (cur.st.cpu.jammed) return false;
        }
        return false;
    }

    Check play_again(const Hit& h) {
        const Event& e = h.e;
        Check check;
        vector<u16> all = go_to(h.node);
        vector<u16> pads = random_pads(h.seed, h.mode, h.frames);
        pads.resize(e.frame + 1, 0);
        const Snap start = cur;

        Event got;
        check.repeat = provoke(start, pads, e, got) && !memcmp(got.bytes, e.bytes, 16) && got.to == e.to;
        for (; check.trials < 48; check.trials++) {
            vector<u16> changed = change_some(pads, check.trials);
            if (!provoke(start, changed, e, got)) continue;
            check.same++;
            check.targets.insert(got.to);
            if (got.to != e.to) continue;
            for (int i = 0; i < 16; i++)
                if (got.bytes[i] != e.bytes[i]) check.vary |= 1 << i;
        }
        all.insert(all.end(), pads.begin(), pads.end());
        char name[300];
        snprintf(name, sizeof name, "%s/%s-%s-%x-%x.pads", pads_dir.c_str(), job.name.c_str(), KIND_NAME[e.kind], e.from, e.to);
        write_pads(name, all);
        if (check_cart_ram && check.repeat == 1) check.without_ram = comes_without_cart_ram(h, all);
        return check;
    }

    // The same presses from power-on on a cartridge without RAM. This check must not change the rest of the scan,
    // so it puts back everything that it touches.
    bool comes_without_cart_ram(const Hit& h, const vector<u16>& pads) {
        int root = h.node;
        while (pool[root].parent >= 0) root = pool[root].parent;
        auto saved = std::make_tuple(played_cycles, covered, covered_count, event_frame, undoc_count);
        auto saved_ram = std::make_tuple(in_ram, ram_entry, ram_entry_at_int, int_count);
        u16 saved_returns[8];
        u64 saved_pages[4];
        memcpy(saved_returns, int_return, sizeof int_return);
        memcpy(saved_pages, pages_run, sizeof pages_run);
        u32 size = rom.ci.prg_ram_size;

        remove_cart_ram();
        forget_events();
        const Script& script = scripts[pool[root].script];
        size_t f = 0;
        auto play = [&](u32 held) {
            Nes n = view(cur);
            event_frame = f++;
            events.clear();
            frame(n, held);
            return !cur.st.cpu.jammed;
        };
        // The script first, because it may write to memory. After that the presses alone.
        play_script(script, [&](u32 held) { return (int)f < pool[root].upto && play(held); });
        while (f < pads.size() && !cur.st.cpu.jammed) play(pads[f]);
        bool found = false;
        if (f == pads.size())
            for (auto& e : events) found |= e.kind == h.e.kind && e.from == h.e.from && e.to == h.e.to;

        rom.ci.prg_ram_size = size;
        std::tie(played_cycles, covered, covered_count, event_frame, undoc_count) = saved;
        std::tie(in_ram, ram_entry, ram_entry_at_int, int_count) = saved_ram;
        memcpy(int_return, saved_returns, sizeof int_return);
        memcpy(pages_run, saved_pages, sizeof pages_run);
        return found;
    }

    // Other presses shortly before the jump: the last 12 frames in the first 24 tries, the last 90 after that.
    static vector<u16> change_some(vector<u16> pads, int trial) {
        int window = std::min((int)pads.size(), trial < 24 ? 12 : 90);
        Rng r{(u64)trial + 99};
        for (int j = 0; j < 1 + trial % 6; j++) {
            int at = pads.size() - 1 - r.n(window);
            int len = 1 + r.n(6);
            u16 b = r.next();
            if (trial % 3) b &= 0x00FF;  // controller 1 only
            for (int i = at; i < at + len && i < (int)pads.size(); i++) pads[i] = b;
        }
        pads.resize(pads.size() + 30, 0);
        return pads;
    }

    void print_hit(const Hit& h, const Check& check) {
        const Event& e = h.e;
        char bytes[33];
        for (int i = 0; i < 16; i++) snprintf(bytes + 2 * i, 3, "%02x", e.bytes[i]);
        int root = h.node;
        while (pool[root].parent >= 0) root = pool[root].parent;
        string name = scripts[pool[root].script].name.substr(0, 90);
        for (char& c : name)
            if (c == '"' || c == '\\' || (u8)c < 32) c = ' ';
        fprintf(out,
                "{\"kind\":\"%s\",\"score\":%d,\"from\":\"%x\",\"fpc\":\"%04x\",\"op\":\"%02x\",\"ptr\":\"%04x\",\"to\":\"%x\",\"tpc\":\"%04x\","
                "\"axys\":\"%02x%02x%02x%02x\",\"bytes\":\"%s\",\"n\":%d,\"primary\":%d,\"jams\":%d,\"undoc\":%d,\"benign\":%d,"
                "\"total\":%d,\"cheat\":%d,\"mode\":%d,\"repeat\":%d,\"trials\":%d,\"same\":%d,\"targets\":%zu,\"vary\":\"%04x\",\"noram\":%d,\"root\":\"%s\"}\n",
                KIND_NAME[e.kind], score(h), e.from, e.from_pc, e.op, e.ptr, e.to, e.to_pc, e.a, e.x, e.y, e.sp, bytes, h.n, h.primary,
                h.jams, h.undoc, benign(h), h.total, h.cheat, h.mode, check.repeat, check.trials, check.same, check.targets.size(),
                check.vary, check.without_ram, name.c_str());
    }
};

// scan JOB FRAMES SEED OUT.jsonl PADS_DIR
// Nobody presses anything: does the stack wrap all the same? Then a wrapped stack is normal for this game.
static int quiet_main(int argc, char** argv) {
    if (argc != 3) return 2;
    string error = load_job(read_job(argv[0]));
    if (!error.empty()) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    power_on(cur);
    Nes n = view(cur);
    int wraps = 0;
    for (int f = 0; f < atoi(argv[1]) && !cur.st.cpu.jammed; f++) {
        forget_events();
        frame(n, 0);
        for (auto& e : events) wraps += e.kind == E_STACK;
    }
    FILE* out = fopen(argv[2], "w");
    if (!out) {
        perror(argv[2]);
        return 1;
    }
    fprintf(out, "%d\n", wraps);
    return fclose(out) ? 1 : 0;
}

static int scan_main(int argc, char** argv) {
    if (argc != 5) return 2;
    Scan scan;
    scan.job = read_job(argv[0]);
    scan.budget = atof(argv[1]);
    scan.rng.s = strtoull(argv[2], nullptr, 10);
    scan.pads_dir = argv[4];
    string error = load_job(scan.job);
    if (!error.empty()) {
        fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    scan.out = fopen(argv[3], "w");
    if (!scan.out) {
        perror(argv[3]);
        return 1;
    }
    scan.play_scripts();
    scan.play_random();
    scan.report();
    fclose(scan.out);
    return 0;
}
