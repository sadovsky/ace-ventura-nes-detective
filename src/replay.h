// replay and trace: play a pads file from power-on.
#pragma once
#include "job.h"

static void write_picture(const string& path) {
    // One more frame, drawn, as a gray PGM file.
    vector<u16> screen(256 * 240);
    Nes n = view(cur);
    n.fb = screen.data();
    frame(n, 0);
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    fprintf(f, "P5\n256 240\n255\n");
    for (u16 p : screen) {
        int hue = p & 15, brightness = p >> 4 & 3;
        fputc(hue > 13 ? 0 : std::min(255, brightness * 64 + 20 + hue * 3), f);
    }
    fclose(f);
}

static bool start_replay(char** argv, vector<u16>& pads) {
    string error = load_job(read_job(argv[0]));
    pads = read_pads(argv[1]);
    if (error.empty() && pads.empty()) error = string(argv[1]) + ": no pads";
    if (!error.empty()) {
        fprintf(stderr, "%s\n", error.c_str());
        return false;
    }
    power_on(cur);
    if (!strcmp(argv[2], "pattern")) fill_ram_pattern(cur);
    return true;
}

// replay JOB PADS zero|pattern PICTURE|- [RAM address in hex ...]: every event, with the registers
static int replay_main(int argc, char** argv) {
    vector<u16> pads;
    if (argc < 4) return 2;
    if (!start_replay(argv, pads)) return 1;
    Nes n = view(cur);
    size_t seen = 0;
    for (size_t f = 0; f < pads.size() + 60 && !cur.st.cpu.jammed; f++) {
        u16 held = f < pads.size() ? pads[f] : 0;
        event_frame = f;
        frame(n, held);
        for (; seen < events.size(); seen++) {
            const Event& e = events[seen];
            printf("frame %d pads %04x: %s from %x (%04x) op %02x to %x, a %02x x %02x y %02x sp %02x, bytes ", e.frame, held,
                   KIND_NAME[e.kind], e.from, e.from_pc, e.op, e.to, e.a, e.x, e.y, e.sp);
            for (u8 b : e.bytes) printf("%02x", b);
            for (int i = 4; i < argc; i++) printf(" [%s]=%02x", argv[i], cur.st.ram[strtol(argv[i], nullptr, 16) & 2047]);
            puts("");
        }
    }
    printf("end: CPU %s at %04x\n", cur.st.cpu.jammed ? "stopped" : "running", cur.st.cpu.pc);
    if (strcmp(argv[3], "-")) write_picture(argv[3]);
    return 0;
}

// trace JOB PADS zero|pattern LINES: from the first jump below $2000, every instruction
static int trace_main(int argc, char** argv) {
    vector<u16> pads;
    if (argc != 4) return 2;
    if (!start_replay(argv, pads)) return 1;
    Nes n = view(cur);
    State& s = cur.st;
    int limit = atoi(argv[3]), printed = 0, rom_run = 0;
    bool on = false;
    for (size_t f = 0; f < pads.size() + 120 && !s.cpu.jammed && printed < limit; f++) {
        u16 held = f < pads.size() ? pads[f] : 0;
        set_pads(s, held);
        while (!s.cpu.frame_done && !s.cpu.jammed && printed < limit) {
            Cpu c = s.cpu;
            if (!on && c.pc < 0x2000) {
                on = true;
                printf("frame %zu, pads %04x: into %04x, bytes there:", f, held, c.pc);
                for (int i = 0; i < 64; i++) printf(" %02x", bus_peek(n, c.pc + i));
                printf("\n");
            }
            if (on) {
                rom_run = c.pc >= 0x8000 ? rom_run + 1 : 0;
                if (rom_run < 12) {  // a long run of ROM code is cut
                    printf("f%zu %04x: %02x %02x %02x  a %02x x %02x y %02x sp %02x p %02x\n", f, c.pc, bus_peek(n, c.pc),
                           bus_peek(n, c.pc + 1), bus_peek(n, c.pc + 2), c.a, c.x, c.y, c.sp, c.p);
                    printed++;
                }
                if (rom_run > 4000) {
                    printf("back in ROM\n");
                    limit = printed;
                }
            }
            step(n, c);
            s.cpu = c;
        }
    }
    if (!on) printf("no jump below $2000\n");
    printf("end: CPU %s at %04x\n", s.cpu.jammed ? "stopped" : "running", s.cpu.pc);
    return 0;
}
