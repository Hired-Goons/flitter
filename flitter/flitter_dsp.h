// flitter's filter core: a stereo state-variable filter with a low-pass / band-pass / high-pass morph,
// resonance, a soft knee and wet/dry mix.
//
// One file, compiled two ways: into the pack for the OP-1 (flitter.cpp) and into the Mac test program
// (host/flitter_test.cpp). It follows the base's rules for the audio thread (open-field docs/level-8.md):
//   - no standard library, no allocation, no floating point;
//   - no 64-bit multiply and no division by anything but a power of two (the module links no runtime);
//   - every sum held at full scale, and the filtered sound rounded into it by a soft knee, never clipped hard;
//   - no branches in the per-sample loop, so its cost does not depend on the sound.
//
// The filter is the "TPT" (topology-preserving transform) state-variable filter, as described by Andrew
// Simper (Cytomic) and Vadim Zavalishin. It stays stable right up to the top of the audio band, and one pass
// gives low-pass, band-pass and high-pass together, so the mode morph costs nothing extra.
//
// Speed. On the OP-1 (__bfin__) the per-sample arithmetic uses the Blackfin's own fractional multiply,
// saturating add and saturating shift, through GCC's Blackfin built-in functions: a few instructions each, where
// the portable versions take a dozen. Everywhere else (the Mac test program) the portable versions run. The test
// program also runs an exact model of the built-ins (FLITTER_MODEL_BFIN), so both paths are checked. The settings
// worked once a block always use the precise portable multiply: low cutoffs need every bit of it.
//
// Number formats:
//   audio      Q1.31 (full scale is +/-2^31), as the base hands it over
//   inside     the audio divided by 16 (HEADROOM_SHIFT), so resonance peaks up to +20 dB never wrap round
//   settings   Q28 (1.0 is 2^28): the filter coefficients, the output weights and the mix
#pragma once

#include "flitter_table.h"

typedef unsigned int flitter_u32;

enum {
    FLITTER_FRAMES = 64,                 // the base's block
    FLITTER_STEPS = 8,                   // the settings move 8 times a block...
    FLITTER_STEP_FRAMES = 8,             // ...once every 8 frames (5,512 times a second)
    FLITTER_STEP_SHIFT = 3,              // 2^3 = 8 steps
    FLITTER_HEADROOM_SHIFT = 4,          // 16x headroom inside the filter
    FLITTER_ONE = 1 << 28,               // 1.0 in Q28
};

// The four values, in the recipe's units (the base hands them over already scaled and LFO-moved).
enum { FLITTER_CUTOFF = 0, FLITTER_RESONANCE = 1, FLITTER_MODE = 2, FLITTER_MIX = 3 };

// The shift layer's four more values (base 65), by number. Their order is fixed for good: a sound keeps them by
// number, so later versions only add at the end. flit, spread and tangle are declared from v4 and come alive later.
enum { FLITTER_FLIT = 0, FLITTER_FOLLOW = 1, FLITTER_SPREAD = 2, FLITTER_TANGLE = 3, FLITTER_MORE = 4 };
// A fifth, behind the four on the knobs (v14): flit's rate, the length of its steps. Not on a knob: the pack's page
// steps through it at a click of the blue knob with shift held. A sound saved before it, a wagon, and an older base
// all play 16ths, as flit always did.
//   0 32nds, 1 16ths, 2 8ths, 3 quarter notes, 4 a bar of four beats, 5 random: each step's length drawn afresh
//   from a 32nd, a 16th, an 8th or a quarter, so the steps stay on the 32nds' grid
enum { FLITTER_RATE = 4, FLITTER_MORE_ALL = 5 };
enum { FLITTER_RATE_32 = 0, FLITTER_RATE_16 = 1, FLITTER_RATE_8 = 2, FLITTER_RATE_4 = 3, FLITTER_RATE_BAR = 4,
       FLITTER_RATE_RANDOM = 5, FLITTER_RATE_MOST = 5 };
enum { FLITTER_FOLLOW_MOST = 100 };
// spread: at 100 the left side's cutoff sits 100 steps below the knob's and the right side's 100 above (two octaves
// apart), and the right side's flit draws wholly its own random steps; between, it blends from the left's.
enum { FLITTER_SPREAD_MOST = 100, FLITTER_SPREAD_REACH = 1 };
// tangle: one knob for five links, each scaled by it and worked once a block; at 0 none acts.
//   1. louder, faster: the playing's level shortens flit's step, up to half (16ths to 32nds)
//   2. louder, wider: the level adds to spread, up to 100
//   3. each jump nudges mode: mode moves with flit's offset, up to 75 either way at flit and tangle 100
//   4. lower cutoff, more peak: up to 40 more resonance with the cutoff at the bottom, as far as 86 and no further
//   5. more peak, longer ring: follow's fall slows with resonance, up to about 2.4x at full
enum { FLITTER_TANGLE_MOST = 100, FLITTER_RING_MOST = 192 };
// flit: at 100, each step lands anywhere within 300 cutoff steps either side (about 3 octaves); a 16th at the
// unit's tempo between steps, gliding from one to the next.
enum {
    FLITTER_FLIT_MOST = 100,
    FLITTER_FLIT_REACH = 3,              // cutoff steps either side per unit of flit
    FLITTER_FLIT_GLIDE = 4,              // the glide moves 1/16 of the rest of the way each block: about 23 ms
    FLITTER_PERIOD_120 = 60211200u,      // a 96th at 120 beats a minute, as `period` has it
};
enum {
    FLITTER_RESONANCE_MOST = 100,
    FLITTER_MODE_MOST = 100,
    FLITTER_MIX_MOST = 100,
};

