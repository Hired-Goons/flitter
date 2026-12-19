// The Mac test program for flitter's filter core.
//
// It runs flitter/flitter_dsp.h exactly as the pack will, block by block, with the values changing once a
// block as the base hands them over, and:
//   1. checks it against the same filter worked in double precision (how close the whole-number maths is);
//   2. checks the edge cases (silence stays silence, mix 0 passes the sound untouched, resonance 90 stays
//      stable and dies away);
//   3. writes WAV files to listen to: sweeps of each mode, the morph, resonance, an LFO wobble, coarse knob
//      steps (to hear that the glide smooths them).
//
// Build and run from the repository root (the README has the command); the WAVs land in host/out/.
// Built with -DFLITTER_MODEL_BFIN it runs the core's OP-1 arithmetic (a model of the Blackfin built-ins) instead
// of the portable one, so both paths are checked against the same reference. Nothing here goes into the pack except flitter_dsp.h itself.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../flitter/flitter_dsp.h"

static const double FS = 44100.0;
static const double LOW_HZ = 20.0, HIGH_HZ = 18000.0;
static const int FRAMES = FLITTER_FRAMES;

// ---------------------------------------------------------------- the same filter in double precision

// One side of the sound. The pack's two sides share everything but the cutoff (spread), so the test runs two of
// these: the left on the control's moved values, the right on the same with the right side's cutoff.
struct Reference {
    double ic1 = 0, ic2 = 0;
    double now[FLITTER_SETTINGS] = {};
    double k_now = 0, kb_now = 0;
    bool primed = false, was_hot = false;

    static void targets(const int v[4], double to[FLITTER_SETTINGS], double& kk, double& kkb) {
        int cutoff = v[0] < 0 ? 0 : v[0] > 1000 ? 1000 : v[0];
        int res = v[1] < 0 ? 0 : v[1] > 100 ? 100 : v[1];
        int mode = v[2] < 0 ? 0 : v[2] > 100 ? 100 : v[2];
        int mix = v[3] < 0 ? 0 : v[3] > 100 ? 100 : v[3];
        double f = LOW_HZ * std::pow(HIGH_HZ / LOW_HZ, cutoff / 1000.0);
        double g = std::tan(M_PI * f / FS);
        // The damping, as the design has it: even steps to 80; the same ratio a step from 80 to 95 (+1.8 dB of
        // peak each); then an even run from -0.0137 at 96 to -0.05 at 100, on which the filter sings (v16).
        const double step = (std::sqrt(2.0) - 0.1) / 100.0;
        double k80 = std::sqrt(2.0) - 80 * step, k90_line = std::sqrt(2.0) - 90 * step;
        double hot_step = (k90_line + 0.2) / 10.0, k95 = k90_line - 5 * hot_step;
        double k = res <= 80 ? std::sqrt(2.0) - res * step
                 : res <= 95 ? k80 * std::pow(k95 / k80, (res - 80) / 15.0)
                 : (k90_line - 6 * hot_step) / 2 + (res - 96) * (-0.05 - (k90_line - 6 * hot_step) / 2) / 4;
        double kb = k > 1 ? k : (k + 1) / 2;                                         // band-pass's weight
        double a1 = 1.0 / (1.0 + g * (g + k));
        double wl = mode <= 50 ? (50 - mode) / 50.0 : 0;
        double wb = mode <= 50 ? mode / 50.0 : (100 - mode) / 50.0;
        double wh = mode <= 50 ? 0 : (mode - 50) / 50.0;
        to[S_A1] = a1; to[S_A2] = g * a1; to[S_G] = g;
        to[S_LOW] = wl; to[S_BAND] = wb; to[S_HIGH] = wh;   // the reference keeps the textbook form below
        to[S_WET] = mix / 100.0;
        kk = k; kkb = kb;
    }

    void block(double* x_io, const int v[4], bool fresh) {
        double to[FLITTER_SETTINGS], k_to, kb_to;
        targets(v, to, k_to, kb_to);
        int res = v[1] < 0 ? 0 : v[1] > 100 ? 100 : v[1];
        bool now_hot = res > 80;
        bool hot = now_hot || (!(fresh || !primed) && was_hot);
        was_hot = now_hot;
        if (fresh || !primed) {
            k_now = k_to; kb_now = kb_to;
            ic1 = ic2 = 0;
            for (int i = 0; i < FLITTER_SETTINGS; ++i) now[i] = to[i];
            primed = true;
        }
        {
            double cur[FLITTER_SETTINGS], k_cur = k_now, kb_cur = kb_now;
            const double G600 = 11480664.0 / (1 << 28);            // the table's g at cutoff step 500 (600 Hz)
            double g_block = now[S_G];
            for (int i = 0; i < FLITTER_SETTINGS; ++i) cur[i] = now[i];
            for (int n = 0; n < FRAMES; ++n) {
                if (n % FLITTER_STEP_FRAMES == 0) {                // the settings move every 8 frames, as the pack's
                    for (int i = 0; i < FLITTER_SETTINGS; ++i) cur[i] += (to[i] - now[i]) / FLITTER_STEPS;
                    k_cur += (k_to - k_now) / FLITTER_STEPS;
                    kb_cur += (kb_to - kb_now) / FLITTER_STEPS;
                }
                double x = x_io[n];
                double v3 = x - ic2;
                double v1 = cur[S_A1] * ic1 + cur[S_A2] * v3;
                if (hot) {                                        // v9: the loop's limiter, as the pack's
                    double c = std::fmin(0.5 * std::sqrt(g_block / G600), 1.0);   // scaled by the block's starting g
                    double u = v1 * c;
                    u = u > 1.5 ? 1.5 : u < -1.5 ? -1.5 : u;
                    v1 = (u - (4.0 / 27.0) * u * u * u) / c;
                }
                double v2 = ic2 + cur[S_G] * v1;
                ic1 = 2 * v1 - ic1;
                ic2 = 2 * v2 - ic2;
                double high = x - k_cur * v1 - v2;
                double y = cur[S_LOW] * v2 + cur[S_BAND] * kb_cur * v1 + cur[S_HIGH] * high;
                double u = y > 1.5 ? 1.5 : y < -1.5 ? -1.5 : y;   // the soft knee, as flitter_soft
                y = u - (4.0 / 27.0) * u * u * u;
                x_io[n] = x * (1 - cur[S_WET]) + y * cur[S_WET];
            }
        }
        for (int i = 0; i < FLITTER_SETTINGS; ++i) now[i] = to[i];
        k_now = k_to; kb_now = kb_to;
    }
};

// ---------------------------------------------------------------- sounds to feed it

static double noise() { return (std::rand() / (double)RAND_MAX) * 2 - 1; }

// A rich, classic test tone: two sawtooths an octave apart (55 and 110 Hz), with a touch of noise.
struct Saw {
    double p1 = 0, p2 = 0;
    double next() {
        p1 += 55.0 / FS; if (p1 >= 1) p1 -= 1;
        p2 += 110.0 / FS; if (p2 >= 1) p2 -= 1;
        return 0.35 * (2 * p1 - 1) + 0.35 * (2 * p2 - 1) + 0.05 * noise();
    }
};

// The same saw, plucked: a note every quarter second, each dying away, so follow has playing to follow.
struct Plucks {
    Saw saw;
    long n = 0;
    double next() {
        double t = (n++ % (long)(FS / 4)) / FS;
        return saw.next() * std::exp(-t * 12.0);
    }
};

static int to_q31(double x) {
    double y = x * 2147483647.0;
    if (y > 2147483647.0) y = 2147483647.0;
    if (y < -2147483648.0) y = -2147483648.0;
    return (int)y;
}
static double from_q31(int x) { return x / 2147483648.0; }

// ---------------------------------------------------------------- WAV out

