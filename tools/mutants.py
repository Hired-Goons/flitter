#!/usr/bin/env python3
"""Tests the test: plants one bug at a time in a copy of flitter_dsp.h and runs the host test on both arithmetic
paths. A bug the test still passes ("SURVIVES") is a hole in the test. Run from the repo: python3 tools/mutants.py
Takes a few minutes. Changes nothing in the repo (it works in a temporary folder).
When the core changes and a pattern below no longer matches, the run says so: bring the pattern up to date."""
import os, shutil, subprocess, sys, tempfile

MUTANTS = [
    ("hot right side runs on the left's settings",
     "flitter_side<1>(right, frames, &s->ic1[1], &s->ic2[1], right_from, right_step)",
     "flitter_side<1>(right, frames, &s->ic1[1], &s->ic2[1], from, step)"),
    ("cold right side runs on the left's settings",
     "flitter_side<0>(right, frames, &s->ic1[1], &s->ic2[1], right_from, right_step)",
     "flitter_side<0>(right, frames, &s->ic1[1], &s->ic2[1], from, step)"),
    ("one buffer for both sides is filtered twice",
     "if (right != left) flitter_side<0>(", "flitter_side<0>("),
    ("the tape's start no longer begins a step",
     "int begin = fresh || (tape && !s->flit_tape);", "int begin = fresh;"),
    ("fresh leaves the integrators uncleared",
     "        s->ic1[0] = s->ic1[1] = s->ic2[0] = s->ic2[1] = 0;\n        for (int i = 0; i < FLITTER_SETTINGS; ++i) { s->now[i]",
     "        for (int i = 0; i < FLITTER_SETTINGS; ++i) { s->now[i]"),
    ("fresh leaves the envelope and kick uncleared",
     "if (start) s->env = s->kick = 0;", ";"),
    ("fresh leaves the hot flag", "int hot = now_hot || (!start && s->hot);", "int hot = now_hot || s->hot;"),
    ("the hot zone's carry-over dropped", "int hot = now_hot || (!start && s->hot);", "int hot = now_hot;"),
    ("a short block glides from stale settings", "int whole = frames == FLITTER_FRAMES;", "int whole = 1;"),
    ("follow's depth 5 to 4", "FLITTER_FOLLOW_STEPS = 5", "FLITTER_FOLLOW_STEPS = 4"),
    ("follow ignores velocity", "playing.velocity, follow, s->ring", "0, follow, s->ring"),
    ("follow falls twice as fast", "FLITTER_RELEASE_SHIFT = 8", "FLITTER_RELEASE_SHIFT = 7"),
    ("flit's reach 3 to 2", "FLITTER_FLIT_REACH = 3", "FLITTER_FLIT_REACH = 2"),
    ("flit's seed ignores the place", " ^ (p.seed * 0x9e3779b9u)", ""),
    ("flit's glide rounds down again (v9's stall)",
     "s->flit_now += (d + (d > 0 ? (1 << FLITTER_FLIT_GLIDE) - 1 : 0)) >> FLITTER_FLIT_GLIDE;",
     "s->flit_now += d >> FLITTER_FLIT_GLIDE;"),
    ("flit's rate ignored", "more_count > (flitter_u32)FLITTER_RATE ? more[FLITTER_RATE] : FLITTER_RATE_16;", "FLITTER_RATE_16;"),
    ("flit's bar half as long", "{ 1, 2, 4, 8, 32, 2 }", "{ 1, 2, 4, 8, 16, 2 }"),
    ("flit's random rate never draws a length", "s->flit_length = 1u << ((x >> 3) & 3u);", "s->flit_length = 2u;"),
    ("spread's tilt off", "int apart = spread * FLITTER_SPREAD_REACH;", "int apart = 0;"),
    ("a value not handed is read anyway", "more_count > (flitter_u32)FLITTER_SPREAD ?", "more_count > 0u ?"),
    ("tangle link 2 removed", "spread + ((loud * FLITTER_SPREAD_MOST) >> 8)", "spread"),
    ("tangle link 3 removed", "((flit_left * knot) >> 10)", "0"),
    ("tangle link 4 halved", "((lower * knot * 41) >> 18)", "((lower * knot * 41) >> 19)"),
    ("tangle link 4 may start the song again (v9)",
     "((lower * knot * 41) >> 18), 0, FLITTER_RES_TANGLE_MOST)", "((lower * knot * 41) >> 18), 0, FLITTER_RESONANCE_MOST)"),
    ("tangle link 5 removed", "s->ring = flitter_held((moved[FLITTER_RESONANCE] * knot * 3) >> 9, 0, FLITTER_RING_MOST);", "s->ring = 0;"),
    ("silence's crumbs kept", "    if (peak == 0) {", "    if (0) {"),
    ("mix not held to its range", "int mix = flitter_held(values[FLITTER_MIX], 0, FLITTER_MIX_MOST);", "int mix = values[FLITTER_MIX];"),
    ("the limiter's scale not capped", "c > FLITTER_ONE ? FLITTER_ONE : c;", "c;"),
    ("band-pass's weight back to a peak held at 1", "int kb = k > FLITTER_ONE ? k : (k + FLITTER_ONE) >> 1;", "int kb = k;"),
    ("the song as loud as v14's", "-10986775, -13421772,", "-42106208, -53687088,"),
    ("the song at 96 too quiet to start low", "    -3681784, -6116781,", "    -920446, -6116781,"),
    ("the edge of singing one step out", "FLITTER_K_TOP[resonance - FLITTER_RES_HOT - 1]", "FLITTER_K_TOP[resonance - FLITTER_RES_HOT]"),
]

def main():
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    compiler = os.environ.get("CXX", "c++")
    core = open(os.path.join(here, "flitter", "flitter_dsp.h")).read()
    survived = stale = 0
    for name, old, new in MUTANTS:
        if core.count(old) != 1:
            print("%-48s PATTERN STALE (found %d times)" % (name, core.count(old))); stale += 1; continue
        with tempfile.TemporaryDirectory() as tmp:
            shutil.copytree(os.path.join(here, "flitter"), os.path.join(tmp, "flitter"))
            shutil.copytree(os.path.join(here, "host"), os.path.join(tmp, "host"), ignore=shutil.ignore_patterns("out*", "flitter_test*[!p]"))
            open(os.path.join(tmp, "flitter", "flitter_dsp.h"), "w").write(core.replace(old, new))
            caught = False
            for flag in ([], ["-DFLITTER_MODEL_BFIN"]):
                exe = os.path.join(tmp, "t")
                build = subprocess.run([compiler, "-std=c++17", "-O1", "-Wno-unused-function"] + flag + ["-o", exe, os.path.join(tmp, "host", "flitter_test.cpp")],
                                       capture_output=True)
                if build.returncode != 0: caught = True; break          # does not even compile: caught
                try: run = subprocess.run([exe], capture_output=True, timeout=600, cwd=tmp)
                except subprocess.TimeoutExpired: caught = True; break
                if run.returncode != 0: caught = True; break
            print("%-48s %s" % (name, "caught" if caught else "SURVIVES"))
            survived += not caught
            sys.stdout.flush()
    print("\n%d planted bugs: %d caught, %d survive, %d stale patterns" % (len(MUTANTS), len(MUTANTS) - survived - stale, survived, stale))
    return 1 if survived or stale else 0

if __name__ == "__main__":
    sys.exit(main())