// Resonance and the damping k (the peak at the cutoff is 1/k):
//   0 to 80    k falls in even steps from sqrt 2 (a flat 0.707: the classic smooth corner, no peak) to 0.363 (+8.8 dB)
//   81 to 95   the edge of singing (v12): k falls by the same ratio each step (FLITTER_K_TOP), so the peak climbs
//              1.8 dB a step, from +10.6 dB at 81 through +27 dB at 90 to +36 dB at 95, with no lumps
//   96 to 100  k is below 0 (-0.014 to -0.05): the filter sings on its own at the cutoff, and keeps singing. The song's
//              level goes with the square root of -k: at 100 it is about 6 dB quieter than up to v14 (k -0.2), at 96 3 dB.
//              This is where to set it, not FLITTER_LIMIT_SCALE: raising that changes nothing above about 2 kHz, where
//              the scale is held at 1, and near 18 kHz it latches the loop onto a steady offset
// Past 80 a soft limiter rides inside the loop (the hot zone), so a loud sound at a high peak rounds off as an
// analogue filter's does, and the song settles at about a quarter of full scale instead of growing without end.
// Band-pass's output is kb v1 (v12). kb is k while k is above 1 (resonance to 35: the peak held at 1, as always);
// below, it is (k + 1) / 2: half way between a peak held at 1 (k v1, which loses level as the band narrows) and a
// skirt held still (v1). So band-pass keeps its level as resonance rises, and has a voice where k reaches 0. tangle may lift resonance as far as
// FLITTER_RES_TANGLE_MOST (a +20 dB peak, the most resonance had before self-oscillation) and no further.
enum {
    FLITTER_K_FLAT = 379625062,          // 1.41421 in Q28
    FLITTER_K_STEP = 3527815,            // the damping's fall a step of resonance, up to 80
    FLITTER_RES_HOT = 80,                // resonance above this is the hot zone: the table below, and the limiter
    FLITTER_RES_TANGLE_MOST = 86,        // as far as tangle's link 4 lifts resonance
    FLITTER_LIMIT_SCALE = 98069232,      // 0.25 / (16 g at 600 Hz) in Q28: see flitter_limit
    FLITTER_PER_50 = 5368709,            // 2^28 / 50, for the morph's halves
    FLITTER_PER_100 = 2684355,           // 2^28 / 100, for the mix
};

// The damping for resonance 81 to 100, in Q28 (see above; 96 on are below 0).
static const int FLITTER_K_TOP[20] = {
    79005411, 64084843, 51982100, 42165020, 34201945,
    27742737, 22503382, 18253506, 14806240, 12010007,
    9741857, 7902059, 6409715, 5199209, 4217312,
    -3681784, -6116781, -8551778, -10986775, -13421772,
};

// The settings one block works to, in the order they move. The filter needs a1, a2 and g; the output is
//   low * v2 + band * v1 + high * v0,
// which is the morph's blend of low-pass (v2), band-pass (kb v1) and high-pass (v0 - k v1 - v2)
// with k folded into the weights, so k needs no multiply of its own.
enum { S_A1, S_A2, S_G, S_LOW, S_BAND, S_HIGH, S_WET, FLITTER_SETTINGS };

struct FlitterState {
    int ic1[2], ic2[2];                  // the filter's two integrators, left and right
    int now[FLITTER_SETTINGS];           // the settings at the end of the last block (the left side's)
    int primed;                          // 0 until the first block has set `now`
    int env;                             // follow's envelope: the input's level, Q28 of full scale
    int kick;                            // follow's velocity kick (v4.1): the last notes' velocity, Q28, falling
    flitter_u32 notes_seen;              // the pack's count of the notes heard that this place has read
    flitter_u32 flit_clock;              // flit (v6): frames x 2^12 since its last step
    flitter_u32 flit_seed;               // flit's random number, never 0 once primed
    int flit_now, flit_to;               // flit's offset now and the one it glides to, in cutoff steps x 2^8
    flitter_u32 flit_tape;               // whether the tape was playing at the last block
    int flit_right_now, flit_right_to;   // spread (v7): the right side's flit, which parts from the left's with spread
    int right_now[FLITTER_SETTINGS];     // the right side's settings at the end of the last block
    int ring;                            // tangle (v8): how much follow's fall is slowed, 0 to 192, from the last block
    int hot;                             // whether the last block's resonance was past 80 (the limiter rides)
    flitter_u32 flit_length;             // v14, rate random: this step's length in 32nds (1, 2, 4 or 8); 0 before one is drawn
};