static void write_wav(const std::string& path, const std::vector<int>& l, const std::vector<int>& r) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) { std::perror(path.c_str()); std::exit(2); }
    uint32_t frames = (uint32_t)l.size(), data = frames * 4;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + data); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32(44100); u32(44100 * 4); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(data);
    for (uint32_t i = 0; i < frames; ++i) {
        int16_t a = (int16_t)(l[i] >> 16), b = (int16_t)(r[i] >> 16);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
}

// ---------------------------------------------------------------- running a scene

// values(block, blocks, v): sets the four values for a block, as the base would hand them over
typedef void (*Values)(int block, int blocks, int v[4]);

struct Result { double snr_db; double peak; bool bounded; double at_ceiling; };

enum Input { NOISE = 0, SAW = 1, PLUCKS = 2 };

// Notes(block): the hardest velocity begun in that block, 0 for none.
typedef int (*Notes)(int block);

static Result run(const char* name, double seconds, Values values, int input, const char* wav_dir,
                  const int* more = nullptr, unsigned more_count = 0, Notes notes = nullptr) {
    int blocks = (int)(seconds * FS / FRAMES);
    FlitterState s; std::memset(&s, 0, sizeof s);
    Reference ref_left, ref_right;
    FlitterState ref_ctl; std::memset(&ref_ctl, 0, sizeof ref_ctl);     // the reference's own copy of the control
    Saw saw;
    Plucks plucks;
    std::srand(1);
    std::vector<int> outl, outr;
    double err = 0, sig = 0, peak = 0, ceiling = 0, count = 0;
    bool bounded = true;
    for (int b = 0; b < blocks; ++b) {
        int v[4];
        values(b, blocks, v);
        int l[FRAMES], r[FRAMES];
        double dl[FRAMES], dr[FRAMES];
        for (int n = 0; n < FRAMES; ++n) {
            double x = input == SAW ? saw.next() : input == PLUCKS ? plucks.next() : 0.5 * noise();
            l[n] = r[n] = to_q31(x);
            dl[n] = dr[n] = from_q31(l[n]);
        }
        int velocity = notes ? notes(b) : 0;
        // The reference takes its values from the pack's own control (pinned by itself in check_control_table),
        // the right side its own cutoff; both sides are compared.
        int rv[4];
        int right_cutoff = flitter_control(&ref_ctl, v, b == 0, more, more_count, flitter_playing(velocity),
                                           flitter_peak(l, r, FRAMES), FRAMES, rv);
        int right_rv[4] = { right_cutoff, rv[1], rv[2], rv[3] };
        flitter_block(&s, l, r, FRAMES, v, b == 0, more, more_count, flitter_playing(velocity));
        ref_left.block(dl, rv, b == 0);
        ref_right.block(dr, right_rv, b == 0);
        for (int n = 0; n < FRAMES; ++n) {
            const double got[2] = { from_q31(l[n]), from_q31(r[n]) }, ref[2] = { dl[n], dr[n] };
            for (int c = 0; c < 2; ++c) {
                double want = ref[c] > 1 ? 1 : ref[c] < -1 ? -1 : ref[c];   // the pack holds at full scale
                err += (got[c] - want) * (got[c] - want);
                sig += want * want;
                if (std::fabs(got[c]) > peak) peak = std::fabs(got[c]);
                if (std::fabs(got[c]) > 0.9999) ceiling += 1;
                count += 1;
                if (!std::isfinite(ref[c]) || std::fabs(ref[c]) > 100) bounded = false;
            }
            outl.push_back(l[n]); outr.push_back(r[n]);
        }
    }
    if (wav_dir) write_wav(std::string(wav_dir) + "/" + name + ".wav", outl, outr);
    Result res;
    res.snr_db = sig > 0 ? 10 * std::log10(sig / (err > 0 ? err : 1e-30)) : 999;
    res.peak = peak;
    res.bounded = bounded;
    res.at_ceiling = count > 0 ? 100.0 * ceiling / count : 0;
    return res;
}

// ---------------------------------------------------------------- the scenes

static int lerp(int a, int b, int block, int blocks) { return a + (int)((long long)(b - a) * block / (blocks - 1)); }

static void lp_sweep(int b, int n, int v[4])      { v[0] = lerp(0, 1000, b, n); v[1] = 30; v[2] = 0;   v[3] = 100; }
static void lp_sweep_res(int b, int n, int v[4])  { v[0] = lerp(0, 1000, b, n); v[1] = 85; v[2] = 0;   v[3] = 100; }
static void bp_sweep(int b, int n, int v[4])      { v[0] = lerp(0, 1000, b, n); v[1] = 60; v[2] = 50;  v[3] = 100; }
static void hp_sweep(int b, int n, int v[4])      { v[0] = lerp(0, 1000, b, n); v[1] = 30; v[2] = 100; v[3] = 100; }
static void morph(int b, int n, int v[4])         { v[0] = 600; v[1] = 50; v[2] = lerp(0, 100, b, n); v[3] = 100; }
static void resonance(int b, int n, int v[4])     { v[0] = 550; v[1] = lerp(0, 100, b, n); v[2] = 0; v[3] = 100; }
static void mix(int b, int n, int v[4])           { v[0] = 350; v[1] = 70; v[2] = 0; v[3] = lerp(0, 100, b, n); }
static void lfo_wobble(int b, int, int v[4]) {
    double t = b * FRAMES / FS;
    v[0] = 450 + (int)(250 * std::sin(2 * M_PI * 3.0 * t)); v[1] = 75; v[2] = 0; v[3] = 100;
}
static void coarse_steps(int b, int, int v[4]) {     // the knob jumping 40 units every 50 ms: the glide should hide the steps
    int step = (int)(b * FRAMES / FS / 0.05);
    v[0] = (step * 40) % 1000; v[1] = 60; v[2] = 0; v[3] = 100;
}
static void full_resonance_sweep(int b, int n, int v[4]) { v[0] = lerp(1000, 0, b, n); v[1] = 100; v[2] = 0; v[3] = 100; }
static void follow_low(int, int, int v[4])  { v[0] = 250; v[1] = 60; v[2] = 0; v[3] = 100; }
static void follow_high(int, int, int v[4]) { v[0] = 800; v[1] = 50; v[2] = 0; v[3] = 100; }

// Resonance hopping in and out of the hot zone every other block: each block coming down starts hot.
static void hot_hopping(int b, int, int v[4]) { v[0] = 500; v[1] = (b / 2) % 2 ? 99 : 70; v[2] = 0; v[3] = 100; }
static void spread_singing(int, int, int v[4]) { v[0] = 450; v[1] = 97; v[2] = 0; v[3] = 100; }
static void held_low(int, int, int v[4]) { v[0] = 300; v[1] = 60; v[2] = 0; v[3] = 100; }
// A note begun every quarter second on top of the held sound, soft (40) and hard (120) by turns.
static int quarter_notes(int b) {
    int per = (int)(FS / FRAMES / 4);
    if (b % per) return 0;
    return (b / per) % 2 ? 120 : 40;
}

// On a held saw, whose level never changes, follow's level part cannot move; the velocity kicks must still open the
// filter, a hard note more than a soft one.
static bool check_kicks_open_a_held_note(double* soft_x, double* hard_x) {
    double plain = 0, soft = 0, hard = 0;
    for (int which = 0; which < 3; ++which) {
        FlitterState s; std::memset(&s, 0, sizeof s);
        Saw saw; std::srand(9);
        int more[FLITTER_MORE] = { 0, 80, 0, 0 };
        double d = 0; int last = 0;
        for (int blk = 0; blk < 1400; ++blk) {
            int l[FRAMES], r[FRAMES];
            for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = to_q31(saw.next());
            int v[4] = { 300, 40, 0, 100 };
            int velocity = blk % 172 == 0 && blk > 200 ? (which == 1 ? 40 : which == 2 ? 120 : 0) : 0;
            flitter_block(&s, l, r, FRAMES, v, blk == 0, more, FLITTER_MORE, flitter_playing(velocity));
            for (int n = 0; n < FRAMES; ++n) { double e = from_q31(l[n]) - from_q31(last); d += e * e; last = l[n]; }
        }
        (which == 0 ? plain : which == 1 ? soft : hard) = d;
    }
    *soft_x = soft / plain; *hard_x = hard / plain;
    return soft > plain * 1.1 && hard > soft * 1.2;
}

