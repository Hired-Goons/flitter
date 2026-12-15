// flitter: a classic multimode filter effect for the OP-1 Field, through open-field's base (levels 8 and 10).
//
// What the owner meets:
//   `flitter` in the unit's own lists of effects (between `fazer` and `grid`, alphabetically): a sound's (shift
//   and T3) and the master's (on the mixer). The unit's own key switches it on and off. It stands on the unit's
//   `nitro`: a sound saved with it keeps nitro's name and four knobs, switched off, so on a unit without the pack,
//   and on the original firmware, that sound plays dry.
//   Its four values, on the unit's four knobs and on its LFOs, which name them by these names:
//     cutoff     blue: 0 to 1000, 20 Hz to 18 kHz, every step the same musical interval (0.12 semitone). 700
//     resonance  second: 0 (a smooth corner, no peak) to 80 (a +9 dB peak); from 81 to 95 the edge of singing, the
//                peak climbing 1.8 dB a step to +36 dB; from 96 the filter sings on its own at the cutoff and keeps
//                singing after the sound stops, a steady tone, until resonance comes down. 20
//     mode       third: 0 low-pass, 50 band-pass, 100 high-pass, crossfaded smoothly in between. 0
//     mix        red: 0 (dry) to 100 (all filtered). 100
//   T3 shows its page (the mixer's T3 for the master): the base's blank page with the name `flitter`, on which the
//   pack paints the four values as the sound plays them, and `off` while the effect is switched off.
//   The shift layer (base 65's more values): hold shift on the page and the four knobs turn four more values, saved
//   with the sound and reachable by the unit's own LFO (T4, its red knob past the last parameter):
//     flit       blue: 0 to 100. On every 16th at the unit's tempo the cutoff jumps to a new random place, gliding
//                there, up to flit x 3 steps either side (about 3 octaves at 100); steps begin with the tape. 0
//     follow     second: -100 to 100. The playing moves the cutoff: opens on harder playing, closes below 0. It blends
//                the sound's level (dense or loud playing holds it open) with each note's velocity (every note start
//                kicks it by its velocity, even on top of a held note). 0
//     spread     grey: 0 to 100. The left side's cutoff moves down and the right's up, up to two octaves apart at
//                100, and the right side's flit parts from the left's, wholly its own at 100. 0
//     tangle     red: 0 to 100. The parts steer each other, all five links scaled by it: louder playing makes flit
//                faster (to 32nds) and spread wider; each flit jump nudges mode; a lower cutoff adds resonance (as
//                far as 86: it never starts the filter singing); more resonance makes follow ring longer. 0
//   flit's rate (the fifth more value, on no knob): a click of the blue knob with shift held steps it through
//   1/16 (where it starts), 1/8, 1/4, bar, random and 1/32; the shift page shows it under flit.
//   While shift is held the page shows these four instead. Turns without shift go to the unit as before. On the
//   plain page a small mark in the knob's colour sits under a name while that knob's shift value is away from 0.
//   On a wagon of a train (fx train) flitter is the plain filter of four knobs: the base hands a hosted effect its
//   more values at their starts and the more helpers reach no wagon, so there the shift layer stands still, the page
//   says so, and shift and a knob go to the unit. The recipe declares "wagons", as open-field asks of new effects.
//
// The filter itself is flitter_dsp.h, shared with the Mac test program (host/flitter_test.cpp), so what was tested
// there is exactly what runs here. This file only hands the base's blocks to it, and draws the page.
//
// Modelled on open-field's example `crush` (examples/crush/crush.cpp, MIT licence), whose page code this follows.
// It changes no place of the firmware and names no address of it.
#include "build_r6e_card.h"
#include "flitter_dsp.h"

typedef unsigned int u32;
enum { ASK = 0, BLOCK_LEVEL_8 = 44, FRAME_LEVEL_4 = 40, VALUES = 4, SAID_MOST = 16 };

static_assert(sizeof(FlitterState) <= 128, "the recipe asks 128 bytes of working memory an instance");

// The pack's own card, written by tools/pack_build.py from its recipe.
extern "C" const Op1fCard op1f_card_flitter OP1F_NAMED("op1f_card_flitter");

// ---------------------------------------------------------------- the notes heard, on any thread