// What the unit is doing that the filter listens to, once a block.
struct FlitterPlaying {
    int velocity;                        // the hardest note begun for this place since the last block, 0 for none
    flitter_u32 period;                  // a 96th of a beat in samples x 2^18 (0: take 120 beats a minute)
    flitter_u32 playing;                 // not 0 while the tape plays
    flitter_u32 seed;                    // tells places apart, so each flits its own way
};
static inline FlitterPlaying flitter_playing(int velocity, flitter_u32 period = 0, flitter_u32 playing = 0,
                                             flitter_u32 seed = 0) {
    FlitterPlaying p = { velocity, period, playing, seed };
    return p;
}

// ---------------------------------------------------------------- the precise helpers, for the settings

// x * c / 2^28, from four 16-bit products: no 64-bit multiply. Exact to within a few units in the last place.
// The caller keeps the true result inside 32 bits.
static inline int flitter_mul_exact(int x, int c) {
    int xh = x >> 16, ch = c >> 16;
    int xl = (int)((flitter_u32)x & 0xffffu), cl = (int)((flitter_u32)c & 0xffffu);
    int high = xh * ch * 16;
    int middle = ((xh * cl) >> 12) + ((xl * ch) >> 12);
    int low = (int)(((flitter_u32)xl * (flitter_u32)cl) >> 28);
    return high + middle + low;
}

// 1 / d for d in Q28 between 1/4 and 8, in Q28. Newton-Raphson from the classic 48/17 - 32/17 d start, which
// is made for d in [1/2, 1): three rounds take the error below the last place. Runs once a block.
static inline int flitter_reciprocal(int d) {
    int shift = 0;                                            // d is scaled by 2^shift, so 1/d is too
    while (d < (FLITTER_ONE >> 1)) { d <<= 1; ++shift; }      // d now in [1/2, 1)
    while (d >= FLITTER_ONE) { d >>= 1; --shift; }
    int x = 758015092 - flitter_mul_exact(505343395, d);      // 48/17 and 32/17 in Q28
    for (int i = 0; i < 3; ++i) x = flitter_mul_exact(x, 2 * FLITTER_ONE - flitter_mul_exact(d, x));
    return shift >= 0 ? x << shift : x >> -shift;
}

static inline int flitter_held(int v, int least, int most) {
    return v < least ? least : v > most ? most : v;
}

// ---------------------------------------------------------------- the fast helpers, for every sample

#if defined(__bfin__)

// The Blackfin's own: a fractional multiply (a * b / 2^31), a saturating add and subtract, a saturating shift.
static inline int flitter_mul(int x, int c) { return __builtin_bfin_mult_fr1x32x32NS(x, c) * 8; }   // / 2^28
// The same, held at full scale where the true product would not fit (the shift saturates): for products that can
// pass full scale while the settings jump, as g v1 can at full resonance.
static inline int flitter_mul_held(int x, int c) { return __builtin_bfin_shl_fr1x32(__builtin_bfin_mult_fr1x32x32NS(x, c), 3); }
static inline int flitter_add(int a, int b) { return __builtin_bfin_add_fr1x32(a, b); }
static inline int flitter_sub(int a, int b) { return __builtin_bfin_sub_fr1x32(a, b); }
static inline int flitter_out(int x) { return __builtin_bfin_shl_fr1x32(x, FLITTER_HEADROOM_SHIFT); }

#elif defined(FLITTER_MODEL_BFIN)

// The test program's model of the built-ins above, for checking the OP-1's path on the Mac. The fractional
// multiply's result is a * b / 2^31, truncated, as the Blackfin's 32 x 32 sequence gives it.
static inline int flitter_mul(int x, int c) { return (int)(((long long)x * c) >> 31) * 8; }
static inline int flitter_sat(long long v) { return v > 2147483647LL ? 2147483647 : v < -2147483648LL ? (int)-2147483648LL : (int)v; }
static inline int flitter_add(int a, int b) { return flitter_sat((long long)a + b); }
static inline int flitter_sub(int a, int b) { return flitter_sat((long long)a - b); }
static inline int flitter_out(int x) { return flitter_sat((long long)x * 16); }
static inline int flitter_mul_held(int x, int c) { return flitter_sat((((long long)x * c) >> 31) * 8); }

#else

// Portable: a + b and a - b held at full scale, with no branch; the multiply as precise as the settings'.
static inline int flitter_mul(int x, int c) { return flitter_mul_exact(x, c); }

static inline int flitter_add(int a, int b) {
    flitter_u32 s = (flitter_u32)a + (flitter_u32)b;
    flitter_u32 over = 0u - ((~((flitter_u32)a ^ (flitter_u32)b) & ((flitter_u32)a ^ s)) >> 31);
    flitter_u32 most = ((flitter_u32)a >> 31) + 0x7fffffffu;
    return (int)((s & ~over) | (most & over));
}

static inline int flitter_sub(int a, int b) {
    flitter_u32 s = (flitter_u32)a - (flitter_u32)b;
    flitter_u32 over = 0u - ((((flitter_u32)a ^ (flitter_u32)b) & ((flitter_u32)a ^ s)) >> 31);
    flitter_u32 most = ((flitter_u32)a >> 31) + 0x7fffffffu;
    return (int)((s & ~over) | (most & over));
}

// x * 16, held at full scale: from inside the filter back to the audio's level.
static inline int flitter_out(int x) {
    int y = flitter_add(x, x);
    y = flitter_add(y, y);
    y = flitter_add(y, y);
    return flitter_add(y, y);
}