// follow at 0 must leave the sound bit for bit as v3 made it (no more values at all).
static bool check_follow_zero_changes_nothing() {
    int none[FLITTER_MORE] = { 0, 0, 0, 0 };
    for (int input = NOISE; input <= PLUCKS; ++input) {
        FlitterState a, b; std::memset(&a, 0, sizeof a); std::memset(&b, 0, sizeof b);
        Saw saw; Plucks plucks; std::srand(11);
        for (int blk = 0; blk < 400; ++blk) {
            int l1[FRAMES], r1[FRAMES], l2[FRAMES], r2[FRAMES];
            for (int n = 0; n < FRAMES; ++n) {
                double x = input == SAW ? saw.next() : input == PLUCKS ? plucks.next() : 0.5 * noise();
                l1[n] = r1[n] = l2[n] = r2[n] = to_q31(x);
            }
            int v[4] = { (blk * 3) % 1001, 70, (blk / 4) % 101, 100 };
            flitter_block(&a, l1, r1, FRAMES, v, blk == 0, none, FLITTER_MORE, flitter_playing(blk % 9 == 0 ? 100 : 0));   // notes heard, follow 0
            flitter_block(&b, l2, r2, FRAMES, v, blk == 0, nullptr, 0, flitter_playing(0));
            for (int n = 0; n < FRAMES; ++n) if (l1[n] != l2[n] || r1[n] != r2[n]) return false;
        }
    }
    return true;
}

// follow must really move the cutoff: at +80 on plucks, the envelope opens the low-pass, so the output is brighter
// (more energy in the sample-to-sample differences) than at 0; at -80 it is darker.
static double brightness(int follow) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    Plucks plucks; std::srand(5);
    int more[FLITTER_MORE] = { 0, follow, 0, 0 };
    double d = 0; int last = 0;
    for (int blk = 0; blk < 1400; ++blk) {
        int l[FRAMES], r[FRAMES];
        for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = to_q31(plucks.next());
        int v[4] = { 500, 40, 0, 100 };
        flitter_block(&s, l, r, FRAMES, v, blk == 0, more, FLITTER_MORE, flitter_playing(0));
        for (int n = 0; n < FRAMES; ++n) { double e = from_q31(l[n]) - from_q31(last); d += e * e; last = l[n]; }
    }
    return d;
}

// flit steps once a 16th at the unit's tempo: in 4 seconds, 32 steps at 120 beats a minute and 24 at 90, plus the
// first at the start; and the tape starting begins a step on that very block.
static int flit_steps_at(unsigned period, int blocks, int tape_from, int watch, int* stepped_at_watch) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    int more[FLITTER_MORE] = { 80, 0, 0, 0 };
    int steps = 0;
    flitter_u32 seed_before = 0;
    *stepped_at_watch = 0;
    for (int b = 0; b < blocks; ++b) {
        int l[FRAMES] = {}, r[FRAMES] = {};
        int v[4] = { 500, 20, 0, 100 };
        flitter_block(&s, l, r, FRAMES, v, b == 0, more, FLITTER_MORE, flitter_playing(0, period, tape_from >= 0 && b >= tape_from, 3));
        if (s.flit_seed != seed_before) { ++steps; if (b == watch) *stepped_at_watch = 1; }
        seed_before = s.flit_seed;
    }
    return steps;
}
static int flit_steps(unsigned period, int blocks, int tape_from, int* stepped_at_tape) {
    return flit_steps_at(period, blocks, tape_from, tape_from, stepped_at_tape);
}
static bool check_flit_keeps_tempo(int* at120, int* at90) {
    int blocks = (int)(4.0 * FS / FRAMES), tape = 0, ignored = 0;
    *at120 = flit_steps(FLITTER_PERIOD_120, blocks, -1, &ignored);
    *at90 = flit_steps(FLITTER_PERIOD_120 / 3u * 4u, blocks, -1, &ignored);
    // The tape starts at block 500, which is no 16th of its own (a 16th is 86.13 blocks; they fall in 431 and 517):
    // a step must fall there with the tape, and must not without it.
    int without = 0;
    flit_steps_at(FLITTER_PERIOD_120, 1000, -1, 500, &without);
    flit_steps_at(FLITTER_PERIOD_120, 1000, 500, 500, &tape);
    return *at120 >= 32 && *at120 <= 33 && *at90 >= 24 && *at90 <= 25 && tape && !without;
}

// flit must really move the sound: on a held saw, the brightness of each 16th varies a great deal at flit 80, and
// hardly at all at flit 0 (where it differs only as the saw's cycles fall across the 16ths).
static double flit_spread(int flit) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    Saw saw;
    int more[FLITTER_MORE] = { flit, 0, 0, 0 };
    int per = (int)(5512.5 / FRAMES);                         // blocks in a 16th at 120: about 86
    double sum = 0, sum2 = 0, d = 0; int last = 0, windows = 0;
    for (int blk = 0; blk < per * 40; ++blk) {
        int l[FRAMES], r[FRAMES];
        for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = to_q31(saw.next());
        int v[4] = { 500, 40, 0, 100 };
        flitter_block(&s, l, r, FRAMES, v, blk == 0, more, FLITTER_MORE, flitter_playing(0));
        for (int n = 0; n < FRAMES; ++n) { double e = from_q31(l[n]) - from_q31(last); d += e * e; last = l[n]; }
        if (blk % per == per - 1) { if (blk > per * 4) { sum += d; sum2 += d * d; ++windows; } d = 0; }
    }
    double mean = sum / windows;
    return std::sqrt(std::fmax(sum2 / windows - mean * mean, 0.0)) / mean;   // spread over mean
}

// spread, on a held saw the same on both sides. Answers the two sides' brightness over the run and how closely the
// brightness of each 16th moves together on the two sides (1: in step; 0: unrelated). At spread 0 the two sides
// must come out the same, sample for sample (*same).
static void spread_run(int flit, int spread, double* left_b, double* right_b, double* together, bool* same) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    Saw saw;
    int more[FLITTER_MORE] = { flit, 0, spread, 0 };
    int per = (int)(5512.5 / FRAMES);
    double dl = 0, dr = 0, tl = 0, tr = 0; int last_l = 0, last_r = 0;
    double sl = 0, sr = 0, sll = 0, srr = 0, slr = 0; int windows = 0;
    *same = true;
    for (int blk = 0; blk < per * 60; ++blk) {
        int l[FRAMES], r[FRAMES];
        for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = to_q31(saw.next());
        int v[4] = { 500, 40, 0, 100 };
        flitter_block(&s, l, r, FRAMES, v, blk == 0, more, FLITTER_MORE, flitter_playing(0, 0, 0, 5));
        for (int n = 0; n < FRAMES; ++n) {
            if (l[n] != r[n]) *same = false;
            double el = from_q31(l[n]) - from_q31(last_l), er = from_q31(r[n]) - from_q31(last_r);
            dl += el * el; dr += er * er; last_l = l[n]; last_r = r[n];
        }
        if (blk % per == per - 1) {
            if (blk > per * 4) { sl += dl; sr += dr; sll += dl * dl; srr += dr * dr; slr += dl * dr; ++windows; tl += dl; tr += dr; }
            dl = dr = 0;
        }
    }
    double ml = sl / windows, mr = sr / windows;
    double cov = slr / windows - ml * mr, vl = sll / windows - ml * ml, vr = srr / windows - mr * mr;
    *together = vl > 0 && vr > 0 ? cov / std::sqrt(vl * vr) : 1.0;
    *left_b = tl; *right_b = tr;
}
static bool check_spread(double* brighter, double* together_0, double* together_50, double* together_100) {
    double l, r, t; bool same0, same;
    spread_run(80, 0, &l, &r, together_0, &same0);                 // flit at 80, spread 0: the two sides the same
    spread_run(0, 100, &l, &r, &t, &same);                         // spread alone: the right side brighter
    *brighter = r / l;
    spread_run(80, 50, &l, &r, together_50, &same);
    spread_run(80, 100, &l, &r, together_100, &same);
    return same0 && *brighter > 2.0 && *together_0 > 0.999 && *together_50 > *together_100 + 0.1 && *together_100 < 0.5;
}