// Each note start, from the keyboard, a sequencer or MIDI, goes into a small ring: its velocity (1 to 127) and the
// instrument it went to (0 synth, 1 drum). The base calls flitter_note on whichever thread made the note, the audio
// thread among them, so it writes only single words and waits for nothing. Each place's block reads the notes it has
// not yet read. Two notes made at the very same moment on two threads may overwrite one slot: one kick is lost, which
// does no harm.
enum { NOTE_LEVEL = 24, RING = 16, RING_MASK = RING - 1, HOST_SYNTH = 0, HOST_DRUM = 1 };
static volatile u32 note_ring[RING];                      // velocity | instrument << 8
static volatile u32 note_count;                           // note starts heard since the start

extern "C" void flitter_note(const Op1fNote* e) OP1F_NAMED("flitter_note");
extern "C" void flitter_note(const Op1fNote* e) {
    if (e->bytes < (u32)NOTE_LEVEL || e->what != (u32)OP1F_NOTE_BEGINS) return;
    u32 at = note_count;
    note_ring[at & (u32)RING_MASK] = (e->velocity & 127u) | ((e->host & 255u) << 8);
    note_count = at + 1u;
}

// Whether notes on an instrument kick the flitter at a place: a synth sound hears the synth, a drum sound the drum,
// and the master and a pack's own place (an fx train wagon) hear both.
static int place_hears(u32 place, u32 host) {
    if (place < (u32)OP1F_PLACE_DRUM) return host == (u32)HOST_SYNTH;
    if (place < (u32)OP1F_PLACE_MASTER) return host == (u32)HOST_DRUM;
    return host == (u32)HOST_SYNTH || host == (u32)HOST_DRUM;
}

// The hardest note begun for this place since its last block (0 for none); a new instance starts from now.
static int notes_for(FlitterState* s, u32 place, u32 fresh) {
    u32 count = note_count;
    u32 seen = s->notes_seen;
    if (fresh || count - seen > (u32)RING) seen = fresh ? count : count - (u32)RING;
    int velocity = 0;
    for (; seen != count; ++seen) {
        u32 note = note_ring[seen & (u32)RING_MASK];
        int v = (int)(note & 127u);
        if (place_hears(place, note >> 8) && v > velocity) velocity = v;
    }
    s->notes_seen = count;
    return velocity;
}

// ---------------------------------------------------------------- the filter, on the audio thread

extern "C" void flitter_process(const Op1fEffectBlock* now) OP1F_NAMED("flitter_process");
extern "C" void flitter_process(const Op1fEffectBlock* now) {
    if (now->bytes < (u32)BLOCK_LEVEL_8 || now->state == 0) return;   // no memory: the sound passes dry
    u32 frames = now->frames > (u32)FLITTER_FRAMES ? (u32)FLITTER_FRAMES : now->frames;
    unsigned more_count = 0;
    const int* more = op1f_more_of_effect(now, &more_count);  // 0 and a count of 0 before base 65
    FlitterState* s = (FlitterState*)now->state;
    int velocity = notes_for(s, now->place, now->fresh);
    FlitterPlaying playing = flitter_playing(velocity, now->period, now->playing, now->place + 1u);
    flitter_block(s, now->left, now->right, frames, now->values, (int)now->fresh, more, more_count, playing);
}

// The display thread's word that a place's effect was made anew: its memory starts clean, and the next block's
// `fresh` sets the filter going from there.
extern "C" void flitter_reset(unsigned place, void* state) OP1F_NAMED("flitter_reset");
extern "C" void flitter_reset(unsigned place, void* state) {
    (void)place;
    if (state == 0) return;
    unsigned* word = (unsigned*)state;
    for (u32 i = 0; i < sizeof(FlitterState) / 4; ++i) word[i] = 0;
}

// ---------------------------------------------------------------- the page, on the display thread

// What `shown` was told last: single words, written by `shown`, read by the frame function.
static volatile u32 shown_where, shown_how;

extern "C" void flitter_shown(unsigned where, unsigned how) OP1F_NAMED("flitter_shown");
extern "C" void flitter_shown(unsigned where, unsigned how) {
    shown_where = where;
    shown_how = how;
}

// ---------------------------------------------------------------- the shift layer's knobs, on the thread that handles keys

enum { INPUT_LEVEL_2 = 36, KNOBS = 4, TURN_STEP_SHIFT = 10, TURN_MOST = 65536, BLUE_CLICK = 54 };

// Each knob's turns with shift held, in steps, counted up by the input function only; the frame function keeps its
// own count of what it has applied, so neither thread writes the other's word.
static volatile int shift_turned[KNOBS];
static volatile u32 rate_clicked;                         // the blue knob's clicks with shift held, counted likewise
// Whether the place whose page is up has the shift layer's values at all, as the frame function last found it (it
// asks the base for the first of them). On a train's wagon it has none: the base hands a hosted effect its more
// values at their starts and the more helpers answer for no wagon, whether the train shows the wagon at its own
// place (32 and up) or at the sound's (on the unit, v11 showed four dashes on a wagon: the place was not 32 and up).
static volatile u32 shift_there;