// x * c / 2^28 held at full scale: worked as x/8 (which always fits) and doubled back three times with saturation.
static inline int flitter_mul_held(int x, int c) {
    int y = flitter_mul_exact(x >> 3, c);
    y = flitter_add(y, y);
    y = flitter_add(y, y);
    return flitter_add(y, y);
}

#endif

// The soft knee, worked inside the filter's headroom, where full scale is 2^27 (FLITTER_FULL).
// With u the sound in units of full scale: s(u) = u - (4/27) u^3 for |u| up to 1.5, and +/-1 beyond.
// s(0) = 0 with a slope of 1, so quiet sounds pass unchanged; s(1.5) = 1 with a slope of 0, so the sound
// rounds off into full scale with no corner, as an analogue stage does. At full scale (u = 1) it gives 0.85.
enum {
    FLITTER_FULL = 1 << 27,              // full scale inside the headroom
    FLITTER_KNEE = 201326592,            // 1.5 full scales: where the curve meets full scale
    FLITTER_CUBE = 39768216,             // 4/27 in Q28
};

static inline int flitter_soft(int y) {
    int u = y > FLITTER_KNEE ? FLITTER_KNEE : y < -FLITTER_KNEE ? -FLITTER_KNEE : y;
    int u2 = flitter_mul(u, u) * 2;                           // u^2, in units of FLITTER_FULL
    int u3 = flitter_mul(u2, u) * 2;                          // u^3, likewise
    return u - flitter_mul(u3, FLITTER_CUBE);
}
// What the knee takes off a sound inside its reach: (4/27) u^3, exactly 0 for a quiet one.
static inline int flitter_soft_cut(int y) {
    int u = y > FLITTER_KNEE ? FLITTER_KNEE : y < -FLITTER_KNEE ? -FLITTER_KNEE : y;
    int u2 = flitter_mul(u, u) * 2;
    int u3 = flitter_mul(u2, u) * 2;
    return flitter_mul(u3, FLITTER_CUBE);
}

// ---------------------------------------------------------------- follow: the cutoff moved by the playing

// follow blends two things the playing does (v4.1):
//   the level   the envelope takes the block's peak with a fast attack (half the way each block, about 3 ms to
//               settle) and lets go slowly (1/256 of the way each block, a time constant of about 370 ms), like a
//               vactrol: dense playing and loud passages hold the filter open;
//   the notes   each note start kicks the filter by its velocity (127 a full kick), even on top of a held note
//               whose level hides it, and the kick falls back on the same vactrol curve.
// The level counts half and the kick in full; the sum is held at full scale. At follow 100 a full-velocity note
// moves the cutoff about 470 steps (4.6 octaves), and 500 (4.9) with the level behind it.
enum {
    FLITTER_ATTACK_SHIFT = 1,
    FLITTER_RELEASE_SHIFT = 8,
    FLITTER_FOLLOW_STEPS = 5,            // cutoff steps per unit of follow at full scale
    FLITTER_CRUMBS = 1 << 16,            // integrators all this small in silence are let go (about -66 dB of full scale)
    FLITTER_PER_VELOCITY = 2113665,      // 2^28 / 127: a velocity as a share of full scale
    FLITTER_VELOCITY_MOST = 127,
};

// The block's peak, in Q28 of full scale: the largest size of a sample on either side.
static inline int flitter_peak(const int* left, const int* right, flitter_u32 frames) {
    flitter_u32 most = 0;
    for (flitter_u32 i = 0; i < frames; ++i) {
        flitter_u32 a = left[i] < 0 ? 0u - (flitter_u32)left[i] : (flitter_u32)left[i];
        flitter_u32 b = right[i] < 0 ? 0u - (flitter_u32)right[i] : (flitter_u32)right[i];
        most = a > most ? a : most;
        most = b > most ? b : most;
    }
    return (int)(most >> 3);                                  // 2^31 full scale becomes 2^28
}

// A fall of 1/256 of the way a block, rounded up so it comes all the way down.
// tangle (v8) can slow it: `slow` 0 to 192 takes that much of 256ths off each fall, so it rings longer (tangle reaches 150, about 2.4x as long);
// a fall of at least 1 is kept, so it still comes all the way down.
static inline int flitter_fall(int from, int to, int slow = 0) {
    int d = (from - to + (1 << FLITTER_RELEASE_SHIFT) - 1) >> FLITTER_RELEASE_SHIFT;   // at most 2^20
    return from - (d - ((d * slow) >> 8));
}

// Moves the envelope one block towards `peak` and the kick by `velocity` (the hardest note begun this block at this
// place, 0 for none), and answers follow's move of the cutoff in steps (flitter_follow: the cutoff with it added,
// held to the knob's range).
static inline int flitter_follow_move(int* env, int* kick, int peak, int velocity, int follow, int slow = 0) {
    int e = *env;
    e = peak > e ? e + ((peak - e) >> FLITTER_ATTACK_SHIFT) : flitter_fall(e, peak, slow);
    *env = e;
    int k = flitter_fall(*kick, 0, slow);
    int struck = flitter_held(velocity, 0, FLITTER_VELOCITY_MOST) * FLITTER_PER_VELOCITY;
    k = struck > k ? struck : k;
    *kick = k;
    // The level counts half and the note's kick in full, so a loud held sound leaves room for a hard note to open
    // the filter further than a soft one (counted equally, both would hit the ceiling together).
    int drive = (e >> 1) + k;                                 // at most 1.5 x 2^28: fits
    drive = drive > FLITTER_ONE ? FLITTER_ONE : drive;
    follow = flitter_held(follow, -FLITTER_FOLLOW_MOST, FLITTER_FOLLOW_MOST);
    int move = (follow * FLITTER_FOLLOW_STEPS * (drive >> 12)) >> 16;   // drive >> 12: full scale is 65,536
    return move;
}
static inline int flitter_follow(int* env, int* kick, int peak, int velocity, int follow, int cutoff) {
    return flitter_held(cutoff + flitter_follow_move(env, kick, peak, velocity, follow), 0, FLITTER_CUTOFF_STEPS);
}