// tangle at 0 must leave v7's sound bit for bit: the same run with tangle 0 and with no tangle value at all.
static bool check_tangle_zero_changes_nothing() {
    FlitterState a, b; std::memset(&a, 0, sizeof a); std::memset(&b, 0, sizeof b);
    Plucks plucks; std::srand(21);
    int more[FLITTER_MORE] = { 70, 60, 40, 0 };
    for (int blk = 0; blk < 1500; ++blk) {
        int l1[FRAMES], r1[FRAMES], l2[FRAMES], r2[FRAMES];
        for (int n = 0; n < FRAMES; ++n) l1[n] = r1[n] = l2[n] = r2[n] = to_q31(plucks.next());
        int v[4] = { 300 + (blk % 400), 80, (blk / 10) % 101, 100 };
        FlitterPlaying p = flitter_playing(blk % 23 == 0 ? 90 : 0, FLITTER_PERIOD_120, blk > 300, 4);
        flitter_block(&a, l1, r1, FRAMES, v, blk == 0, more, FLITTER_MORE, p);
        flitter_block(&b, l2, r2, FRAMES, v, blk == 0, more, FLITTER_TANGLE, p);   // tangle not handed at all
        for (int n = 0; n < FRAMES; ++n) if (l1[n] != l2[n] || r1[n] != r2[n]) return false;
    }
    return true;
}

// tangle's links act: with a loud held saw, flit steps faster than 16ths (link 1); and after a loud burst at high
// resonance, follow's envelope takes longer to fall away (link 5).
static int tangle_steps(int tangle) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    Saw saw;
    int more[FLITTER_MORE] = { 50, 0, 0, tangle };
    int steps = 0; flitter_u32 before = 0;
    for (int b = 0; b < (int)(4.0 * FS / FRAMES); ++b) {
        int l[FRAMES], r[FRAMES];
        for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = to_q31(saw.next());
        int v[4] = { 500, 30, 0, 100 };
        flitter_block(&s, l, r, FRAMES, v, b == 0, more, FLITTER_MORE, flitter_playing(0));
        if (s.flit_seed != before) ++steps;
        before = s.flit_seed;
    }
    return steps;
}
static int tangle_ring(int tangle) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    int more[FLITTER_MORE] = { 0, 80, 0, tangle };
    int peak_env = 0;
    for (int b = 0; b < 3000; ++b) {
        int l[FRAMES], r[FRAMES];
        for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = b < 40 ? (n & 1 ? 0x60000000 : -0x60000000) : 0;
        int v[4] = { 200, 90, 0, 100 };
        flitter_block(&s, l, r, FRAMES, v, b == 0, more, FLITTER_MORE, flitter_playing(0));
        if (s.env > peak_env) peak_env = s.env;
        if (b >= 40 && s.env < peak_env / 100) return b - 40;
    }
    return 3000;
}
static bool check_tangle_links(int* steps0, int* steps100, int* ring0, int* ring100) {
    *steps0 = tangle_steps(0); *steps100 = tangle_steps(100);
    *ring0 = tangle_ring(0); *ring100 = tangle_ring(100);
    return *steps0 >= 32 && *steps0 <= 33 && *steps100 > 40 && *steps100 <= 66 && *ring100 > *ring0 * 3 / 2 &&
           *ring0 > 1100 && *ring0 < 1250;   // follow's own fall, pinned: a 1/256 fall a block
}

// ---------------------------------------------------------------- the control alone, with answers worked by hand

// flitter_control with no sound at all: given the knobs, the shift values, the block's peak and a note, the cutoff,
// resonance, mode and right cutoff it answers, each worked by hand from the design (the sums are beside each row).
// `blocks` runs that many blocks first with the same inputs (links that use the last block's level need two).
static bool check_control_table(int* wrong_row) {
    const int FULL = 1 << 28;
    struct Row { int v[4]; int more[4]; unsigned count; int peak, velocity, blocks; int cutoff, resonance, mode, right; };
    const Row rows[] = {
        // nothing on: the knobs pass
        { {500, 20, 30, 100}, {0, 0, 0, 0}, 4, 0, 0, 1,        500, 20, 30, 500 },
        // follow 100, hardest note: kick 127 x 2113665 >> 12 = 65535; 500 x 65535 >> 16 = 499
        { {500, 20, 0, 100}, {0, 100, 0, 0}, 4, 0, 127, 1,     999, 20, 0, 999 },
        // follow -100: -500 x 65535 >> 16 = -500
        { {500, 20, 0, 100}, {0, -100, 0, 0}, 4, 0, 127, 1,    0, 20, 0, 0 },
        // follow 100, velocity 64: 64 x 2113665 >> 12 = 33026; 500 x 33026 >> 16 = 251
        { {500, 20, 0, 100}, {0, 100, 0, 0}, 4, 0, 64, 1,      751, 20, 0, 751 },
        // follow 100, full level, no note: envelope half way (2^27), counted half (2^26 >> 12 = 16384): 125
        { {500, 20, 0, 100}, {0, 100, 0, 0}, 4, FULL, 0, 1,    625, 20, 0, 625 },
        // follow 50, hardest note: 250 x 65535 >> 16 = 249
        { {500, 20, 0, 100}, {0, 50, 0, 0}, 4, 0, 127, 1,      749, 20, 0, 749 },
        // spread 100: 100 steps each way; spread 50: 50
        { {500, 20, 0, 100}, {0, 0, 100, 0}, 4, 0, 0, 1,       400, 20, 0, 600 },
        { {500, 20, 0, 100}, {0, 0, 50, 0}, 4, 0, 0, 1,        450, 20, 0, 550 },
        // spread with follow: both sides moved alike, each held to the range (600 + 499 held at 1000)
        { {500, 20, 0, 100}, {0, 100, 100, 0}, 4, 0, 127, 1,   899, 20, 0, 1000 },
        // values not handed are 0: follow, spread and tangle all at 100 but only 1, 2 and 3 handed
        { {500, 20, 0, 100}, {0, 100, 100, 100}, 1, 0, 127, 1, 500, 20, 0, 500 },
        { {500, 20, 0, 100}, {0, 100, 100, 100}, 2, 0, 127, 1, 999, 20, 0, 999 },
        { {500, 20, 0, 100}, {0, 0, 100, 100}, 3, 0, 0, 1,     400, 20, 0, 600 },
        // tangle link 4 (lower cutoff, more peak): tangle 100 at cutoff 0: 1000 x 256 x 41 >> 18 = 40
        { {0, 20, 0, 100}, {0, 0, 0, 100}, 4, 0, 0, 1,         0, 60, 0, 0 },
        // at cutoff 500: 500 x 256 x 41 >> 18 = 20; at tangle 50 (128) and cutoff 0: 20
        { {500, 20, 0, 100}, {0, 0, 0, 100}, 4, 0, 0, 1,       500, 40, 0, 500 },
        { {0, 20, 0, 100}, {0, 0, 0, 50}, 4, 0, 0, 1,          0, 40, 0, 0 },
        // link 4 never starts the song: 60 + 40 stops at 86 (a +20 dB peak); a knob already past 86 stays where it is
        { {0, 60, 0, 100}, {0, 0, 0, 100}, 4, 0, 0, 1,         0, 86, 0, 0 },
        { {0, 50, 0, 100}, {0, 0, 0, 100}, 4, 0, 0, 1,         0, 86, 0, 0 },
        { {0, 89, 0, 100}, {0, 0, 0, 100}, 4, 0, 0, 1,         0, 89, 0, 0 },
        { {0, 95, 0, 100}, {0, 0, 0, 100}, 4, 0, 0, 1,         0, 95, 0, 0 },
        // tangle link 2 (louder, wider), second block: last block's level 2^27 >> 20 = 128 of 256, so spread + 50;
        // then link 4 at the left's cutoff 450: 550 x 256 x 41 >> 18 = 22
        { {500, 20, 0, 100}, {0, 0, 0, 100}, 4, FULL, 0, 2,    450, 42, 0, 550 },
        // the same at tangle 50: 128 x 128 >> 8 = 64 of 256, spread + 25; link 4: 525 x 128 x 41 >> 18 = 10
        { {500, 20, 0, 100}, {0, 0, 0, 50}, 4, FULL, 0, 2,     475, 30, 0, 525 },
        // out of range knobs are held: cutoff, and the shift values
        { {1500, 20, 0, 100}, {0, 0, 500, 0}, 4, 0, 0, 1,      900, 20, 0, 1000 },
        { {-50, 20, 0, 100}, {0, 500, 0, 0}, 4, 0, 127, 1,     499, 20, 0, 499 },
    };
    int n = (int)(sizeof rows / sizeof rows[0]);
    for (int i = 0; i < n; ++i) {
        const Row& w = rows[i];
        FlitterState s; std::memset(&s, 0, sizeof s);
        int moved[4] = {0, 0, 0, 0}, right = 0;
        for (int b = 0; b < w.blocks; ++b)
            right = flitter_control(&s, w.v, b == 0, w.more, w.count, flitter_playing(b == 0 ? w.velocity : 0), w.peak, FRAMES, moved);
        if (moved[0] != w.cutoff || moved[1] != w.resonance || moved[2] != w.mode || right != w.right || moved[3] != w.v[3]) {
            *wrong_row = i + 1;
            std::printf("    control row %d: got cutoff %d resonance %d mode %d right %d; want %d %d %d %d\n", i + 1,
                        moved[0], moved[1], moved[2], right, w.cutoff, w.resonance, w.mode, w.right);
            return false;
        }
    }
    *wrong_row = 0;
    return true;
}

