// Random button presses, in several styles. The same seed, mode and length give the same presses.
#pragma once
#include "console.h"

enum { A_ = 0x80, B_ = 0x40, SELECT_ = 0x20, START_ = 0x10, UP_ = 8, DOWN_ = 4, LEFT_ = 2, RIGHT_ = 1 };

enum PadMode {
    MODE_WALK,       // hold a direction for a while, press A and B
    MODE_CHAOS,      // any buttons at all, impossible directions included
    MODE_OPPOSITES,  // walk, with Up+Down or Left+Right mixed in
    MODE_MENU,       // short taps, one button at a time
    MODE_SWEEP,      // go through all button combinations in order
    MODE_HOLD2       // walk, with a fixed combination held on controller 2
};

static u8 random_direction(Rng& r) {
    static const u8 d[] = {RIGHT_, RIGHT_, RIGHT_, LEFT_, LEFT_, DOWN_, UP_, UP_ | RIGHT_, UP_ | LEFT_, DOWN_ | RIGHT_, DOWN_ | LEFT_, 0};
    return d[r.n(12)];
}

static vector<u16> random_pads(u64 seed, int mode, int frames) {
    Rng r{seed};
    vector<u16> out;
    out.reserve(frames);
    // The character of this stretch.
    bool menu = r.n(8) == 0;  // Start and Select allowed freely
    bool two = r.n(3) == 0;   // controller 2 plays too
    u8 hold2 = r.next();
    u32 fire = 1 + r.n(8);
    u8 sweep = r.next();
    u32 bias = r.n(4);        // 0: mostly to the right

    while ((int)out.size() < frames) {
        u8 one = 0, other = 0;
        int len = 1;
        switch (mode) {
        case MODE_WALK:
        case MODE_OPPOSITES:
        case MODE_HOLD2:
            if (bias == 0) one = r.n(3) ? (u8)RIGHT_ : random_direction(r);
            else one = random_direction(r);
            len = 4 + r.n(40);
            if (mode == MODE_OPPOSITES && r.n(3) == 0) one |= r.n(2) ? UP_ | DOWN_ : LEFT_ | RIGHT_;
            if (two) {
                other = random_direction(r);
                if (r.n(2)) other |= r.next() & (A_ | B_);
            }
            if (mode == MODE_HOLD2) other = hold2;
            for (int i = 0; i < len && (int)out.size() < frames; i++) {
                u8 now = one;
                if (r.n(8) < fire) now |= r.next() & (A_ | B_);
                if (r.n(400) == 0) now |= START_;
                if (r.n(200) == 0) now |= SELECT_;
                out.push_back(now | other << 8);
            }
            continue;
        case MODE_CHAOS:
            one = r.next();
            other = two ? r.next() : 0;
            if (!menu) {
                one &= ~(SELECT_ | START_);
                if (r.n(40) == 0) one |= START_ << r.n(2);
            }
            len = 1 + r.n(12);
            break;
        case MODE_MENU: {
            static const u8 taps[] = {RIGHT_, LEFT_, DOWN_, UP_, RIGHT_, DOWN_, A_, A_, B_, START_, SELECT_, UP_};
            one = taps[r.n(12)];
            if (two && r.n(2)) {
                other = one;
                if (r.n(2)) one = 0;
            }
            int gap = 2 + r.n(10);
            len = 1 + r.n(4);
            for (int i = 0; i < len + gap; i++) out.push_back(i < len ? one | other << 8 : 0);
            continue;
        }
        case MODE_SWEEP:
            one = sweep;
            sweep += hold2 | 1;
            if (!menu) one &= ~START_;
            other = two ? (u8)~one : 0;
            len = 1 + r.n(6);
            break;
        }
        for (int i = 0; i < len; i++) out.push_back(one | other << 8);
    }
    out.resize(frames);
    return out;
}