// ---------------------------------------------------------------- the settings for one block

static inline void flitter_targets(const int values[4], int to[FLITTER_SETTINGS]) {
    int cutoff = flitter_held(values[FLITTER_CUTOFF], 0, FLITTER_CUTOFF_STEPS);
    int resonance = flitter_held(values[FLITTER_RESONANCE], 0, FLITTER_RESONANCE_MOST);
    int mode = flitter_held(values[FLITTER_MODE], 0, FLITTER_MODE_MOST);
    int mix = flitter_held(values[FLITTER_MIX], 0, FLITTER_MIX_MOST);

    int g = FLITTER_G[cutoff];
    int hot = resonance > FLITTER_RES_HOT;
    int k = hot ? FLITTER_K_TOP[resonance - FLITTER_RES_HOT - 1] : FLITTER_K_FLAT - resonance * FLITTER_K_STEP;
    int kb = k > FLITTER_ONE ? k : (k + FLITTER_ONE) >> 1;    // band-pass's weight: k while above 1, then (k + 1) / 2
    // a1 = 1 / (1 + g (g + k)), worked as a quarter to stay inside Q28's range of 8
    int quarter = (FLITTER_ONE >> 2) + flitter_mul_exact(g >> 2, g + k);
    int a1 = flitter_reciprocal(quarter) >> 2;
    int a2 = flitter_mul_exact(g, a1);

    // the morph's weights: 0 low-pass, 50 band-pass, 100 high-pass, crossfaded in between
    int wl = mode <= 50 ? (50 - mode) * FLITTER_PER_50 : 0;
    int wb = mode <= 50 ? mode * FLITTER_PER_50 : (100 - mode) * FLITTER_PER_50;
    int wh = mode <= 50 ? 0 : (mode - 50) * FLITTER_PER_50;

    to[S_A1] = a1; to[S_A2] = a2; to[S_G] = g;
    to[S_LOW] = wl - wh;                                      // low-pass v2, less high-pass's share of it
    // band-pass kb v1, less high-pass's share of v1 (high-pass is v0 - k v1 - v2)
    to[S_BAND] = flitter_mul_exact(wb, kb) - flitter_mul_exact(wh, k);
    to[S_HIGH] = wh;                                          // high-pass's share of the input v0
    to[S_WET] = mix >= FLITTER_MIX_MOST ? FLITTER_ONE - 1 : mix * FLITTER_PER_100;
}

// ---------------------------------------------------------------- one side, one block

// The square root of x (an unsigned whole number), rounded down.
static inline flitter_u32 flitter_root(flitter_u32 x) {
    flitter_u32 root = 0, bit = 1u << 30;
    while (bit > x) bit >>= 2;
    while (bit) {
        if (x >= root + bit) { x -= root + bit; root = (root >> 1) + bit; } else root >>= 1;
        bit >>= 2;
    }
    return root;
}

// The loop limiter's scale for a block, from its g. Left alone, the song's level grows with the square root of g
// (the damping pushes harder each sample the faster the filter turns), about 21 dB from 20 Hz to 18 kHz. So the
// limiter sees v1 times c = 0.5 sqrt(g / g600) and hands back its answer times 1/c: then the song settles at the
// same level at every cutoff, about a quarter of full scale at the peaks, and quiet sounds pass with a gain of 1.
// Answers c in Q28 (0.09 to 1) and, in *half_back, 1/(2c) in Q28 (0.5 to 5.5). Once a block, in hot blocks only.
// Also, in *most, the knee's reach in v1's own units (1.5 / c, held to what a word holds).
static inline int flitter_limit(int g, int* half_back, int* most) {
    int x = flitter_mul_exact(g, FLITTER_LIMIT_SCALE);       // g / (64 g600) in Q28: at most about 1.2
    int c = (int)(flitter_root((flitter_u32)x) << 16);       // 4 sqrt(x) = 0.5 sqrt(g / g600), Q14 root to Q28
    c = c < 1 ? 1 : c > FLITTER_ONE ? FLITTER_ONE : c;       // held at 1 above about 2.3 kHz: harder limiting there
    *half_back = flitter_reciprocal(c * 2);                  // latches the loop onto DC near the top of the range
    int reach = flitter_mul_exact(FLITTER_KNEE >> 4, *half_back);   // 1.5 / (32 c)
    *most = reach >= (1 << 26) ? 0x7fffffff : reach << 5;
    return c;
}