// flit by itself, through the control: its reach (flit 100 lands within 300 steps either side, and uses most of
// that), its way home (back at flit 0 the offset comes all the way to 0: v10), tangle's link 3 (each jump nudges
// mode by a quarter of the offset at tangle 100), and that two places flit differently.
static bool check_flit_control(int* reach, int* stuck, int* mode_wrong) {
    *reach = 0; *stuck = 0; *mode_wrong = 0;
    const int v[4] = { 500, 20, 50, 100 };
    bool differ = false;
    for (unsigned seed = 1; seed <= 40; ++seed) {
        FlitterState s; std::memset(&s, 0, sizeof s);
        FlitterState other; std::memset(&other, 0, sizeof other);
        int moved[4];
        for (int b = 0; b < 3000; ++b) {                                   // about 35 steps at flit 100, tangle 100
            const int more[4] = { 100, 0, 0, 100 };
            flitter_control(&s, v, b == 0, more, 4, flitter_playing(0, 0, 0, seed), 0, FRAMES, moved);
            int offset = moved[0] - 500;
            int to = s.flit_to >> 8;
            if (to > *reach) *reach = to;
            if (-to > *reach) *reach = -to;
            if (moved[2] != flitter_held(50 + ((offset * 256) >> 10), 0, 100)) ++*mode_wrong;
            if (seed == 1) {
                int m2[4];
                flitter_control(&other, v, b == 0, more, 4, flitter_playing(0, 0, 0, 2), 0, FRAMES, m2);
                if (m2[0] != moved[0]) differ = true;
            }
        }
        for (int b = 0; b < 2000; ++b) {                                   // then flit 0: two 16ths and it is home
            const int more[4] = { 0, 0, 0, 0 };
            flitter_control(&s, v, 0, more, 4, flitter_playing(0, 0, 0, seed), 0, FRAMES, moved);
        }
        if (moved[0] != 500 || s.flit_now != 0 || s.flit_right_now != 0) ++*stuck;
    }
    return *reach > 270 && *reach <= 300 && *stuck == 0 && *mode_wrong == 0 && differ;
}

// flit's rate (v14), the fifth shift value: how many steps fall in 8 seconds at 120 beats a minute (16 beats) for
// each rate, the first at the start among them; random's steps are each a 32nd, a 16th, an 8th or a quarter long,
// and of more than one length. Not handed, or out of range, it is as documented: 16ths, and held to its ends.
static int rate_steps(int rate, unsigned count, int* lengths_seen, bool* on_grid) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    const int v[4] = { 500, 20, 0, 100 };
    const int more[FLITTER_MORE_ALL] = { 80, 0, 0, 0, rate };
    int moved[4], steps = 0, last = 0;
    flitter_u32 before = 0;
    *lengths_seen = 0; *on_grid = true;
    int blocks = (int)(8.0 * FS / FRAMES);
    const double thirtysecond = FS / 16.0 / FRAMES;                        // blocks in a 32nd at 120: 43.07
    for (int b = 0; b < blocks; ++b) {
        flitter_control(&s, v, b == 0, more, count, flitter_playing(0), 0, FRAMES, moved);
        if (s.flit_seed != before) {
            if (steps) {
                double n = (b - last) / thirtysecond;                      // the step just ended, in 32nds
                int whole = (int)(n + 0.5);
                if (std::fabs(n - whole) > 0.06 || (whole != 1 && whole != 2 && whole != 4 && whole != 8 && whole != 32)) *on_grid = false;
                *lengths_seen |= whole;                                    // 1, 2, 4, 8 and 32 are bits of their own
            }
            ++steps; last = b;
        }
        before = s.flit_seed;
    }
    return steps;
}
static bool check_flit_rates(int counted[8]) {
    int seen = 0; bool grid = true, ok = true;
    const int want[5] = { 128, 64, 32, 16, 4 };                            // 16 beats: the first step at the start
    for (int rate = 0; rate < 5; ++rate) {
        counted[rate] = rate_steps(rate, FLITTER_MORE_ALL, &seen, &grid);
        ok = ok && grid && counted[rate] >= want[rate] && counted[rate] <= want[rate] + 1 && seen == (rate == 4 ? 32 : 1 << rate);
    }
    counted[5] = rate_steps(FLITTER_RATE_RANDOM, FLITTER_MORE_ALL, &seen, &grid);
    ok = ok && grid && counted[5] > 17 && counted[5] < 129 && (seen & (seen - 1)) != 0 && (seen & 32) == 0;   // several lengths
    counted[6] = rate_steps(0, FLITTER_MORE, &seen, &grid);                // the rate not handed: 16ths
    counted[7] = rate_steps(99, FLITTER_MORE_ALL, &seen, &grid);           // past its range: held at random
    int below = rate_steps(-3, FLITTER_MORE_ALL, &seen, &grid);            // below: held at 32nds
    return ok && counted[6] == counted[1] && counted[7] == counted[5] && below == counted[0];
}

// A place made fresh in the middle of playing must go on exactly as a new one: whatever its memory held.
static bool check_fresh_is_new() {
    for (int filled = 0; filled < 2; ++filled) {
        FlitterState a, b; std::memset(&a, 0, sizeof a); std::memset(&b, 0, sizeof b);
        Saw saw; std::srand(31);
        const int more[FLITTER_MORE_ALL] = { 70, 80, 60, 100, FLITTER_RATE_RANDOM };
        const int busy[4] = { 350, 97, 40, 100 }, after[4] = { 600, 70, 20, 100 };
        for (int blk = 0; blk < 300; ++blk) {                              // a: loud, singing, everything on
            int l[FRAMES], r[FRAMES];
            for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = to_q31(saw.next());
            flitter_block(&a, l, r, FRAMES, busy, blk == 0, more, FLITTER_MORE_ALL, flitter_playing(blk % 9 == 0 ? 110 : 0, 0, blk > 100, 6));
        }
        if (filled) std::memset(&a, 0xff, sizeof a);                       // or memory full of anything at all
        for (int blk = 0; blk < 400; ++blk) {
            int l1[FRAMES], r1[FRAMES], l2[FRAMES], r2[FRAMES];
            for (int n = 0; n < FRAMES; ++n) l1[n] = r1[n] = l2[n] = r2[n] = to_q31(saw.next());
            FlitterPlaying p = flitter_playing(blk % 11 == 0 ? 90 : 0, 0, blk > 50, 6);
            flitter_block(&a, l1, r1, FRAMES, after, blk == 0, more, FLITTER_MORE_ALL, p);
            flitter_block(&b, l2, r2, FRAMES, after, blk == 0, more, FLITTER_MORE_ALL, p);
            for (int n = 0; n < FRAMES; ++n) if (l1[n] != l2[n] || r1[n] != r2[n]) return false;
        }
    }
    return true;
}