extern "C" int flitter_input(const Op1fInput* e) OP1F_NAMED("flitter_input");
extern "C" int flitter_input(const Op1fInput* e) {
    if (e->bytes < (u32)INPUT_LEVEL_2) return 0;
    // The blue knob's click with shift held, on flitter's own page where it has its shift values: flit's rate steps
    // on. The click is a down and then an up of key 54; both are taken, the down counted.
    if (e->key == (u32)BLUE_CLICK && e->what != (u32)OP1F_TURN) {
        if (e->mine == 0 || shift_there == 0) return 0;
        if (e->what == (u32)OP1F_DOWN_SHIFT || (e->what == (u32)OP1F_DOWN && e->shift)) {
            rate_clicked = rate_clicked + 1u;
            return 1;
        }
        return e->what == (u32)OP1F_UP && e->shift ? 1 : 0;
    }
    if (e->what != (u32)OP1F_TURN || e->shift == 0 || e->key >= (u32)KNOBS) return 0;   // the unit's, as before
    // Only while flitter's own page is the one the base shows (`mine`). Up to v10 a turn was also taken whenever
    // `shown` last said the page was up, which stays so while the unit's list of effects is open over it: with shift
    // still held there, flitter took the blue knob from the list (found on the unit).
    if (e->mine == 0) return 0;
    if (shift_there == 0) return 0;                                                   // a wagon has no shift layer
    int turn = e->turn > TURN_MOST ? TURN_MOST : e->turn < -TURN_MOST ? -TURN_MOST : e->turn;
    int steps = turn >= 0 ? turn >> TURN_STEP_SHIFT : -((-turn) >> TURN_STEP_SHIFT);  // 1024 a step, alike both ways
    shift_turned[e->key] = shift_turned[e->key] + steps;                              // more than 0 is up
    return 1;
}

static const char LOG_FILE[] = "op1f/flitter.cpp";        // the log shows "flitter"
static const unsigned KNOB[VALUES] = { OP1F_COLOUR(0x3c, 0x60, 0x87), OP1F_COLOUR(0x8a, 0x65, 0x3c),   // the field palette: blue, ochre,
                                       OP1F_COLOUR(0xa2, 0xa4, 0xa6), OP1F_COLOUR(0xe5, 0x28, 0x17) };  // grey and red, the four knobs
static const unsigned LIGHT_GREY = OP1F_COLOUR(0xcd, 0xd0, 0xc2);
static const unsigned GREY = OP1F_COLOUR(0xa2, 0xa4, 0xa6);
enum { COLUMN_FIRST = 60, COLUMN_PITCH = 120, VALUE_Y = 86, VALUE_SCALE = 3, NAME_Y = 122, NAME_SCALE = 2, OFF_Y = 176, OFF_SCALE = 2,
       MARK_Y = 146, MARK_WIDE = 28, MARK_TALL = 4, RATE_Y = 144 };

static struct {
    u32 said, lines;                                      // what the last line about the page said; how many such lines
    char text[12];
    int applied[KNOBS];                                   // shift turns already set into the more values
    u32 rate_applied;                                     // and the clicks already set into flit's rate
} page;

static const char* const MORE_NAME[FLITTER_MORE] = { "flit", "follow", "spread", "tangle" };
static const int MORE_LOW[FLITTER_MORE] = { 0, -FLITTER_FOLLOW_MOST, 0, 0 };
static const char* const RATE_NAME[FLITTER_RATE_MOST + 1] = { "1/32", "1/16", "1/8", "1/4", "bar", "rnd" };

// A whole number of 0 to 99,999 as text, with no division (the module links no runtime that divides).
static u32 number_text(char* out, u32 n) {
    static const u32 PLACES[5] = { 10000u, 1000u, 100u, 10u, 1u };
    u32 at = 0;
    for (u32 p = 0; p < 5u; ++p) {
        u32 digit = 0;
        while (n >= PLACES[p]) { n -= PLACES[p]; ++digit; }
        if (digit || at || p == 4u) out[at++] = (char)('0' + digit);
    }
    out[at] = 0;
    return at;
}

// A whole number of -99,999 to 99,999 as text.
static void signed_text(char* out, int n) {
    if (n < 0) { out[0] = '-'; number_text(out + 1, (u32)(-n)); }
    else number_text(out, (u32)n);
}

