# SPDX-License-Identifier: GPL-3.0
# FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
"""The factory bank of 45, round 1: positions 1 to 15 (pads and drones 1-9, keys 10-15). See presets_bank45.py."""
from presets_bank45 import spec, newp
from presets_granular import REV
from presets_batch2 import CHO, LF, AM
from presets_batch3 import TD, FL, PK


def round1(pool):
    from bank45_wave import wave_presets
    WV = wave_presets()
    S = lambda *a, **kw: spec(*a, pool=pool, **kw)
    N = newp
    L = []
    a = L.append

    a(S("WARM PAD", cat="PAD", move="subtle", level=0.45, rows=[["RANDOM", "PITCH", 0.0]], macros=[0.5, 0.15, 0.2, 0.2],
        edit={"SRC": {"COLOR": 0.0}, "AMP": {"ATTACK": 0.66}, "FX2": {"MIX": 0.03}},
        rowfix={("A TIDES", "SHP.CUTOFF"): 0.12, ("A TIDE+", "SRC.COLOR"): 0.12, ("A TIDE+", "PAN"): 0.2}, drop=[(1, "SRC.COLOR"), (2, "MOD A.FREQ"), (3, "FX 2.MIX"), (3, "FX 2.SIZE"), (4, "SHP.RESO")],
        summary="Six-voice analogue pad: four detuned saws, a low-pass filter, a slow Tides loop, chorus and hall.",
        k=[("MORPH", "Dark and close at 0, warm and open by the middle, then a ringing folded edge from about 70% as filter FM and timbre fold arrive.",
            "SRC.COLOR .66 0 1 L; SHP.AUDIO FM .35 .7 1 SL; SRC.TIMBRE .35 .8 1 SL"),
           ("MOTION", "Tides drifts a little faster, then a gentle vibrato, pan sweep and cutoff wobble build; the top is a slow, rocking tremble.",
            "MOD A.FREQ .1 0 1 L; LFO.RATE 1 .2 .3 1 SL; LFO.RATE 3 .2 .5 1 SL; ROW 13 .015 .45 1 SL; ROW 14 .25 .3 1 S; ROW 17 .1 .6 1 SL"),
           ("WASH", "Close and almost dry at the bottom; the hall and chorus open steadily and past 60% the chorus feeds back and the tails stretch into a deep wash.",
            "FX 2.MIX .7 0 1 L; FX 2.SIZE .5 0 1 L; FX 1.MIX .25 .3 1 L; FX 1.FEEDBACK .7 .6 1 SL; AMP.RELEASE .45 .45 1 S; FX 1.DEPTH .5 .6 1 SL"),
           ("GRIT", "A little resonance and drift, then drive and a random per-note pitch scatter from the middle; the top is a rough, crushed pad.",
            "SHP.RESO .6 .2 1 SL; SHP.DRIVE 1 .3 1 SL; ROW @1 .14 .55 1 SL; SRC.DRIFT .8 .3 1 L; SHP.AUDIO FM .4 .6 1 SL; SRC.BITS -.6 .8 1 T")]))

    a(S("SILK STRINGS", cat="PAD", move="subtle", level=0.3, rows=[["RANDOM", "PITCH", 0.0]],
        drop=[(2, "MOD A.K1"), (3, "FX 2.MIX"), (3, "FX 1.WIDTH")], rowfix={("A PEAKS", "SHP.CUTOFF"): 0.15, ("A PEAKS", "AMP.LEVEL"): 0.08},
        summary="Slow ensemble strings: a Peaks LFO breathes the filter, chorus widens the section, a hall holds it.",
        k=[("BOW", "A soft bow at 0, brighter and slower to speak towards the middle, then a glassy filter-FM edge in the top third.",
            "SHP.AUDIO FM .3 .75 1 SL; SRC.TIMBRE .3 .8 1 SL"),
           ("BREATH", "The Peaks LFO speeds up and deepens a little; the section starts to bloom with a touch of pitch and chorus movement and at the top it gently shudders.",
            "MOD A.K1 .3 0 1 L; MOD A.K2 .4 .3 1 SL; LFO.RATE 1 .3 .3 1 SL; ROW 15 .02 .5 1 SL; ROW 13 .28 .5 1 S"),
           ("HALL", "A little reverb and chorus width open up; past 65% the chorus feeds back and the release lengthens into a soft wash.",
            "FX 2.MIX .22 0 1 L; FX 1.WIDTH .3 0 1 L; FX 1.FEEDBACK .35 .65 1 SL; AMP.RELEASE .2 .5 1 S; FX 2.SIZE .2 .4 1 L"),
           ("ROSIN", "Resonance and drift, then drive and a random pitch scatter per note near the top, and a bit-crush at the end.",
            "SHP.DRIVE .5 .5 1 SL; ROW @1 .05 .7 1 SL; SRC.BITS -.4 .9 1 T")]))

    a(WV["WAVE PAD"])

    a(S("VOX PAD", cat="PAD", move="subtle", level=0.35, rows=[["RANDOM", "PITCH", 0.0]], lfo_set={5: ("AMP.LEVEL", 0.0)}, edit={"LFO": {"SHAPE 3": "SQUARE"}, "SHP": {"CUTOFF": 0.28}},
        summary="A choir-like pad from Braids' vowel model, a slow Tides loop and a wide chorus.",
        k=[("VOWEL", "Round and quiet at 0, the vowel opens through the middle; the top breaks into a hard, ringing edge.",
            "SHP.AUDIO FM .6 .6 1 SL; SRC.TIMBRE .3 .7 1 SL"),
           ("BREATH", "Tides slowly moves the vowel and the filter; the top adds a fast tremolo and vibrato.",
            "LFO.RATE 1 .4 .3 1 SL; LFO.RATE 3 .5 .5 1 SL; ROW 13 .03 .5 1 SL; ROW 15 .3 .6 1 SL; ROW 18 .5 .55 1 SL"),
           ("CHAPEL", "Chorus and hall open; past 65% the choir smears into a long wash.",
            "FX 1.FEEDBACK .5 .65 1 SL; AMP.RELEASE .35 .5 1 S; FX 2.SIZE .2 .4 1 L"),
           ("AIR", "Resonance and drive add a grainy edge; past 70% a per-note pitch scatter and a bit-crush.",
            "ROW @1 .1 .65 1 SL; SRC.BITS -.4 .9 1 T; SRC.DRIFT .4 .3 1 L")]))

    a(S("VOWEL PAD", cat="PAD", move="medium", level=0.5, rows=[["RANDOM", "PITCH", 0.0]], edit={"SHP": {"CUTOFF": 0.0}}, drop=[(1, "SHP.CUTOFF")], rowfix={("A OUT 2", "SHP.CUTOFF"): 0.5},
        summary="A formant pad where a FUNC envelope pair sweeps the vowel and the filter on every note.",
        k=[("OPEN", "Closed and dark at 0, the vowel opens with a longer attack; the top folds the formants and rings.",
            "SHP.CUTOFF .6 0 1 L; SRC.RATE -.6 .7 1 SL; SHP.AUDIO FM .6 .6 1 L"),
           ("RISE", "The FUNC rise and fall times stretch, then LFO speeds and vibrato join; the top is a fast wobble.",
            "MOD A.RISE 1 .3 .3 1 L; LFO.RATE 1 .45 .4 1 SL; ROW 13 .35 .5 1 SL; MOD A.FALL 1 .3 .5 1 SL"),
           ("ROOM", "Reverb size and mix, and the chorus feedback, take the sound from a room to a flood.",
            "FX 1.FEEDBACK .55 .65 1 SL; AMP.RELEASE .3 .5 1 S; FX 1.DEPTH .4 .5 1 L"),
           ("CRUSH", "Drive and resonance, then a random pitch scatter and a bit-crush in the last third.",
            "ROW @1 .05 .7 1 SL; SRC.BITS -.4 .88 1 T; SRC.DRIFT .5 .3 1 L")]))

    a(S("TIDE PAD", cat="PAD", move="bold", level=0.6, rows=[["RANDOM", "PITCH", 0.0]], macros=[0.5, 0.5, 0.5, 0.38],
        edit={"SRC": {"COLOR": 0.0}, "SHP": {"CUTOFF": 0.15}}, drop=[(1, "SRC.COLOR"), (1, "SHP.CUTOFF")],
        lfo_tgt=[("SHP.CUTOFF", 0.15), ("SRC.COLOR", 0.1), ("FX 2.DEPTH", 0.1), None, ("SRC.TIMBRE", 0.1), ("AMP.LEVEL", 0.0)],
        summary="A saw pad whose Tides AR moves the colour, the cutoff and the reverb's shimmer, with a chorus behind it.",
        k=[("COLOUR", "A dark saw at 0, colour and cutoff opening and the Tides speed rising to the middle; the top is audio-rate FM and a sharp edge.",
            "SRC.COLOR .9 0 1 L; SHP.CUTOFF .5 0 1 L; FX 2.RATE .4 .3 1 L; FX 2.DEPTH .4 .6 1 SL; SHP.AUDIO FM .5 .6 1 SL; FX 1.SHIMMER .4 .65 1 SL"),
           ("MOTION", "The shape of the Tides AR and the LFO speeds move together; the top is a restless, fast-moving pad.",
            "LFO.RATE 1 .45 .3 1 SL; LFO.RATE 2 .4 .4 1 SL; ROW 13 .3 .5 1 SL; ROW 14 .3 .5 1 SL; LFO.RATE 3 .5 .4 1 SL; ROW 18 .6 .5 1 SL"),
           ("CLOUD", "The reverb opens and shimmers; the chorus feeds back and the tails run on and on.",
            "FX 1.SHIMMER .5 .4 1 SL; FX 2.FEEDBACK .45 .65 1 SL; AMP.RELEASE .3 .5 1 S; FX 1.DAMP -.25 .5 1 SL"),
           ("SCATTER", "Resonance and drive, then a random pitch scatter, a bit-crush and a wide chorus: the pad breaks into drifting pitched pieces.",
            "SRC.DRIFT .7 .5 1 SL; ROW @1 .08 .7 1 SL; SRC.BITS -.5 .8 1 T; FX 2.WIDTH .3 .6 1 SL; FX 2.MIX .4 .6 1 SL")]))

    a(S("HORN SECT", cat="PAD", move="medium", level=0.35, rows=[["RANDOM", "PITCH", 0.0]], macros=[0.28, 0.28, 0.28, 0.28], kscale=(1.8, 1.8, 1.8, 1.8),
        rowfix={("LFO 1", "PITCH"): 0.036, ("LFO 1", "SRC.TIMBRE"): 0.36}, drop=[(1, "SHP.F ATK")],
        summary="A brass section: four saws with a quick filter swell and a Tides envelope, vibrato that the knob brings in.",
        k=[("BITE", "Mellow at 0, a harder bite and more filter attack to the middle; the top is a blaring ringing edge.",
            "SHP.F ATK .08 0 1 L; SHP.AUDIO FM .5 .65 1 SL; SRC.TIMBRE .35 .75 1 SL"),
           ("VIBRATO", "A slow vibrato grows with the speed, then an uneven tremolo; the top shakes like a fast shake on a trumpet.",
            "ROW 15 .03 .45 1 SL; LFO.RATE 3 .4 .4 1 SL; ROW 17 .25 .5 1 SL; MOD A.FREQ .3 .5 1 SL"),
           ("HALL", "A little hall at 0, a big room by the top, the chorus feeding back from 65%.",
            "FX 1.FEEDBACK .5 .65 1 SL; AMP.RELEASE .35 .5 1 S; FX 2.SIZE .3 .3 1 L; FX 1.DEPTH .4 .5 1 L"),
           ("BLARE", "Resonance and colour rise; a random pitch scatter per note and a bit-crush at the very top.",
            "ROW @1 .05 .7 1 SL; SRC.BITS -.4 .9 1 T; SHP.DRIVE .4 .6 1 SL")]))

    a(S("PD SHIMMER", name="SHIMMER PAD", cat="PAD", move="subtle", level=0.3,
        slots={"SHP": "FILTER", "MODA": "TIDES", "FX2": "CHORUS"},
        edit={"SHP": FL("LP", 0.6, 0.05, 0.05, 0.0, 0.5, 0.1), "MODA": TD("LOOP", 0.12, 0.5), "SRC": {"COLOR": 0.15, "TIMBRE": 0.23}, "FX1": {"LO CUT": 0.5, "SHIMMER": 0.3},
              "FX2": CHO(0.25, "CHORUS", 0.2, 0.4, 0.9), "LFO": LF(("SINE", 0.1), ("DRIFT", 0.12), ("TRI", 0.08))},
        lfo_tgt=[("PITCH", 0.005), ("PAN", 0.1), ("FX 2.DEPTH", 0.1), None, ("SHP.CUTOFF", 0.04), ("AMP.LEVEL", 0.0)],
        rows=[["A TIDES", "SHP.CUTOFF", 0.25, "M2"], ["A TIDE+", "SRC.TIMBRE", 0.3, "M2"], ["RANDOM", "PITCH", 0.0]],
        macros=[0.5, 0.2, 0.5, 0.4],
        summary="A harmonic pad into a shimmer reverb (an octave of the tail rising) with a slow Tides loop and chorus.",
        k=[("TIMBRE", "Pure and soft at 0 to fuller harmonics by the middle; the top rings the filter with FM.",
            "SHP.CUTOFF .45 0 .7 L; SRC.COLOR .4 0 1 L; SHP.AUDIO FM .7 .55 1 SL; SHP.DRIVE .3 .6 1 SL"),
           ("MOTION", "Tides speeds up and the chorus widens; vibrato and tremolo come in at the top.",
            "MOD A.FREQ .35 0 1 L; LFO.RATE 1 .4 .3 1 SL; ROW 13 .03 .5 1 SL; ROW 15 .4 .4 1 S; LFO.RATE 3 .5 .45 1 SL; ROW 18 .5 .5 1 SL"),
           ("SHIMMER", "The octave tail grows from a hint to a rising cloud; past 70% the shimmer feeds on itself.",
            "FX 2.FEEDBACK .45 .65 1 SL; AMP.RELEASE .3 .5 1 S; FX 1.SIZE .1 .5 1 L"),
           ("GRIT", "A little drive, then a per-note pitch scatter and a bit-crush near the top.",
            "SHP.DRIVE .5 .5 1 SL; ROW @1 .05 .7 1 SL; SRC.BITS -.4 .9 1 T; SRC.DRIFT .4 .2 1 L")]))

    a(S("FX DEEP DRONE", name="DEEP DRONE", cat="PAD", move="bold", level=0.25,
        slots={"MODA": "TIDES"},
        edit={"SRC": {"MODEL": "SUB/", "OCTAVE": 0}, "MODA": TD("LOOP", 0.04, 0.5, 0.0, 0.7), "LFO": LF(("SINE", 0.05), ("DRIFT", 0.08), ("TRI", 0.06))},
        lfo_tgt=[("SHP.CUTOFF", 0.06), ("PAN", 0.15), ("PITCH", 0.004), None, ("SRC.TIMBRE", 0.05), None],
        rows=[["A TIDES", "SHP.CUTOFF", 0.3, "M2"], ["A TIDE+", "SRC.COLOR", 0.3, "M2"], ["RANDOM", "PITCH", 0.0]],
        macros=[0.5, 0.2, 0.5, 0.3],
        summary="A low sub drone, slowly opening and closing with a long chorus and a huge hall; a held note is a room tone.",
        k=[("DEPTH", "A deep sine-like hum at 0, the filter and timbre open into a buzzing saw drone; the top rings with filter FM.",
            "SRC.COLOR .3 0 1 L; SRC.TIMBRE .3 .3 1 L; SHP.AUDIO FM .35 .7 1 SL"),
           ("TIDE", "A very slow filter breathing at 0; the speed rises until it pulses; the top tremors the pitch.",
            "MOD A.FREQ .45 0 1 L; LFO.RATE 1 .5 .3 1 SL; ROW 15 .02 .5 1 SL; ROW 13 .3 .5 1 SL"),
           ("VOID", "Hall mix and chorus width grow; the release stretches and the chorus feeds back into a wash.",
            "FX 1.FEEDBACK .5 .6 1 SL; AMP.RELEASE .15 .5 1 S; FX 2.SIZE .1 .5 1 L"),
           ("ROT", "Drive and resonance, then a pitch scatter that spreads the drone into a cluster, and a bit-crush.",
            "ROW @1 .05 .65 1 SL; SRC.BITS -.4 .88 1 T; SRC.DRIFT .5 .2 1 L")]))

    # redo (feedback): 10-13 are four different keyboards. Each knob runs gentle to glitch/wash.
    a(N("TINE EP", "KEYS", {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": {"MODEL": "FM", "TIMBRE": 0.16, "COLOR": 0.5, "DRIFT": 0.04, "LEVEL": 1.0, "AD ATK": 0.0, "AD DEC": 0.22, "AD>TIMB": 0.3},
         "SHP": FL("LP", 0.36, 0.05, 0.05, 0.0, 0.6, 0.3),
         "FX1": CHO(0.3, "CHORUS", 0.25, 0.4, 0.85), "FX2": REV("PLATE", 0.4, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.6, "SUSTAIN": 0.12, "RELEASE": 0.35, "VEL AMT": 0.7},
        k=[("BARK", "A mellow, round tine at 0, a harder bark and a longer decay to the middle; past 70% the filter FM and drive turn it to a growl.",
            "SRC.TIMBRE .35 0 1 L; SRC.AD>TIMB .3 .2 1 L; SHP.CUTOFF .3 0 1 L; SHP.AUDIO FM .5 .7 1 SL; SHP.DRIVE .3 .6 1 SL"),
           ("TREMOLO", "A soft tremolo and slow pan at 0; the speed and depth grow to a fast chopper at the top.",
            "LFO.RATE 1 .45 .3 1 SL; ROW 13 .25 .1 1 SL; ROW 14 .3 .1 1 SL; LFO.RATE 3 .45 .4 1 SL; ROW 17 .4 .5 1 SL"),
           ("CHORUS", "A dry tine at 0, chorus and plate open to the middle; past 65% the chorus feeds back and the tail lengthens.",
            "FX 1.MIX .3 0 1 L; FX 2.MIX .3 0 1 L; FX 1.FEEDBACK .5 .65 1 SL; AMP.RELEASE .4 .5 1 S; FX 1.DEPTH .4 .3 1 L"),
           ("GROWL", "Clean at 0; a pitch scatter per note and a bit-crush come in the last third.",
            "ROW @1 .04 .7 1 SL; SRC.BITS -.5 .85 1 T; SRC.DRIFT .4 .3 1 L; SHP.RESO .3 .6 1 SL")],
        lfo=LF(("SINE", 0.45), ("DRIFT", 0.2), ("TRI", 0.15)),
        lfo_tgt=[("AMP.LEVEL", 0.06), ("PAN", 0.12), ("SHP.CUTOFF", 0.02), None, ("PAN", 0.0), None], rows=[["RANDOM", "PITCH", 0.0]],
        macros=(0.35, 0.2, 0.15, 0.1), voices=6, level=0.6, move="medium",
        summary="A tine electric piano: a soft FM tine with a short bark that dies into a round note, a gentle tremolo and pan, chorus and plate."))

    a(N("E PIANO", "KEYS", {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": {"MODEL": "FM", "TIMBRE": 0.16, "COLOR": 0.6, "DRIFT": 0.02, "LEVEL": 1.0, "AD ATK": 0.0, "AD DEC": 0.12, "AD>TIMB": 0.45},
         "SHP": FL("LP", 0.34, 0.0, 0.0, 0.0, 0.7, 0.3),
         "FX1": CHO(0.4, "CHORUS", 0.12, 0.3, 1.0), "FX2": REV("HALL", 0.35, 0.1)},
        {"ATTACK": 0.0, "DECAY": 0.72, "SUSTAIN": 0.0, "RELEASE": 0.4, "VEL AMT": 0.8},
        k=[("TONE", "A soft, glassy FM electric piano at 0, bell-like by the middle; the top rings with hard FM and fold.",
            "SRC.TIMBRE .35 0 1 L; SRC.COLOR .2 .5 1 SL; SHP.CUTOFF .25 0 1 L; SHP.AUDIO FM .5 .7 1 SL"),
           ("DRIFT", "Still at 0; a slow pan and swell grow, and the top is a fast, wide shimmer.",
            "LFO.RATE 1 .4 .3 1 SL; ROW 14 .5 .1 1 SL; ROW 13 .3 .3 1 SL; LFO.RATE 3 .4 .4 1 SL; ROW 17 .5 .4 1 SL; SRC.TIMBRE .15 .5 1 L"),
           ("SPACE", "A dry DX piano at 0, a wide chorus and a hall around it; past 65% the chorus feeds back and the release stretches.",
            "FX 1.MIX .3 0 1 L; FX 2.MIX .4 0 1 L; FX 1.FEEDBACK .5 .65 1 SL; AMP.RELEASE .4 .5 1 S; FX 2.SIZE .3 .3 1 L"),
           ("DIRT", "Clean at 0; a per-note pitch scatter and a bit-crush near the top.",
            "ROW @1 .07 .6 1 SL; SRC.BITS -.5 .8 1 T; SRC.DRIFT .5 .3 1 L; SHP.RESO .4 .5 1 SL")],
        lfo=LF(("SINE", 0.3), ("DRIFT", 0.2), ("TRI", 0.12)),
        lfo_tgt=[("AMP.LEVEL", 0.0), ("PAN", 0.08), None, None, ("PAN", 0.0), None], rows=[["RANDOM", "PITCH", 0.0]],
        macros=(0.35, 0.15, 0.3, 0.1), voices=6, level=0.5, move="subtle",
        summary="A DX-style electric piano: a glassy FM tine with a bright attack that mellows quickly, a slow pan, a wide chorus and a small hall."))

    a(N("SOFT PIANO", "KEYS", {"SRC": "BRAIDS", "SHP": "RINGS", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": {"MODEL": "//x3", "TIMBRE": 0.2, "COLOR": 0.5, "DRIFT": 0.03, "LEVEL": 1.0},
         "SHP": {"MODEL": "STRING", "STRUCT": 0.25, "BRIGHT": 0.4, "DAMPING": 0.75, "POSITION": 0.35, "EXCITE": 0.35, "MIX": 1.0, "SPREAD": 0.15, "FINE": 0.0},
         "FX1": CHO(0.12, "CHORUS", 0.15, 0.25, 0.8), "FX2": REV("HALL", 0.5, 0.18)},
        {"ATTACK": 0.0, "DECAY": 0.7, "SUSTAIN": 0.0, "RELEASE": 0.5, "VEL AMT": 0.85},
        k=[("TOUCH", "A felt, dark upright at 0, brighter hammers by the middle; the top is a hard, metallic strike with the strings ringing together.",
            "SHP.BRIGHT .45 0 1 L; SHP.EXCITE .4 0 1 L; SRC.TIMBRE .3 .3 1 L; SHP.STRUCT .3 .6 1 SL; SHP.POSITION .2 .5 1 SL"),
           ("PEDAL", "Dry and damped at 0; the strings ring longer with the knob and the top is an open sustain pedal.",
            "SHP.DAMPING .22 0 1 L; AMP.RELEASE .3 .1 1 S; FX 2.MIX .3 .3 1 L; SHP.SPREAD .5 .5 1 SL"),
           ("ROOM", "A dry upright at 0, a small hall by the middle, a cathedral wash by the top with the chorus feeding back.",
            "FX 2.MIX .45 0 1 L; FX 2.SIZE .4 0 1 L; FX 1.MIX .3 .3 1 L; FX 1.FEEDBACK .5 .65 1 SL; AMP.RELEASE .3 .5 1 S"),
           ("HAMMER", "In tune at 0; a per-note pitch scatter and a bit-crush near the top: a broken, out-of-tune piano.",
            "ROW @1 .05 .65 1 SL; SRC.BITS -.5 .85 1 T; SHP.FINE .2 .5 1 SL; SRC.DRIFT .4 .3 1 L")],
        lfo=LF(("SINE", 0.2), ("DRIFT", 0.2), ("TRI", 0.1)),
        lfo_tgt=[("SHP.POSITION", 0.03), ("PAN", 0.05), None, None, None, None], rows=[["RANDOM", "PITCH", 0.0]],
        macros=(0.25, 0.2, 0.25, 0.1), voices=4, level=0.5, move="subtle",
        summary="A felt piano: a soft pluck exciter into Rings' strings, a dark, damped upright with a long gentle decay, a touch of chorus and a hall."))

    a(N("TONEWHEEL", "KEYS", {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": {"MODEL": "HARM", "TIMBRE": 0.03, "COLOR": 0.5, "DRIFT": 0.04, "LEVEL": 1.0},
         "SHP": FL("LP", 0.6, 0.05, 0.1, 0.0, 0.8, 0.0),
         "FX1": CHO(0.45, "CHORUS", 0.45, 0.25, 0.9), "FX2": REV("HALL", 0.3, 0.1)},
        {"ATTACK": 0.1, "DECAY": 0.1, "SUSTAIN": 1.0, "RELEASE": 0.12, "VEL AMT": 0.1},
        k=[("DRAWBARS", "A single flute stop at 0, fuller with each drawbar to a bright, full registration; the top folds the timbre and rings.",
            "SRC.TIMBRE .12 0 1 L; SHP.CUTOFF .25 0 1 L; SRC.COLOR .3 .3 1 L; SHP.AUDIO FM .4 .7 1 SL; SHP.DRIVE .3 .6 1 SL"),
           ("LESLIE", "The rotor speeds up from slow chorale to tremolo, and the pan follows; the top is a spinning blur.",
            "FX 1.RATE .6 .3 1 SL; LFO.RATE 1 .5 .3 1 SL; ROW 13 .3 .5 1 SL; ROW 14 .3 .4 1 SL; FX 1.DEPTH .3 .4 1 SL"),
           ("HALL", "A little room at 0, a cathedral at the top with the rotor feeding back.",
            "FX 1.FEEDBACK .5 .65 1 SL; AMP.RELEASE .4 .4 1 S; FX 2.MIX .3 0 1 L; FX 2.SIZE .3 .3 1 L"),
           ("DIRT", "Clean at 0, a gentle overdrive in the middle; random pitch scatter and a bit-crush at the top.",
            "ROW @1 .04 .7 1 SL; SRC.BITS -.4 .88 1 T; SHP.DRIVE .3 .3 1 SL; SHP.AUDIO FM .2 .6 1 SL")],
        lfo=LF(("SINE", 0.35), ("DRIFT", 0.3), ("TRI", 0.1)),
        lfo_tgt=[("PAN", 0.12), ("AMP.LEVEL", 0.0), None, None, None, None], rows=[["RANDOM", "PITCH", 0.0]],
        macros=(0.3, 0.25, 0.2, 0.1), voices=6, level=0.4, move="medium",
        summary="A tonewheel organ: a stack of harmonics with a click-free attack and a steady sustain, a rotary-style chorus and a small hall."))

    a(S("ROTARY ORGAN", cat="KEYS", move="medium", level=0.4, rows=[["RANDOM", "PITCH", 0.0]], lfo_set={5: ("AMP.LEVEL", 0.0)},
        edit={"SRC": {"TIMBRE": 0.05, "COLOR": 0.1}, "SHP": {"CUTOFF": 0.45}}, drop=[(1, "SRC.TIMBRE"), (1, "SRC.COLOR")],
        summary="A rotary-speaker organ: an LFO swings the level, pan and cutoff and the chorus rate follows the knob.",
        k=[("REGISTER", "Mellow flute at 0, bright reedy by the middle; the top folds the timbre and rings.",
            "SRC.TIMBRE .6 0 1 L; SRC.COLOR .6 0 1 L; SHP.AUDIO FM .3 .75 1 SL; SRC.TIMBRE .3 .85 1 SL"),
           ("ROTOR", "The rotor speeds from a slow chorale to a fast spin; the top tilts into a flutter.",
            "LFO.RATE 1 .45 .3 1 SL; ROW 15 .3 .55 1 SL; LFO.RATE 3 .5 .4 1 SL; ROW 18 .5 .5 1 SL; FX 1.DEPTH .4 .5 1 L"),
           ("CABINET", "Room reverb opens; past 65% the rotor feeds back and the release lengthens.",
            "FX 1.FEEDBACK .5 .65 1 SL; AMP.RELEASE .4 .4 1 S; FX 2.SIZE .2 .5 1 L"),
           ("DRIVE", "Drive and resonance; a per-note pitch scatter and a bit-crush at the top.",
            "ROW @1 .04 .7 1 SL; SRC.BITS -.4 .88 1 T; SHP.AUDIO FM .25 .6 1 SL")]))

    a(S("ARP PLUCK", cat="KEYS", move="subtle", level=0.6, rows=[["RANDOM", "PITCH", 0.0]],
        summary="A short saw pluck for arpeggios, with a Peaks LFO and a ping-pong delay.",
        k=[("PLUCK", "Round and short at 0, open and bright by the middle; the top rings and bites with FM and timbre.",
            "SHP.AUDIO FM .3 .7 1 SL; SRC.TIMBRE .25 .8 1 SL"),
           ("MOTION", "The Peaks LFO speeds up and the pan swings; the top is a stuttering gate on the filter.",
            "LFO.RATE 1 .45 .35 1 SL; ROW 17 .3 .5 1 SL; MOD A.K2 .4 .5 1 SL; ROW 13 .3 .6 1 S"),
           ("ECHO", "The ping-pong delay and the plate open; past 65% the delay feeds back and its repeats darken.",
            "FX 1.FEEDBACK .45 .6 1 SL; FX 1.TONE -.4 .7 1 L; AMP.RELEASE .3 .5 1 S"),
           ("EDGE", "Resonance and decay at 0 gentle; a random pitch scatter and a bit-crush at the top.",
            "ROW @1 .05 .7 1 SL; SRC.BITS -.5 .88 1 T; SHP.DRIVE .4 .6 1 SL")]))
    return L