// One buffer for both sides (a mono effect's way, right == left) is filtered once, as the left side; and a block
// shorter than 64 frames takes its settings at once, with no glide from the last block's.
static bool check_mono_and_short_blocks() {
    FlitterState a, b; std::memset(&a, 0, sizeof a); std::memset(&b, 0, sizeof b);
    Saw saw;
    const int more[4] = { 0, 40, 0, 0 };
    for (int blk = 0; blk < 200; ++blk) {
        int m[FRAMES], l[FRAMES], r[FRAMES];
        for (int n = 0; n < FRAMES; ++n) m[n] = l[n] = r[n] = to_q31(saw.next());
        const int v[4] = { 300 + blk, 80, 30, 100 };
        flitter_block(&a, m, m, FRAMES, v, blk == 0, more, 4, flitter_playing(0));
        flitter_block(&b, l, r, FRAMES, v, blk == 0, more, 4, flitter_playing(0));
        for (int n = 0; n < FRAMES; ++n) if (m[n] != l[n]) return false;
    }
    // short block: two places alike but for what they remember of the last settings; a 32-frame block at new
    // settings must come out the same from both
    FlitterState c = b, d = b;
    const int jumped[4] = { 800, 30, 60, 100 };
    int to[FLITTER_SETTINGS];
    flitter_targets(jumped, to);
    for (int i = 0; i < FLITTER_SETTINGS; ++i) { d.now[i] = to[i]; d.right_now[i] = to[i]; }
    int l1[FRAMES], r1[FRAMES], l2[FRAMES], r2[FRAMES];
    for (int n = 0; n < FRAMES; ++n) l1[n] = r1[n] = l2[n] = r2[n] = to_q31(saw.next());
    const int none[4] = { 0, 0, 0, 0 };
    flitter_block(&c, l1, r1, 32, jumped, 0, none, 4, flitter_playing(0));
    flitter_block(&d, l2, r2, 32, jumped, 0, none, 4, flitter_playing(0));
    for (int n = 0; n < 32; ++n) if (l1[n] != l2[n] || r1[n] != r2[n]) return false;
    for (int n = 32; n < FRAMES; ++n) if (l1[n] != l2[n]) return false;     // and the frames past the block untouched
    return true;
}

// Knob values outside their ranges are held to them: the sound is the same as at the ends.
static bool check_values_held() {
    const int over[4] = { 1500, 150, 150, 150 }, top[4] = { 1000, 100, 100, 100 };
    const int under[4] = { -5, -5, -5, -5 }, bottom[4] = { 0, 0, 0, 0 };
    const int* pairs[2][2] = { { over, top }, { under, bottom } };
    for (int which = 0; which < 2; ++which) {
        FlitterState a, b; std::memset(&a, 0, sizeof a); std::memset(&b, 0, sizeof b);
        Saw saw;
        for (int blk = 0; blk < 100; ++blk) {
            int l1[FRAMES], r1[FRAMES], l2[FRAMES], r2[FRAMES];
            for (int n = 0; n < FRAMES; ++n) l1[n] = r1[n] = l2[n] = r2[n] = to_q31(saw.next());
            flitter_block(&a, l1, r1, FRAMES, pairs[which][0], blk == 0, nullptr, 0, flitter_playing(0));
            flitter_block(&b, l2, r2, FRAMES, pairs[which][1], blk == 0, nullptr, 0, flitter_playing(0));
            for (int n = 0; n < FRAMES; ++n) if (l1[n] != l2[n] || r1[n] != r2[n]) return false;
        }
    }
    return true;
}

// tangle cannot start the song (v10): a burst, then silence, with tangle at 100 and the resonance knob at 60 to 90
// at low cutoffs, where link 4 lifts resonance most. Five seconds on there must be silence.
static bool check_tangle_does_not_sing(double* loudest) {
    *loudest = 0;
    const int cases[6][2] = { {100, 60}, {300, 70}, {500, 77}, {0, 90}, {0, 95}, {100, 93} };
    for (const auto& c : cases) {
        FlitterState s; std::memset(&s, 0, sizeof s);
        std::srand(41);
        const int more[4] = { 0, 0, 0, 100 };
        int blocks = (int)(5.5 * FS / FRAMES);
        for (int b = 0; b < blocks; ++b) {
            int l[FRAMES], r[FRAMES];
            for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = b < 20 ? (int)((unsigned)std::rand() * 2654435761u) >> 1 : 0;
            const int v[4] = { c[0], c[1], 0, 100 };
            flitter_block(&s, l, r, FRAMES, v, b == 0, more, 4, flitter_playing(0));
            if (b >= blocks - 300) for (int n = 0; n < FRAMES; ++n) *loudest = std::fmax(*loudest, std::fabs(from_q31(l[n])));
        }
    }
    return *loudest == 0;
}

// ---------------------------------------------------------------- the checks with exact answers

static bool check_silence() {
    FlitterState s; std::memset(&s, 0, sizeof s);
    for (int b = 0; b < 200; ++b) {
        int l[FRAMES] = {}, r[FRAMES] = {};
        int v[4] = {b * 5 % 1001, 100, b % 101, 100};
        int more[FLITTER_MORE] = { b % 101, (b % 201) - 100, (b * 7) % 101, (b * 3) % 101 };   // all four swept too
        flitter_block(&s, l, r, FRAMES, v, b == 0, more, FLITTER_MORE, flitter_playing(b % 7 == 0 ? 127 : 0));   // notes too
        for (int n = 0; n < FRAMES; ++n) if (l[n] || r[n]) return false;
    }
    return true;
}

static bool check_mix_zero_passes() {
    FlitterState s; std::memset(&s, 0, sizeof s);
    std::srand(7);
    for (int b = 0; b < 200; ++b) {
        int l[FRAMES], r[FRAMES], keep[FRAMES];
        for (int n = 0; n < FRAMES; ++n) keep[n] = l[n] = r[n] = (int)((unsigned)std::rand() * 2654435761u);
        int v[4] = {500, 90, 30, 0};
        int more[FLITTER_MORE] = { 100, 100, 100, 100 };          // all four at most: mix 0 must still pass untouched
        flitter_block(&s, l, r, FRAMES, v, b == 0, more, FLITTER_MORE, flitter_playing(b % 5 == 0 ? 127 : 0));
        if (b > 0) for (int n = 0; n < FRAMES; ++n) if (l[n] != keep[n] || r[n] != keep[n]) return false;
    }
    return true;
}