// The cutoff as the page shows it: "620", "1.2k", "12k".
static void hertz_text(char* out, u32 hz) {
    if (hz < 1000u) { number_text(out, hz); return; }
    u32 thousands = 0, hundreds = 0;
    while (hz >= 1000u) { hz -= 1000u; ++thousands; }
    while (hz >= 100u) { hz -= 100u; ++hundreds; }
    u32 at = number_text(out, thousands);
    if (thousands < 10u) { out[at++] = '.'; out[at++] = (char)('0' + hundreds); }
    out[at++] = 'k';
    out[at] = 0;
}

// The mode as the page shows it: where it stands between the three filters.
static const char* mode_text(int mode) {
    if (mode <= 12) return "lp";
    if (mode <= 37) return "lp-bp";
    if (mode <= 62) return "bp";
    if (mode <= 87) return "bp-hp";
    return "hp";
}

// A text in the base's font, centred on `middle`: five pixels and a space a character.
static void paint_centred(void* canvas, int middle, int y, const char* text, unsigned colour, int scale) {
    int characters = 0;
    while (text[characters]) ++characters;
    op1f_paint_text(canvas, middle - (((6 * characters - 1) * scale) >> 1), y, text, colour, scale);
}

static const char* place_said(u32 where, char* out) {
    if (where >= (u32)OP1F_PLACE_MASTER && where < (u32)OP1F_PLACE_HOSTED) return "the master";
    const char* host = where >= (u32)OP1F_PLACE_HOSTED ? "wagon " : where >= (u32)OP1F_PLACE_DRUM ? "drum " : "synth ";
    u32 at = 0;
    while (host[at]) { out[at] = host[at]; ++at; }
    number_text(out + at, (where >= (u32)OP1F_PLACE_HOSTED ? where - (u32)OP1F_PLACE_HOSTED : where & 7u) + 1u);
    return out;
}

// A line when the page comes onto the screen, goes, or the effect is switched on or off under it: the first sixteen.
static void say_page(u32 how, u32 where) {
    u32 up = how & (u32)OP1F_SHOWN_UP, off = how & (u32)OP1F_SHOWN_OFF;
    u32 said = up ? (up | off | ((where & 127u) << 4)) : 0u;   // places run to 16, and a wagon's from 32 to 95
    if (said == page.said) return;
    page.said = said;
    if (++page.lines > (u32)SAID_MOST) return;
    char place[16];
    if (up) op1f_log(3, LOG_FILE, 1, "flitter: its page is on the screen for %s, switched %s", place_said(where, place), off ? "off" : "on");
    else op1f_log(3, LOG_FILE, 2, "flitter: its page is no longer on the screen");
}

// The four values as the base hands them for the place whose page is up, each in its knob's colour over its name.
static void paint(void* canvas, u32 where, u32 how) {
    const Op1fEffect* effect = (const Op1fEffect*)op1f_card_flitter.asks[ASK].what;
    for (u32 i = 0; i < (u32)VALUES; ++i) {
        int middle = COLUMN_FIRST + (int)i * COLUMN_PITCH;
        int value = 0;
        const char* text = "-";
        if (op1f_param_heard(&op1f_card_flitter, ASK, where, i, &value) == 0) {      // as the sound plays it
            if (i == (u32)FLITTER_CUTOFF) {
                hertz_text(page.text, FLITTER_HZ[flitter_held(value, 0, FLITTER_CUTOFF_STEPS)]);
                text = page.text;
            } else if (i == (u32)FLITTER_MODE) {
                text = mode_text(flitter_held(value, 0, FLITTER_MODE_MOST));
            } else {
                number_text(page.text, (u32)flitter_held(value, 0, 100));
                text = page.text;
            }
        }
        paint_centred(canvas, middle, VALUE_Y, text, KNOB[i], VALUE_SCALE);
        paint_centred(canvas, middle, NAME_Y, effect->params[i].name, LIGHT_GREY, NAME_SCALE);
        // A mark under the name while the shift value on the same knob is away from its start (flit under cutoff,
        // follow under resonance, spread under mode, tangle under mix), as the place plays it: so a sound that moves
        // does not look like a plain filter.
        int more = 0;
        if (shift_there && op1f_more_heard(&op1f_card_flitter, ASK, where, i, &more) == 0 && more != 0)
            op1f_paint_box(canvas, middle - (MARK_WIDE >> 1), MARK_Y, MARK_WIDE, MARK_TALL, KNOB[i]);
    }
    if (how & (u32)OP1F_SHOWN_OFF) paint_centred(canvas, 240, OFF_Y, "off", GREY, OFF_SCALE);
}