// HOT (v9): the loop's soft limiter, for resonance past 80: v1 goes through the soft knee scaled by flitter_limit and
// comes back unscaled, so it rounds off gently and stays bounded; at full resonance the song settles at about a quarter
// of full scale whatever the cutoff. Two copies of the loop, so neither has a branch inside.
template <int HOT>
static inline void flitter_side(int* audio, flitter_u32 frames, int* ic1p, int* ic2p,
                                const int from[FLITTER_SETTINGS], const int step[FLITTER_SETTINGS]) {
    int ic1 = *ic1p, ic2 = *ic2p;
    int a1 = from[S_A1], a2 = from[S_A2], g = from[S_G];
    int back = 0, most = 0;
    int scale = HOT ? flitter_limit(g, &back, &most) : 0;
    int wl = from[S_LOW], wb = from[S_BAND], wh = from[S_HIGH], wet = from[S_WET];
    flitter_u32 run = frames == (flitter_u32)FLITTER_FRAMES ? (flitter_u32)FLITTER_STEP_FRAMES : frames;
    for (flitter_u32 at = 0; at < frames; at += run) {
        a1 += step[S_A1]; a2 += step[S_A2]; g += step[S_G];
        wl += step[S_LOW]; wb += step[S_BAND]; wh += step[S_HIGH]; wet += step[S_WET];
        for (flitter_u32 i = at; i < at + run; ++i) {
            int dry = audio[i];
            int v0 = dry >> FLITTER_HEADROOM_SHIFT;
            int v3 = flitter_sub(v0, ic2);
            int v1 = flitter_add(flitter_mul(ic1, a1), flitter_mul(v3, a2));
            if (HOT) {                                        // decided when compiled: no branch at run time
                // (1/c) knee(c v1), worked as v1 less what the knee takes off: so a quiet v1 passes exactly, and the
                // filter dies away to true silence (scaled down and back up, its rounding held a residue: v12).
                int w = v1 > most ? most : v1 < -most ? -most : v1;
                int cut = flitter_mul(flitter_soft_cut(flitter_mul_held(w, scale)), back);
                v1 = flitter_sub(w, flitter_add(cut, cut));
            }
            int v2 = flitter_add(ic2, flitter_mul_held(v1, g));
            ic1 = flitter_sub(flitter_add(v1, v1), ic1);
            ic2 = flitter_sub(flitter_add(v2, v2), ic2);

            int y = flitter_add(flitter_add(flitter_mul(v2, wl), flitter_mul_held(v1, wb)), flitter_mul(v0, wh));
            y = flitter_out(flitter_soft(y));

            // dry + wet (y - dry): y and dry can be more than full scale apart (a low-pass lagging a saw's jump),
            // so the difference is taken by halves and each half added to dry in turn: no step goes past what the
            // result itself is. At mix 0 it adds nothing, so the sound passes bit for bit.
            int half = flitter_mul((y >> 1) - (dry >> 1), wet);
            audio[i] = flitter_add(flitter_add(dry, half), half);
        }
    }
    *ic1p = ic1; *ic2p = ic2;
}

// ---------------------------------------------------------------- the block