// Resonance 90, the top of the plain range, with full-scale noise and everything else moving, then silence: it must
// not run away, and must die away to nothing. (tangle stays 0 here: its link 4 would lift resonance into the hot zone.)
static bool check_full_resonance_dies_away(double* tail_peak) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    std::srand(3);
    for (int b = 0; b < 2000; ++b) {
        int l[FRAMES], r[FRAMES];
        bool loud = b < 1000;
        for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = loud ? (int)((unsigned)std::rand() * 2654435761u) : 0;
        int v[4] = {(b * 7) % 1001, 90, (b / 50) % 101, 100};
        int more[FLITTER_MORE] = { (b * 13) % 101, (b % 3 - 1) * 100, (b / 20) % 101, 0 };  // moving, follow jumping
        flitter_block(&s, l, r, FRAMES, v, b == 0, more, FLITTER_MORE,
                      flitter_playing(loud && b % 4 == 0 ? 127 : 0, 20000000u + (unsigned)b * 50000u, b % 300 < 150));
        if (b >= 1900) for (int n = 0; n < FRAMES; ++n) {
            double y = std::fabs(from_q31(l[n]));
            if (y > *tail_peak) *tail_peak = y;
        }
    }
    return *tail_peak < 1e-6;
}

// Full resonance (v9) with everything moving, tangle included, under full-scale noise: it sings rather than dying
// away, but the limiter must hold it: the sound stays finite and within full scale the whole time.
static bool check_full_resonance_held(double* loudest) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    std::srand(13);
    *loudest = 0;
    for (int b = 0; b < 3000; ++b) {
        int l[FRAMES], r[FRAMES];
        bool loud = b < 1500;
        for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = loud ? (int)((unsigned)std::rand() * 2654435761u) : 0;
        int v[4] = {(b * 7) % 1001, 100, (b / 50) % 101, 100};
        int more[FLITTER_MORE] = { (b * 13) % 101, (b % 3 - 1) * 100, (b / 20) % 101, (b / 7) % 101 };
        flitter_block(&s, l, r, FRAMES, v, b == 0, more, FLITTER_MORE,
                      flitter_playing(loud && b % 4 == 0 ? 127 : 0, 20000000u + (unsigned)b * 50000u, b % 300 < 150));
        if (b >= 1500) for (int n = 0; n < FRAMES; ++n) {
            double y = std::fabs(from_q31(l[n]));
            if (y > *loudest) *loudest = y;
        }
    }
    return *loudest <= 1.0;
}

// Self-oscillation: a short burst of noise, then silence, at a held cutoff. Answers the song's level (RMS over the
// last second, in full scales), how steady it is (the last half second's RMS over the half before), and its pitch.
struct Song { double rms, steady, hz; bool silent_first; };
static Song sing(int resonance, int mode, int cutoff) {
    FlitterState s; std::memset(&s, 0, sizeof s);
    std::srand(17);
    Song song = { 0, 0, 0, true };
    int blocks = (int)(4.0 * FS / FRAMES), quiet = (int)(1.0 * FS / FRAMES);
    double a = 0, b2 = 0; int na = 0, nb = 0, crossings = 0; int last = 0;
    for (int b = 0; b < blocks; ++b) {
        int l[FRAMES], r[FRAMES];
        bool burst = b >= quiet && b < quiet + 20;           // a second of silence first: it must not start alone
        for (int n = 0; n < FRAMES; ++n) l[n] = r[n] = burst ? (int)((unsigned)std::rand() * 2654435761u) >> 2 : 0;
        int v[4] = { cutoff, resonance, mode, 100 };
        flitter_block(&s, l, r, FRAMES, v, b == 0, nullptr, 0, flitter_playing(0));
        for (int n = 0; n < FRAMES; ++n) {
            double y = from_q31(l[n]);
            if (b < quiet && l[n] != 0) song.silent_first = false;
            if (b >= blocks - quiet) {
                if (b < blocks - quiet / 2) { a += y * y; ++na; } else { b2 += y * y; ++nb; }
                if ((l[n] >= 0) != (last >= 0)) ++crossings;
            }
            last = l[n];
        }
    }
    song.rms = std::sqrt((a + b2) / (na + nb));
    song.steady = na && nb && a > 0 ? std::sqrt((b2 / nb) / (a / na)) : 0;
    song.hz = crossings / 2.0;                               // over exactly one second
    return song;
}
static bool check_self_oscillation(Song* lp, Song* bp, Song* hp, Song* at97, Song* at94) {
    int cutoff = 500;
    double want = FLITTER_HZ[cutoff];
    *lp = sing(100, 0, cutoff); *bp = sing(100, 50, cutoff); *hp = sing(100, 100, cutoff);
    *at97 = sing(97, 0, cutoff); *at94 = sing(94, 0, cutoff);
    bool ok = true;
    for (const Song* x : { lp, bp, hp, at97 })
        ok = ok && x->silent_first && x->rms > 0.05 && x->rms < 0.4 && x->steady > 0.9 && x->steady < 1.1 &&
             x->hz > want * 0.9 && x->hz < want * 1.1;
    return ok && at94->silent_first && at94->rms == 0;   // true silence: the crumbs are let go
}

// The song across the whole cutoff range: in tune (within 2%) and at an even level (0.15 to 0.35) everywhere; and at
// 600 Hz at the level chosen by ear for v16, -14.2 dB of full scale (RMS) at resonance 100 and -19.8 at 96.
static bool check_song_across_range(double* lowest, double* highest, double* worst_tune) {
    *lowest = 9; *highest = 0; *worst_tune = 0;
    for (int c : { 0, 100, 300, 500, 700, 850, 950, 1000 }) {
        Song x = sing(100, 0, c);
        double tune = std::fabs(x.hz / FLITTER_HZ[c] - 1);
        *lowest = std::fmin(*lowest, x.rms); *highest = std::fmax(*highest, x.rms);
        *worst_tune = std::fmax(*worst_tune, tune);
    }
    double at100 = 20 * std::log10(sing(100, 0, 500).rms), at96 = 20 * std::log10(sing(96, 0, 500).rms);
    return *lowest > 0.15 && *highest < 0.35 && *worst_tune < 0.02 && std::fabs(at100 + 14.2) < 0.4 && std::fabs(at96 + 19.8) < 0.4;
}