// The shift layer's turns, set into the more values of the place whose page is up (the frame function is the one
// place op1f_more_set may be called from).
static void apply_shift_turns(u32 where) {
    for (u32 k = 0; k < (u32)KNOBS; ++k) {
        int turned = shift_turned[k];
        int steps = turned - page.applied[k];
        if (steps == 0) continue;
        page.applied[k] = turned;
        int value = 0;
        if (op1f_more_get(&op1f_card_flitter, ASK, where, k, &value) != 0) continue;   // not riding there: dropped
        op1f_more_set(&op1f_card_flitter, ASK, where, k, value + steps);              // the base holds it to its range
    }
    // flit's rate: a step on for each click, in the order 1/16, 1/8, 1/4, bar, random, 1/32 and round again.
    u32 clicked = rate_clicked;
    u32 clicks = clicked - page.rate_applied;
    page.rate_applied = clicked;
    int rate = 0;
    if (clicks != 0u && op1f_more_get(&op1f_card_flitter, ASK, where, (u32)FLITTER_RATE, &rate) == 0) {
        rate = flitter_held(rate, 0, FLITTER_RATE_MOST);
        for (clicks = clicks > 6u ? 6u : clicks; clicks != 0u; --clicks) rate = rate >= FLITTER_RATE_MOST ? 0 : rate + 1;
        op1f_more_set(&op1f_card_flitter, ASK, where, (u32)FLITTER_RATE, rate);
    }
}

// The shift layer's four values as the place plays them, in the knob colours. A wagon has none: two lines say so.
static void paint_shift(void* canvas, u32 where, u32 how) {
    if (shift_there == 0) {
        paint_centred(canvas, 240, VALUE_Y, "no shift values", LIGHT_GREY, NAME_SCALE);
        paint_centred(canvas, 240, NAME_Y, "here", LIGHT_GREY, NAME_SCALE);
        if (how & (u32)OP1F_SHOWN_OFF) paint_centred(canvas, 240, OFF_Y, "off", GREY, OFF_SCALE);
        return;
    }
    for (u32 i = 0; i < (u32)FLITTER_MORE; ++i) {
        int middle = COLUMN_FIRST + (int)i * COLUMN_PITCH;
        int value = MORE_LOW[i];
        const char* text = "-";
        if (op1f_more_heard(&op1f_card_flitter, ASK, where, i, &value) == 0) {
            signed_text(page.text, value);
            text = page.text;
        }
        paint_centred(canvas, middle, VALUE_Y, text, KNOB[i], VALUE_SCALE);
        paint_centred(canvas, middle, NAME_Y, MORE_NAME[i], LIGHT_GREY, NAME_SCALE);
    }
    // flit's rate under flit, in its knob's colour: the blue knob's click steps it on.
    int rate = FLITTER_RATE_16;
    if (op1f_more_heard(&op1f_card_flitter, ASK, where, (u32)FLITTER_RATE, &rate) == 0)
        paint_centred(canvas, COLUMN_FIRST, RATE_Y, RATE_NAME[flitter_held(rate, 0, FLITTER_RATE_MOST)], KNOB[0], NAME_SCALE);
    paint_centred(canvas, COLUMN_FIRST, OFF_Y, "shift", GREY, OFF_SCALE);
    if (how & (u32)OP1F_SHOWN_OFF) paint_centred(canvas, 240, OFF_Y, "off", GREY, OFF_SCALE);
}

extern "C" void flitter_frame(const Op1fFrame* now) OP1F_NAMED("flitter_frame");
extern "C" void flitter_frame(const Op1fFrame* now) {
    if (now->bytes < (u32)FRAME_LEVEL_4) return;
    u32 how = shown_how, where = shown_where;
    say_page(how, where);
    int first = 0;
    u32 there = (how & (u32)OP1F_SHOWN_UP) && where < (u32)OP1F_PLACE_HOSTED &&
                op1f_more_heard(&op1f_card_flitter, ASK, where, 0, &first) == 0;
    shift_there = there;
    if (there) apply_shift_turns(where);
    else {                                                                         // turns and clicks with no page up are dropped
        for (u32 k = 0; k < (u32)KNOBS; ++k) page.applied[k] = shift_turned[k];
        page.rate_applied = rate_clicked;
    }
    if (now->page == &op1f_card_flitter && now->canvas != 0 && (how & (u32)OP1F_SHOWN_UP)) {
        if (now->shift) paint_shift(now->canvas, where, how);
        else paint(now->canvas, where, how);
    }
}
