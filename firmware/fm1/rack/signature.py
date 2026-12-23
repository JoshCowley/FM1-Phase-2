"""The signature presets (round 5, 22 Dec 2026): the 9 that were designed for Phase 2 in rounds 1 and 2 as a lab set, each built
around a modulation connection, now part of the factory bank (bank50.py puts them in place of near-duplicates, see SIGNATURE there).
HALO LEAD, which Josh picked as the bank's direction, has round 4's vibrato that waits (Tides AR, TIDE+): in round 2 it used TIDES,
which is -1 at the note, so its vibrato started at full depth and dipped."""
from bank50_lib import P, BR, WV, RG, FL, PK, TD, CHO, REV, DLY

WB = [0.0, 0.34, 0.67, 1.0]


def W(bank, x, y, **kw):
    return WV(WB[bank], round(x / 7, 3), round(y / 7, 3), **kw)


def lv(name, d):
    return d


def signature():
    L = []
    a = L.append
    # 1. AURORA: Tides' two outputs walk the additive wavetable in two directions; each note its own random morph; shimmer
    a(P("AURORA", "PAD", {"SRC": "WAVE", "SHP": "FILTER", "MODA": "TIDES", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": W(0, 2, 3, drift=0.08), "SHP": FL("LP", 0.56, 0.12, 0.05, 0.12, 0.65, 0.15, fa=0.6, fd=0.8, fs=0.7, fr=0.6),
         "MODA": TD("LOOP", 0.07, 0.6, 0.2, 0.4),
         "FX1": CHO(0.4, "CHORUS", 0.22, 0.45, 0.95), "FX2": REV("SHIMMER", 0.86, 0.32, 0.45, PRE=0.32, SHIMMER=0.22, **{"LO CUT": 0.45})},
        {"ATTACK": 0.42, "DECAY": 0.6, "SUSTAIN": 0.92, "RELEASE": 0.62, "VEL AMT": 0.35, "SPREAD": 0.8},
        "SRC.SCAN X .25 0 1 L; SRC.MORPH Y .2 0 1 L; SHP.CUTOFF .25 .1 1 L; FX 2.SHIMMER .3 .5 1 SL", "drift", move_arg="SRC.SCAN X",
        tone_lab="LIGHT", tone_txt="Pure, glassy partials at 0; brighter harmonics bloom through the middle; the top is a shimmering wall.",
        rows=[["A TIDES", "SRC.SCAN X", 0.28], ["A TIDE+", "SRC.MORPH Y", 0.16], ["RANDOM", "SRC.MORPH Y", 0.08]],
        voices=6, level=lv("AURORA", 0.509), kind="chords", macros=(0.3, 0.25, 0.3, 0.05),
        summary="Tides walks the additive bank in two directions at once, each note morphs its own way, wide chorus and shimmer."))

    # 2. RING FORGE: an FM strike excites Rings; velocity opens the string's brightness, the AD bark fades with the note
    a(P("RING FORGE", "KEYS", {"SRC": "BRAIDS", "SHP": "RINGS", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("FM", 0.32, 0.42, 0.03, AD_ATK=0.0, AD_DEC=0.22, AD_TIMB=0.4),
         "SHP": RG("STRING", 0.42, 0.62, 0.62, 0.22, 0.5, 1.0, 0.55),
         "FX1": DLY("1/8D", 0.32, 0.16, "PING", DUCK=0.45), "FX2": REV("PLATE", 0.55, 0.2, 0.4, PRE=0.22, **{"LO CUT": 0.42})},
        {"ATTACK": 0.0, "DECAY": 0.75, "SUSTAIN": 0.25, "RELEASE": 0.45, "VEL AMT": 0.65, "SPREAD": 0.6},
        "SHP.BRIGHT .3 0 1 L; SRC.TIMBRE .3 0 1 L; SHP.STRUCT .25 .2 1 L; SHP.DAMPING -.2 .4 1 SL", "trem", move_arg="SHP.BRIGHT",
        tone_lab="METAL", tone_txt="A warm wooden string at 0; the FM strike and the string turn to bright steel; the top rings like a bell.",
        rows=[["VELO", "SHP.BRIGHT", 0.22], ["VELO", "SRC.TIMBRE", 0.15], ["RANDOM", "SHP.POSITION", 0.06]],
        voices=4, level=lv("RING FORGE", 0.633), kind="pluck", rel=0.45, macros=(0.3, 0.15, 0.3, 0.05),
        summary="Braids FM strikes a Rings string: velocity hits harder and brighter, a ducked dotted delay, a plate."))

    # 3. GRID PULSE: Grids' topographic pattern plays the filter and the wave scan in tempo: a pad that grooves on its own
    a(P("GRID PULSE", "FX", {"SRC": "WAVE", "SHP": "FILTER", "MODA": "GRIDS", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": W(1, 4, 2, drift=0.05), "SHP": FL("LP", 0.36, 0.32, 0.18, 0.0, 0.55, 0.15),
         "MODA": {"X": 0.32, "Y": 0.62, "FILL": 0.58, "OUT": "HH", "CHAOS": 0.08, "DECAY": 0.2},
         "FX1": DLY("1/8", 0.3, 0.2, "PING", DUCK=0.3, WIDTH=1.0), "FX2": REV("HALL", 0.72, 0.22, 0.5, PRE=0.2, **{"LO CUT": 0.45})},
        {"ATTACK": 0.05, "DECAY": 0.6, "SUSTAIN": 0.9, "RELEASE": 0.5, "VEL AMT": 0.4, "SPREAD": 0.7},
        "SHP.CUTOFF .25 0 1 L; SRC.SCAN X .25 0 1 L; SHP.RESO .2 .3 1 L; SHP.DRIVE .3 .6 1 SL", "wah", move_arg="SHP.CUTOFF",
        tone_lab="OPEN", tone_txt="A dark, ticking pulse at 0; the filter and the wave open up through the middle; the top is a bright, biting groove.",
        rows=[["A GRID", "SHP.CUTOFF", 0.3], ["A ACCENT", "SRC.SCAN X", 0.22], ["VELO", "SHP.CUTOFF", 0.12]],
        voices=6, level=lv("GRID PULSE", 0.42), kind="chords", macros=(0.3, 0.1, 0.3, 0.05),
        summary="Grids' drum map, turned into modulation: its pattern plays the filter and the wave in tempo, so held chords groove by themselves."))

    # 4. SUBTERRA: a sub bass with a second oscillator an octave down, a ladder-like 24 dB filter with its own envelope, mono, glide
    a(P("SUBTERRA", "BASS", {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": BR("//-_", 0.4, 0.3, 0.02), "SHP": FL("LP24", 0.3, 0.28, 0.35, 0.42, 0.45, 0.25, "OWN", 0.0, 0.28, 0.25, 0.2),
         "FX1": CHO(0.1, "CHORUS", 0.2, 0.3, 0.6), "FX2": REV("PLATE", 0.3, 0.05, 0.6, **{"LO CUT": 0.7})},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.85, "RELEASE": 0.18, "VEL AMT": 0.5, "MODE": "LEGATO", "GLIDE": 0.06, "SPREAD": 0.0},
        "SHP.CUTOFF .3 0 1 L; SHP.ENV AMT .2 0 1 L; SHP.RESO .2 .3 1 L; SHP.DRIVE .35 .5 1 SL", "wah", move_arg="SHP.CUTOFF",
        tone_lab="GROWL", tone_txt="A round, deep sub at 0; the filter's bite and envelope grow through the middle; the top snarls.",
        rows=[["VELO", "SHP.ENV AMT", 0.18]], voices=1, level=lv("SUBTERRA", 0.59), kind="bass", macros=(0.3, 0.0, 0.1, 0.1),
        osc={"WAVE": 3, "OCTAVE": -1, "OSC LVL": 0.4, "MAIN LVL": 0.9}, rel=0.2,
        summary="A mono sub: a saw-square with a square an octave below, a 24 dB filter with its own snappy envelope, velocity to bite, glide."))

    # 5. VOX MACHINA: Braids' vowel model; Tides morphs the vowel slowly, a delayed vibrato, ducked delay and a hall
    a(P("VOX MACHINA", "LEAD", {"SRC": "BRAIDS", "SHP": "FILTER", "MODA": "TIDES", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("VOWL", 0.38, 0.5, 0.03), "SHP": FL("LP", 0.62, 0.1, 0.12, 0.0, 0.6, 0.15),
         "MODA": TD("LOOP", 0.12, 0.5, 0.0, 0.6),
         "FX1": DLY("1/4D", 0.36, 0.2, "PING", DUCK=0.55), "FX2": REV("HALL", 0.75, 0.2, 0.45, PRE=0.3, **{"LO CUT": 0.5})},
        {"ATTACK": 0.04, "DECAY": 0.4, "SUSTAIN": 0.9, "RELEASE": 0.3, "VEL AMT": 0.4, "MODE": "LEGATO", "GLIDE": 0.1},
        "SRC.TIMBRE .3 0 1 L; SRC.COLOR .25 0 1 L; SHP.CUTOFF .2 .2 1 L; SHP.DRIVE .3 .55 1 SL", "vib", move_arg="SRC.COLOR",
        tone_lab="VOWEL", tone_txt="A soft 'oo' at 0; the mouth opens to 'ah' and 'ee' through the middle; the top is a bright, nasal cry.",
        rows=[["A TIDES", "SRC.COLOR", 0.22], ["VELO", "SRC.TIMBRE", 0.12]], voices=1, level=lv("VOX MACHINA", 0.608), kind="lead",
        macros=(0.3, 0.3, 0.3, 0.05),
        summary="A singing lead: Braids' vowel model with Tides slowly shaping the mouth, a vibrato that fades in, a ducked delay and a hall."))

    # 6. TIDEPOOL: the vocal wave bank under two moving sources: Tides scans, Peaks pans and nudges, each note its own drift
    a(P("TIDEPOOL", "KEYS", {"SRC": "WAVE", "SHP": "FILTER", "MODA": "TIDES", "MODB": "PEAKS", "FX1": "CHORUS", "FX2": "DELAY"},
        {"SRC": W(2, 5, 4, drift=0.06), "SHP": FL("LP", 0.48, 0.18, 0.08, 0.25, 0.6, 0.3, fd=0.5, fs=0.4),
         "MODA": TD("LOOP", 0.15, 0.3, 0.4, 0.5), "MODB": PK(0.22, 0.4, "LFO"),
         "FX1": CHO(0.35, "CHORUS", 0.3, 0.45, 0.9), "FX2": DLY("1/4D", 0.38, 0.2, "PING", DUCK=0.4)},
        {"ATTACK": 0.01, "DECAY": 0.8, "SUSTAIN": 0.45, "RELEASE": 0.5, "VEL AMT": 0.6, "SPREAD": 0.65},
        "SRC.SCAN X .3 0 1 L; SHP.CUTOFF .25 0 1 L; SRC.MORPH Y .2 .3 1 L; SHP.RESO .15 .5 1 SL", "trem", move_arg="SRC.SCAN X",
        tone_lab="SHIMMER", tone_txt="Hollow, breathy keys at 0; the vocal waves brighten and sing through the middle; the top glitters.",
        rows=[["A TIDES", "SRC.SCAN X", 0.3], ["A TIDE+", "SRC.MORPH Y", 0.2], ["B PEAKS", "PAN", 0.35], ["RANDOM", "SRC.SCAN X", 0.06]],
        voices=6, level=lv("TIDEPOOL", 0.568), kind="arp", macros=(0.3, 0.2, 0.3, 0.05),
        summary="Breathy vocal-wave keys that never sit still: Tides scans and morphs, Peaks swings the pan, chorus and a ducked delay."))
    # 7. NEON REESE: three detuned saws; Peaks swings the detune so the reese beats and turns, Tides breathes the 24 dB filter
    a(P("NEON REESE", "BASS", {"SRC": "BRAIDS", "SHP": "FILTER", "MODA": "PEAKS", "MODB": "TIDES", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": BR("//x3", 0.455, 0.552, 0.02), "SHP": FL("LP24", 0.34, 0.22, 0.5, 0.2, 0.45, 0.2, "OWN", 0.0, 0.35, 0.4, 0.2),
         "MODA": PK(0.12, 0.4, "LFO"), "MODB": TD("LOOP", 0.08, 0.5, 0.0, 0.6, "LO"),
         "FX1": CHO(0.15, "CHORUS", 0.15, 0.3, 0.5), "FX2": REV("PLATE", 0.3, 0.06, 0.6, **{"LO CUT": 0.75})},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.9, "RELEASE": 0.2, "VEL AMT": 0.45, "MODE": "LEGATO", "GLIDE": 0.08, "SPREAD": 0.0},
        "SHP.CUTOFF .3 0 1 L; SHP.DRIVE .25 .3 1 L; SHP.RESO .2 .5 1 SL; SHP.ENV AMT .15 .3 1 L", "wah", move_arg="SHP.CUTOFF",
        tone_lab="REESE", tone_txt="A dark, beating sub at 0; the filter opens through the middle; the top tears.",
        rows=[["A PEAKS", "SHP.RESO", 0.1], ["B TIDES", "SHP.CUTOFF", 0.12], ["VELO", "SHP.ENV AMT", 0.15]],
        voices=1, level=lv("NEON REESE", 0.53), kind="bass", macros=(0.3, 0.2, 0.15, 0.1),
        summary="A drum-and-bass reese: three saws, one 19 cents flat and one 19 cents sharp of the note so they beat in tune, Peaks on the resonance, a breathing 24 dB filter, mono and gliding."))

    # 8. GLASS ARP: the additive wave struck by velocity (harder notes scan further), random morph per note, a dotted ping delay
    a(P("GLASS ARP", "KEYS", {"SRC": "WAVE", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": W(0, 3, 1, drift=0.03), "SHP": FL("LP", 0.32, 0.18, 0.05, 0.32, 0.6, 0.35, "OWN", 0.0, 0.3, 0.15, 0.3),
         "FX1": DLY("1/8D", 0.38, 0.22, "PING", DUCK=0.5, WIDTH=1.0), "FX2": REV("HALL", 0.7, 0.2, 0.45, PRE=0.25, **{"LO CUT": 0.45})},
        {"ATTACK": 0.0, "DECAY": 0.6, "SUSTAIN": 0.15, "RELEASE": 0.45, "VEL AMT": 0.6, "SPREAD": 0.7},
        "SHP.CUTOFF .3 0 1 L; SRC.SCAN X .25 0 1 L; FX 1.FEEDBACK .3 .2 1 L; SHP.RESO .2 .5 1 SL", "trem", move_arg="SRC.SCAN X",
        tone_lab="GLASS", tone_txt="A soft, round blip at 0; glassy partials ring out through the middle; the top is a bright, echoing chime.",
        rows=[["VELO", "SRC.SCAN X", 0.25], ["RANDOM", "SRC.MORPH Y", 0.12], ["KEY TRK", "SHP.CUTOFF", 0.1]],
        voices=6, level=lv("GLASS ARP", 0.74), kind="arp", macros=(0.3, 0.2, 0.3, 0.05),
        summary="An arp pluck from the additive bank: velocity scans it brighter, each note morphs its own way, a ducked dotted delay."))

    # 9. HALO LEAD: a gliding mono lead; Tides, struck by each note, fades a vibrato in after the attack (the vibrato waits; TIDE+ is 0 at the note)
    a(P("HALO LEAD", "LEAD", {"SRC": "BRAIDS", "SHP": "FILTER", "MODA": "TIDES", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("CSAW", 0.475, 0.35, 0.03), "SHP": FL("LP", 0.02, 0.25, 0.25, 0.25, 0.6, 0.3, "OWN", 0.0, 0.3, 0.6, 0.3),
         "MODA": TD("AR", 0.0, 0.5, 0.6, 0.5, "MID"),   # (round 5: AR, rising while the key is held, as round 4's LEAD rule)
         "FX1": DLY("1/4", 0.35, 0.2, "PING", DUCK=0.55, WIDTH=0.8), "FX2": REV("HALL", 0.75, 0.2, 0.45, PRE=0.3, **{"LO CUT": 0.45})},
        {"ATTACK": 0.02, "DECAY": 0.5, "SUSTAIN": 0.85, "RELEASE": 0.35, "VEL AMT": 0.4, "MODE": "LEGATO", "GLIDE": 0.12, "SPREAD": 0.0},
        "SHP.CUTOFF .6 0 .35 L; SHP.RESO .35 .3 1 L; FX 1.MIX .2 .2 1 L; SHP.DRIVE .3 .5 1 SL", "vib", move_arg="SHP.CUTOFF",   # (round 6: K1 measured darker as it turned: its filter was already open at 0.5 and the saw's TIMBRE darkened it. Now the filter opens from dark at 0 to where it sat by the rest position, and above rest the resonance rises, which brightens it; the saw's TIMBRE stays where it sat at rest)
        tone_lab="HALO", tone_txt="A soft, flute-like line at 0; the saw's edge and the filter open through the middle; the top cuts through anything.",
        rows=[["LFO 2", "PITCH", 0.012, "A TIDE+"], ["VELO", "SHP.CUTOFF", 0.12]],
        lfo={"RATE 1": 0.25, "SHAPE 3": "SINE", "RATE 3": 0.3, "SHAPE 2": "SINE", "RATE 2": 0.75, "SYNC 2": "FREE"},          # (LFO 2 free at about 5.5 Hz: 0.03 x 2^(10 x 0.75))
        voices=1, level=lv("HALO LEAD", 0.47), kind="lead", macros=(0.3, 0.2, 0.2, 0.05),
        summary="A singing mono lead: the vibrato waits, faded in by Tides after each attack, a ducked quarter-note echo and a hall."))
    return L