int main(int argc, char** argv) {
    const char* wav_dir = argc > 1 ? argv[1] : nullptr;
    // least_snr: each scene's present match on the lower of the two arithmetic paths, less 6 dB.
    struct Scene { const char* name; double seconds; Values v; int input; double least_snr; int follow; int flit; int spread; int tangle; };
    Scene scenes[] = {
        {"01_lowpass_sweep", 8, lp_sweep, SAW, 77, 0, 0, 0, 0},
        {"02_lowpass_sweep_resonant", 8, lp_sweep_res, SAW, 64, 0, 0, 0, 0},
        {"03_bandpass_sweep", 8, bp_sweep, SAW, 75, 0, 0, 0, 0},
        {"04_highpass_sweep", 8, hp_sweep, SAW, 79, 0, 0, 0, 0},
        {"05_morph_lp_bp_hp", 8, morph, SAW, 102, 0, 0, 0, 0},
        {"06_resonance_0_to_100", 8, resonance, SAW, 83, 0, 0, 0, 0},
        {"07_mix_dry_to_wet", 6, mix, SAW, 96, 0, 0, 0, 0},
        {"08_lfo_wobble", 6, lfo_wobble, SAW, 90, 0, 0, 0, 0},
        {"09_coarse_knob_steps", 6, coarse_steps, SAW, 79, 0, 0, 0, 0},
        {"10_noise_full_resonance_sweep_down", 8, full_resonance_sweep, NOISE, 56, 0, 0, 0, 0},
        {"11_follow_opens_on_plucks", 6, follow_low, PLUCKS, 83, 80, 0, 0, 0},
        {"12_follow_closes_on_plucks", 6, follow_high, PLUCKS, 101, -80, 0, 0, 0},
        {"13_follow_kicks_on_a_held_note", 6, held_low, SAW, 105, 80, 0, 0, 0},
        {"14_flit_on_a_held_saw", 6, held_low, SAW, 84, 0, 80, 0, 0},
        {"15_flit_and_follow_on_plucks", 6, follow_high, PLUCKS, 106, 60, 60, 0, 0},
        {"16_all_tangled_on_plucks", 6, follow_low, PLUCKS, 64, 60, 70, 0, 100},
        {"17_spread_50_with_flit_on_a_saw", 6, held_low, SAW, 85, 0, 60, 50, 0},
        {"18_spread_100_resonant_sweep", 8, lp_sweep_res, SAW, 64, 0, 40, 100, 0},
        {"19_spread_100_singing", 6, spread_singing, PLUCKS, 57, 0, 30, 100, 0},
        {"20_resonance_hopping_over_80", 4, hot_hopping, PLUCKS, 70, 0, 0, 0, 0},
    };
    int failed = 0;
    std::printf("%-38s %10s %8s %10s  %s\n", "scene", "match dB", "peak", "at max %", "result");
    for (const Scene& sc : scenes) {
        int more[FLITTER_MORE] = { sc.flit, sc.follow, sc.spread, sc.tangle };
        Notes notes = std::strcmp(sc.name, "13_follow_kicks_on_a_held_note") == 0 ? quarter_notes : nullptr;
        Result r = run(sc.name, sc.seconds, sc.v, sc.input, wav_dir, more, FLITTER_MORE, notes);
        bool ok = r.bounded && r.snr_db >= sc.least_snr;
        if (!ok) ++failed;
        std::printf("%-38s %10.1f %8.3f %10.3f  %s\n", sc.name, r.snr_db, r.peak, r.at_ceiling, ok ? "ok" : "FAIL");
    }
    bool silent = check_silence();
    bool passes = check_mix_zero_passes();
    double tail = 0;
    bool dies = check_full_resonance_dies_away(&tail);
    double loudest = 0;
    bool held = check_full_resonance_held(&loudest);
    Song lp, bp, hp, at97, at94;
    bool sings = check_self_oscillation(&lp, &bp, &hp, &at97, &at94);
    double low_level = 0, high_level = 0, tune = 0;
    bool even = check_song_across_range(&low_level, &high_level, &tune);
    bool unchanged = check_follow_zero_changes_nothing();
    double plain = brightness(0), opens = brightness(80), closes = brightness(-80);
    bool moves = opens > plain * 1.5 && closes < plain / 1.5;
    double soft_x = 0, hard_x = 0;
    bool kicks = check_kicks_open_a_held_note(&soft_x, &hard_x);
    int at120 = 0, at90 = 0;
    bool tempo = check_flit_keeps_tempo(&at120, &at90);
    double still = flit_spread(0), flits = flit_spread(80);
    bool flitting = flits > 0.2 && flits > 5 * still;   // at 0 the 16ths differ a little only as the saw's cycles fall
    double brighter = 0, t0 = 0, t50 = 0, t100 = 0;
    bool spreads = check_spread(&brighter, &t0, &t50, &t100);
    bool untangled = check_tangle_zero_changes_nothing();
    int wrong_row = 0, reach = 0, stuck = 0, mode_wrong = 0;
    bool table = check_control_table(&wrong_row);
    bool flit_ok = check_flit_control(&reach, &stuck, &mode_wrong);
    bool fresh_ok = check_fresh_is_new();
    bool shapes = check_mono_and_short_blocks();
    bool held_values = check_values_held();
    double tangle_tail = 0;
    bool quiet_tangle = check_tangle_does_not_sing(&tangle_tail);
    int counted[8] = {};
    bool rates = check_flit_rates(counted);
    failed += !table + !flit_ok + !fresh_ok + !shapes + !held_values + !quiet_tangle + !rates;
    int st0 = 0, st100 = 0, ring0 = 0, ring100 = 0;
    bool links = check_tangle_links(&st0, &st100, &ring0, &ring100);
    failed += !silent + !passes + !dies + !held + !sings + !even + !unchanged + !moves + !kicks + !tempo + !flitting + !spreads + !untangled + !links;
    std::printf("%-38s %s\n", "silence in, silence out", silent ? "ok" : "FAIL");
    std::printf("%-38s %s\n", "mix 0 passes the sound bit for bit", passes ? "ok" : "FAIL");
    std::printf("%-38s %s (tail peak %.2e)\n", "resonance 90 dies away", dies ? "ok" : "FAIL", tail);
    std::printf("%-38s %s (loudest after the noise %.3f of full scale)\n", "full resonance held by the limiter",
                held ? "ok" : "FAIL", loudest);
    std::printf("%-38s %s (at cutoff %.0f Hz; not alone from silence)\n", "resonance 100 sings on its own", sings ? "ok" : "FAIL",
                (double)FLITTER_HZ[500]);
    const char* names[4] = { "100 low-pass", "100 band-pass", "100 high-pass", "97 low-pass" };
    const Song* songs[4] = { &lp, &bp, &hp, &at97 };
    for (int i = 0; i < 4; ++i)
        std::printf("    %-14s level %.2f, steady %.3f, pitch %.1f Hz\n", names[i], songs[i]->rms, songs[i]->steady, songs[i]->hz);
    std::printf("    %-14s level %.1e (dies away)\n", "94 low-pass", at94.rms);
    std::printf("%-38s %s (20 Hz to 18 kHz: level %.2f to %.2f, pitch within %.2f%%)\n", "the song is even across the range",
                even ? "ok" : "FAIL", low_level, high_level, tune * 100);
    std::printf("%-38s %s\n", "follow 0 changes nothing, bit for bit", unchanged ? "ok" : "FAIL");
    std::printf("%-38s %s (brightness %.2fx open, %.2fx closed)\n", "follow moves the cutoff both ways", moves ? "ok" : "FAIL",
                opens / plain, closes / plain);
    std::printf("%-38s %s (brightness %.2fx soft notes, %.2fx hard)\n", "notes kick a held note open", kicks ? "ok" : "FAIL",
                soft_x, hard_x);
    std::printf("%-38s %s (4 s: %d steps at 120, %d at 90; the tape's start begins one)\n", "flit keeps the unit's tempo",
                tempo ? "ok" : "FAIL", at120, at90);
    std::printf("%-38s %s (16ths' brightness varies %.0f%% at flit 80, %.1f%% at 0)\n", "flit moves the sound", flitting ? "ok" : "FAIL",
                flits * 100, still * 100);
    std::printf("%-38s %s (right %.1fx as bright as left at 100; flit in step %.2f at 0, %.2f at 50, %.2f at 100)\n",
                "spread parts the two sides", spreads ? "ok" : "FAIL", brighter, t0, t50, t100);
    std::printf("%-38s %s\n", "tangle 0 changes nothing, bit for bit", untangled ? "ok" : "FAIL");
    std::printf("%-38s %s (23 rows worked by hand%s)\n", "the control's answers, exactly", table ? "ok" : "FAIL",
                table ? "" : "; see the row above");
    std::printf("%-38s %s (reach %d of 300 steps; stuck off home %d of 40; mode off %d times)\n", "flit's reach, way home and link 3",
                flit_ok ? "ok" : "FAIL", reach, stuck, mode_wrong);
    std::printf("%-38s %s (8 s at 120: %d at 32nds, %d at 16ths, %d at 8ths, %d at quarters, %d at bars, %d at random)\n",
                "flit's rates", rates ? "ok" : "FAIL", counted[0], counted[1], counted[2], counted[3], counted[4], counted[5]);
    std::printf("%-38s %s\n", "fresh mid-play is a new place", fresh_ok ? "ok" : "FAIL");
    std::printf("%-38s %s\n", "one buffer for both; short blocks", shapes ? "ok" : "FAIL");
    std::printf("%-38s %s\n", "out-of-range knobs are held", held_values ? "ok" : "FAIL");
    std::printf("%-38s %s (5 s after a burst: %.1e)\n", "tangle cannot start the song", quiet_tangle ? "ok" : "FAIL", tangle_tail);
    std::printf("%-38s %s (loud saw, 4 s: %d flit steps at tangle 0, %d at 100; ring %d blocks at 0, %d at 100)\n",
                "tangle's links act", links ? "ok" : "FAIL", st0, st100, ring0, ring100);
    std::printf("\n%s\n", failed ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED");
    if (wav_dir) std::printf("WAV files written to %s\n", wav_dir);
    return failed ? 1 : 0;
}