// Runs one block on both sides. `fresh` is the base's flag for a new instance: the filter starts silent and
// the settings start where they are, with no glide from whatever was there before. Over a full block the
// settings move from where the last block left them to this block's, an eighth every 8 frames.
// `more` is the shift layer's values as the base hands them (`more_count` of them: 0 from a base before 65 or a
// table without them, when every shift value counts as 0). `velocity` is the hardest note begun at this place since
// the last block (1 to 127), or 0 for none.
// flit, once a block: a sample-and-hold on the 16ths at the unit's tempo. At each 16th it draws a new offset for the
// cutoff, up to flit x 3 steps either side, and glides there. The tape starting begins a 16th at once, so the steps
// fall with the tape's playing. At flit 0 every new offset is 0, so a filter left at flit 0 sounds exactly as before;
// turned down from above, the offset glides home to 0.
// spread (v7) parts the two sides: each step draws a second number, and the right side's offset blends from the
// left's (spread 0: the same) to that one (spread 100: wholly its own). Answers the left side's offset now in cutoff
// steps, and the right side's in *right_offset. tangle's `faster` (0 to 256) shortens the step, up to half.
static inline int flitter_flit(FlitterState* s, int flit, int spread, flitter_u32 frames, const FlitterPlaying& p,
                               int fresh, int* right_offset, int faster = 0, int rate = FLITTER_RATE_16) {
    if (fresh) {
        flitter_u32 seed = 0x6d2b79f5u ^ (p.seed * 0x9e3779b9u);
        s->flit_seed = seed ? seed : 1u;
        s->flit_clock = 0; s->flit_now = s->flit_to = 0; s->flit_tape = 0;
        s->flit_right_now = s->flit_right_to = 0;
        s->flit_length = 0;
    }
    // The step's length, in frames x 2^12 (the name is from when it was always a 16th): a 32nd is 12 of the period's
    // 96ths of a beat; the rate says how many 32nds. The period is held so that a bar still fits a word (it would
    // not below about 10 beats a minute, slower than the unit goes).
    static const flitter_u32 THIRTYSECONDS[FLITTER_RATE_MOST + 1] = { 1, 2, 4, 8, 32, 2 };
    rate = flitter_held(rate, 0, FLITTER_RATE_MOST);
    flitter_u32 length = rate == FLITTER_RATE_RANDOM && s->flit_length ? s->flit_length : THIRTYSECONDS[rate];
    flitter_u32 period = p.period ? p.period : (flitter_u32)FLITTER_PERIOD_120;
    flitter_u32 beat96 = period >> 6;
    beat96 = beat96 > 11000000u ? 11000000u : beat96;
    flitter_u32 sixteenth = beat96 * 12u * length;
    sixteenth -= (sixteenth >> 9) * (flitter_u32)flitter_held(faster, 0, 256);   // tangle: up to half as long
    flitter_u32 tape = p.playing ? 1u : 0u;
    int begin = fresh || (tape && !s->flit_tape);
    s->flit_tape = tape;
    s->flit_clock += frames << 12;
    if (begin || s->flit_clock >= sixteenth) {
        s->flit_clock = begin || s->flit_clock - sixteenth >= sixteenth ? 0u : s->flit_clock - sixteenth;
        flitter_u32 x = s->flit_seed;                         // xorshift32, twice: the left's number and the right's own
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        int r = (int)(x >> 16) - 32768;                       // -2^15 to 2^15 - 1
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        int own = (int)(x >> 16) - 32768;
        s->flit_seed = x;
        s->flit_length = 1u << ((x >> 3) & 3u);               // rate random: the step just begun is this many 32nds
        int apart = (flitter_held(spread, 0, FLITTER_SPREAD_MOST) * 1311) >> 9;   // 0 to 256 (100 gives exactly 256)
        int r_right = r + ((((own - r) >> 1) * apart) >> 7);  // at most 2^15 x 2^8: fits
        flit = flitter_held(flit, 0, FLITTER_FLIT_MOST);
        s->flit_to = (r * flit * FLITTER_FLIT_REACH) >> 7;    // steps x 2^8: at most 2^15 x 300, fits
        s->flit_right_to = (r_right * flit * FLITTER_FLIT_REACH) >> 7;
    }
    // The glide's step is rounded away from 0, so it arrives from both sides (rounded down it stopped just short
    // from below, and left the cutoff a step flat after flit came back to 0: v10); the answer is the nearest step.
    int d = s->flit_to - s->flit_now, d_right = s->flit_right_to - s->flit_right_now;
    s->flit_now += (d + (d > 0 ? (1 << FLITTER_FLIT_GLIDE) - 1 : 0)) >> FLITTER_FLIT_GLIDE;
    s->flit_right_now += (d_right + (d_right > 0 ? (1 << FLITTER_FLIT_GLIDE) - 1 : 0)) >> FLITTER_FLIT_GLIDE;
    *right_offset = (s->flit_right_now + 128) >> 8;
    return (s->flit_now + 128) >> 8;
}

// One side's settings for the block: from where they ended, gliding to `to`.
static inline void flitter_glide(int* now, const int* to, flitter_u32 frames, int* from, int* step) {
    int whole = frames == FLITTER_FRAMES;
    for (int i = 0; i < FLITTER_SETTINGS; ++i) {
        step[i] = whole ? (to[i] - now[i]) >> FLITTER_STEP_SHIFT : 0;
        from[i] = whole ? now[i] : to[i];
        now[i] = to[i];
    }
}

// The block's control, once a block: every shift value, the notes and the level worked into the four values the
// filter takes on the left side (`moved`), and the right side's cutoff (the left's while spread and its pull are 0).
// `peak` is the block's input peak; `start` clears what a fresh place must not keep. The pack and its test's
// reference both take their values from here.
static inline int flitter_control(FlitterState* s, const int values[4], int start, const int* more, flitter_u32 more_count,
                                  const FlitterPlaying& playing, int peak, flitter_u32 frames, int moved[4]) {
    if (start) s->env = s->kick = 0;
    int flit = more_count > (flitter_u32)FLITTER_FLIT ? more[FLITTER_FLIT] : 0;
    int follow = more_count > (flitter_u32)FLITTER_FOLLOW ? more[FLITTER_FOLLOW] : 0;
    int spread = more_count > (flitter_u32)FLITTER_SPREAD ? flitter_held(more[FLITTER_SPREAD], 0, FLITTER_SPREAD_MOST) : 0;
    int tangle = more_count > (flitter_u32)FLITTER_TANGLE ? flitter_held(more[FLITTER_TANGLE], 0, FLITTER_TANGLE_MOST) : 0;
    if (start) s->ring = 0;
    int knot = (tangle * 1311) >> 9;                          // tangle as 0 to 256 (100 gives exactly 256)
    int loud = (knot * (s->env >> 20)) >> 8;                  // the level (last block's) times tangle: 0 to 256
    spread = flitter_held(spread + ((loud * FLITTER_SPREAD_MOST) >> 8), 0, FLITTER_SPREAD_MOST);   // 2. louder, wider
    int flit_right = 0;
    int rate = more_count > (flitter_u32)FLITTER_RATE ? more[FLITTER_RATE] : FLITTER_RATE_16;
    int flit_left = flitter_flit(s, flit, spread, frames, playing, start, &flit_right, loud, rate);   // 1. louder, faster
    int move = flitter_follow_move(&s->env, &s->kick, peak, playing.velocity, follow, s->ring);    // 5. (last block's)
    int apart = spread * FLITTER_SPREAD_REACH;
    moved[0] = values[0]; moved[1] = values[1]; moved[2] = values[2]; moved[3] = values[3];
    int knob_cutoff = flitter_held(values[FLITTER_CUTOFF], 0, FLITTER_CUTOFF_STEPS);   // the knob first, then the moves
    int base = flitter_held(knob_cutoff + flit_left - apart, 0, FLITTER_CUTOFF_STEPS);
    moved[FLITTER_CUTOFF] = flitter_held(base + move, 0, FLITTER_CUTOFF_STEPS);
    if (knot) {
        moved[FLITTER_MODE] = flitter_held(flitter_held(values[FLITTER_MODE], 0, FLITTER_MODE_MOST) + ((flit_left * knot) >> 10),
                                           0, FLITTER_MODE_MOST);                                  // 3. jumps nudge mode
        int lower = FLITTER_CUTOFF_STEPS - moved[FLITTER_CUTOFF];                                  // 0 to 1000
        // 4. lower, more peak: but never into the hot zone (v10). Singing stays the resonance knob's own choice:
        // the link lifts resonance as far as 86 (a +20 dB peak), and a knob already past that is left where it is.
        int knob = flitter_held(values[FLITTER_RESONANCE], 0, FLITTER_RESONANCE_MOST);
        int lifted = flitter_held(knob + ((lower * knot * 41) >> 18), 0, FLITTER_RES_TANGLE_MOST);
        moved[FLITTER_RESONANCE] = lifted > knob ? lifted : knob;
    }
    s->ring = flitter_held((moved[FLITTER_RESONANCE] * knot * 3) >> 9, 0, FLITTER_RING_MOST);       // 5. more peak, longer ring
    // The right side's cutoff: the left's while spread is 0, so a filter at spread 0 sounds exactly as before.
    return flitter_held(flitter_held(knob_cutoff + flit_right + apart, 0, FLITTER_CUTOFF_STEPS) + move,
                                    0, FLITTER_CUTOFF_STEPS);
}

static inline void flitter_block(FlitterState* s, int* left, int* right, flitter_u32 frames,
                                 const int values[4], int fresh, const int* more, flitter_u32 more_count,
                                 FlitterPlaying playing) {
    int to[FLITTER_SETTINGS], step[FLITTER_SETTINGS], from[FLITTER_SETTINGS];
    int right_to[FLITTER_SETTINGS], right_step[FLITTER_SETTINGS], right_from[FLITTER_SETTINGS];
    int start = fresh || !s->primed;
    int peak = flitter_peak(left, right, frames);
    int moved[4];
    int right_cutoff = flitter_control(s, values, start, more, more_count, playing, peak, frames, moved);
    flitter_targets(moved, to);
    int same = right_cutoff == moved[FLITTER_CUTOFF];
    if (same) {
        for (int i = 0; i < FLITTER_SETTINGS; ++i) right_to[i] = to[i];
    } else {
        int right_moved[4] = { right_cutoff, moved[1], moved[2], moved[3] };
        flitter_targets(right_moved, right_to);
    }
    if (start) {
        s->ic1[0] = s->ic1[1] = s->ic2[0] = s->ic2[1] = 0;
        for (int i = 0; i < FLITTER_SETTINGS; ++i) { s->now[i] = to[i]; s->right_now[i] = right_to[i]; }
        s->primed = 1;
    }
    flitter_glide(s->now, to, frames, from, step);
    flitter_glide(s->right_now, right_to, frames, right_from, right_step);
    // The limiter rides while this block's resonance or the last one's is past 80 (a block gliding down out of the
    // hot zone still starts in it).
    int now_hot = flitter_held(moved[FLITTER_RESONANCE], 0, FLITTER_RESONANCE_MOST) > FLITTER_RES_HOT;
    int hot = now_hot || (!start && s->hot);
    s->hot = now_hot;
    if (hot) {
        flitter_side<1>(left, frames, &s->ic1[0], &s->ic2[0], from, step);
        if (right != left) flitter_side<1>(right, frames, &s->ic1[1], &s->ic2[1], right_from, right_step);
    } else {
        flitter_side<0>(left, frames, &s->ic1[0], &s->ic2[0], from, step);
        if (right != left) flitter_side<0>(right, frames, &s->ic1[1], &s->ic2[1], right_from, right_step);
    }
    // In silence, once the whole filter has fallen below about -66 dB of full scale, what is left is let go, so
    // silence ends as silence. At a high peak and a low cutoff the last of it never falls on its own: each step is
    // smaller than the arithmetic's rounding, and it would stand as a faint offset. All four integrators must be
    // that small together (a ringing tail's two are never small at once until the tail itself is), so a tail still
    // sounding is never touched. The song is far above it and sings on.
    if (peak == 0) {
        int* states[4] = { &s->ic1[0], &s->ic1[1], &s->ic2[0], &s->ic2[1] };
        int small = 1;
        for (int i = 0; i < 4; ++i) small &= *states[i] > -FLITTER_CRUMBS && *states[i] < FLITTER_CRUMBS;
        if (small) for (int i = 0; i < 4; ++i) *states[i] = 0;
    }
}
