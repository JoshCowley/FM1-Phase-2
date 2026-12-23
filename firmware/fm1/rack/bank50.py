# SPDX-License-Identifier: GPL-3.0
# FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
"""FM1 Phase 2: the factory bank of 50 (plus INIT at 0), 13 Dec 2026. It replaces the bank of 45 (bank45_r1-3.py and bank45_wave.py, in the
repo's history). Every sound is new, with its own name (none is shared with ModFM1's bank or with the 45), and each is built on what this
firmware's engines do best:
  WAVE, the wavetable source (four banks of 8 x 8 waves: bank 0 additive single harmonics and a saw series, bank 1 a soft-to-bright sweep,
  bank 2 hollow and vocal shapes with near-sine tines at the bottom, bank 3 the shuffle) with its own AD on the scan;
  Braids' 33 shapes (the triple oscillators //x3, -_x3, /\\x3 and SIx3, FM and wavetable FM, the vowel and formant models, the swept
  filter models, HARM, CLOU, QPSK, WMAP) with its AD on timbre and colour; Rings (STRING, FM VOICE and STR+VERB) after a source;
  the filter, always in the chain unless Rings takes the shaper slot; the OSC, a second oscillator per voice (a sub, or noise for breath);
  Tides, Peaks and the three LFOs.
The split: keys 8, plucks 8, bells and mallets 7 (all KEYS), basses 8, pads 9, leads 5, textures 5 (FX). The 2.49 tuning (1 Dec, from Josh's
listening on the device: darker, less harsh, less boxy, the knobs opening from clean) shapes every one; MELLOW TINE and UPRIGHT start from
the tuned TINE EP and SOFT PIANO. Knob grammar: bank50_lib.py."""
import bank50_lib
from bank50_lib import P, BR, WV, RG, FL, PK, TD, CHO, REV, DLY

FX_EP = {"FX1": "CHORUS", "FX2": "REVERB"}
WB = [0.0, 0.34, 0.67, 1.0]
LIVEN = True
KNOBFIT_ON = True     # (round 6: presets_knobfit.json, the knob fit; False gives round 5's knobs)
SIGNATURE_ON = True   # (round 5: the signature presets in place of near-duplicates; False gives round 4's bank)   # (round 4: the rules after bank(); False gives the bank as it was, for comparing)


def W(bank, x, y, **kw):
    """WAVE by bank (0-3) and the wave's place on the 8 x 8 grid (x, y: 0-7)"""
    return WV(WB[bank], round(x / 7, 3), round(y / 7, 3), **kw)


# (13 Dec 2026) after measuring every knob (bank45_report): depths raised where a knob was too faint, starts moved later where a knob
# did its work in the lower half, and K2 eased where the full tremolo made a corner too uneven
FIXES = {
    "PUNCH REED": {"x": (1, .8, 1, 1)}, "SPINET": {"late": (0, 0, .3, 0)}, "TRANSISTOR": {"x": (1, 1, 1, 1.8)},
    "SPANISH": {"late": (0, 0, .3, .35)}, "CANDY PLUCK": {"x": (1, 1.7, 1, 1.7)}, "POWER STAB": {"late": (0, .3, 0, 0)},
    "PRISM PLUCK": {"x": (1, 1, 1, 1.7)}, "PING PLUCK": {"x": (1, 2.3, 1, 1.7), "late": (0, .3, 0, 0)},
    "CHURCH BELL": {"x": (1, 2, 1.6, 1), "late": (0, 0, .25, 0)}, "TEMPLE GONG": {"x": (1, 2, 1, 1)}, "CALYPSO": {"x": (1, 1.6, 1, 1)},
    "ROUND SUB": {"x": (1, 2.2, 1, 1)}, "FM PUNCH": {"x": (1, 1.6, 1, 1)}, "GRIND": {"x": (1, 2.2, 1, 1)},
    "BRASS SWELL": {"late": (.35, 0, 0, 0)}, "SPECTRAL": {"x": (1, 1, 1, 2.2)}, "VINTAGE MONO": {"x": (1, 1, 1, 2.2)},
    "PAN PIPES": {"x": (1, 1, 1, 1.7), "late": (0, .3, 0, 0)}, "WILDFIRE": {"x": (1, 2.2, 1, 1)}, "NEBULA": {"x": (1, 2.6, 1, 1)},
    "SANDSTORM": {"late": (0, 0, 0, .4)}, "MODEM": {"x": (1, 2.5, 1, 1)},
}

def bank(pool=None):
    bank50_lib.FIX.clear()
    bank50_lib.FIX.update(FIXES)
    L = []
    a = L.append
    K = "KEYS"

    # ===================================================================================================== KEYS
    a(P("MELLOW TINE", K, {"SRC": "BRAIDS", "SHP": "FILTER", **FX_EP},
        {"SRC": BR("FM", 0.14, 0.44, 0.04, AD_ATK=0.0, AD_DEC=0.25, AD_TIMB=0.25),   # (round 11: COLOR 0.5 played a tritone FM ratio, its loudest partial 1.3 octaves under the note; 0.44 measures most harmonic)
         "SHP": FL("LP", 0.34, 0.05, 0.05, 0.0, 0.6, 0.3), "FX1": CHO(0.3, "CHORUS", 0.22, 0.4, 0.85), "FX2": REV("PLATE", 0.4, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.65, "SUSTAIN": 0.15, "RELEASE": 0.35, "VEL AMT": 0.7},
        "SRC.TIMBRE .35 0 1 L; SRC.AD>TIMB .3 .2 1 L; SHP.CUTOFF .3 0 1 L; SHP.AUDIO FM .45 .7 1 SL", "trem", move_arg="SHP.CUTOFF",
        tone_lab="BARK", tone_txt="A soft, round tine at 0, a harder bark by the middle; the top growls through the filter.",
        rows=[["VELO", "SRC.TIMBRE", 0.12]], voices=6, level=0.55, kind="arp", macros=(0.3, 0.2, 0.15, 0.1),
        summary="A warm tine electric piano: Braids FM with a short bark on its own envelope, a dark low-pass, tremolo and pan on K2, chorus and plate."))

    a(P("PUNCH REED", K, {"SRC": "BRAIDS", "SHP": "FILTER", **FX_EP},
        {"SRC": BR("//-_", 0.55, 0.35, 0.03), "SHP": FL("LP", 0.28, 0.1, 0.3, 0.3, 0.6, 0.4, "OWN", 0.0, 0.3, 0.35, 0.3),
         "FX1": CHO(0.15, "CHORUS", 0.25, 0.3, 0.8), "FX2": REV("PLATE", 0.35, 0.1)},
        {"ATTACK": 0.0, "DECAY": 0.6, "SUSTAIN": 0.6, "RELEASE": 0.3, "VEL AMT": 0.8},
        "SHP.ENV AMT .3 0 1 L; SHP.CUTOFF .25 0 1 L; SHP.DRIVE .35 .2 1 L; SRC.TIMBRE -.25 .4 1 L", "trem", move_arg="SHP.CUTOFF",
        tone_lab="BARK", tone_txt="A hollow, soft reed at 0; the filter snaps open on each note by the middle, and the top is a driven, square bark.",
        rows=[["VELO", "SHP.ENV AMT", 0.2]], voices=6, level=0.5, kind="arp",
        summary="A reed piano from a saw-square morph through a driven low-pass whose envelope gives each key a bark, harder with velocity."))

    a(P("UPRIGHT", K, {"SRC": "BRAIDS", "SHP": "RINGS", **FX_EP},
        {"SRC": BR("//x3", 0.22, 0.5, 0.03), "SHP": RG("STRING", 0.28, 0.48, 0.72, 0.3, 0.4, 1.0, 0.2),
         "FX1": CHO(0.1, "CHORUS", 0.15, 0.25, 0.8), "FX2": REV("HALL", 0.5, 0.16)},
        {"ATTACK": 0.0, "DECAY": 0.72, "SUSTAIN": 0.0, "RELEASE": 0.5, "VEL AMT": 0.85},
        "SHP.BRIGHT .4 0 1 L; SHP.EXCITE .35 0 1 L; SHP.STRUCT .25 .4 1 SL; SHP.POSITION .2 .5 1 SL", "drift", move_arg="SHP.POSITION",
        move_lab="BOARD", move_txt="Still at 0; the soundboard resonance moves and spreads, and the top wavers like an untuned upright.",
        tone_lab="HAMMER", tone_txt="Felt hammers at 0, brighter and harder by the middle; the top is a hard, ringing strike.",
        rows=[["VELO", "SHP.BRIGHT", 0.15]], voices=4, level=0.5, kind="arp", rel=0.4, macros=(0.3, 0.2, 0.25, 0.1),
        summary="An upright piano: three detuned saws excite Rings' strings, a soundboard on K2, a hall."))

    a(P("PULSE CLAV", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "CHORUS", "FX2": "DELAY"},
        {"SRC": BR("/\\-_", 0.8, 0.4, 0.02), "SHP": FL("BP", 0.3, 0.35, 0.15, 0.4, 0.5, 0.3, "OWN", 0.0, 0.22, 0.15, 0.2),
         "FX1": CHO(0.1, "CHORUS", 0.4, 0.3, 0.7), "FX2": DLY("1/8", 0.2, 0.08, "MONO")},
        {"ATTACK": 0.0, "DECAY": 0.45, "SUSTAIN": 0.6, "RELEASE": 0.12, "VEL AMT": 0.8},
        "SHP.ENV AMT .35 0 1 L; SRC.TIMBRE .15 0 1 L; SHP.RESO .25 .3 1 L; SHP.CUTOFF .2 .5 1 L", "wah",
        tone_lab="FUNK", tone_txt="A woody, thin pulse at 0; each note quacks wider by the middle and the top is a hard, resonant snap.",
        rows=[["VELO", "SHP.CUTOFF", 0.2]], voices=6, level=0.5, kind="pluck",
        summary="A clavinet from a narrow pulse through an enveloped band-pass, a light chorus and a slap delay; velocity opens the quack."))

    a(P("SPINET", K, {"SRC": "BRAIDS", "SHP": "RINGS", **FX_EP},
        {"SRC": BR("//x3", 0.75, 0.5, 0.02), "SHP": RG("STRING", 0.35, 0.6, 0.6, 0.08, 0.45, 1.0, 0.3),
         "FX1": CHO(0.08, "CHORUS", 0.2, 0.2, 0.9), "FX2": REV("HALL", 0.45, 0.15)},
        {"ATTACK": 0.0, "DECAY": 0.6, "SUSTAIN": 0.0, "RELEASE": 0.4, "VEL AMT": 0.4},
        "SHP.BRIGHT .3 0 1 L; SHP.EXCITE .25 0 1 L; SHP.POSITION .15 .3 1 L; SHP.STRUCT .2 .5 1 L", "drift", move_arg="SHP.POSITION",
        move_lab="BUFF", move_txt="Still at 0; the quills soften and the stereo widens, and the top wavers like a second, detuned register.",
        tone_lab="QUILL", tone_txt="A muted, lute-like pluck at 0, the full quill bite by the middle; the top is a bright jangle.",
        voices=4, level=0.5, kind="pluck", rel=0.4,
        summary="A harpsichord: saws an octave apart pluck Rings' strings right at the bridge, so every note has a quill's snap, and a hall."))

    a(P("GOSPEL", K, {"SRC": "BRAIDS", "SHP": "FILTER", **FX_EP},
        {"SRC": BR("HARM", 0.08, 0.45, 0.04, AD_ATK=0.0, AD_DEC=0.12, AD_TIMB=0.2), "SHP": FL("LP", 0.55, 0.05, 0.15, 0.0, 0.8, 0.0),
         "FX1": CHO(0.4, "CHORUS", 0.25, 0.45, 0.9), "FX2": REV("HALL", 0.3, 0.1)},
        {"ATTACK": 0.02, "DECAY": 0.1, "SUSTAIN": 1.0, "RELEASE": 0.12, "VEL AMT": 0.1},
        "SRC.TIMBRE .12 0 1 L; SRC.AD>TIMB .25 0 1 L; SHP.CUTOFF .25 .2 1 L; SHP.DRIVE .3 .5 1 SL", "rotor",
        tone_lab="CLICK", tone_txt="Soft drawbars at 0; the percussion click and more harmonics come in by the middle; the top is a full, driven organ.",
        voices=6, level=0.4, kind="organ",
        summary="A gospel organ: Braids' additive harmonics with a percussive second harmonic on each key from its envelope, the chorus as a rotor."))

    a(P("PIPEWORK", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": BR("/\\x3", 0.75, 0.257, 0.03), "SHP": FL("LP", 0.45, 0.0, 0.0, 0.0, 0.7, 0.0),   # (round 11: with knob 1 at rest the fifth below is a pure fifth; it sat 58 cents flat)
         "FX1": CHO(0.05, "CHORUS", 0.1, 0.15, 0.9), "FX2": REV("HALL", 0.9, 0.3, 0.6)},
        {"ATTACK": 0.08, "DECAY": 0.3, "SUSTAIN": 1.0, "RELEASE": 0.6, "VEL AMT": 0.0},
        "SHP.CUTOFF .3 0 1 L; SRC.COLOR .25 0 1 L; SRC.TIMBRE .15 .4 1 L; SHP.DRIVE .25 .6 1 SL", "drift", move_arg="SHP.CUTOFF",
        move_lab="AIR", move_txt="Still at 0; the ranks breathe and beat against the hall, and the top sways like air in a loft.",
        tone_lab="STOPS", tone_txt="Soft flue pipes at 0; brighter ranks join by the middle, and the top is a reedy, blaring tutti.",
        voices=6, level=0.4, kind="organ", rel=0.5,
        summary="A pipe organ: three triangles at the octave and below, a speaking attack, a long cathedral hall."))

    a(P("TRANSISTOR", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": BR("-_x3", 0.75, 0.5, 0.03), "SHP": FL("LP", 0.4, 0.1, 0.1, 0.0, 0.7, 0.0),
         "FX1": CHO(0.3, "VIBRATO", 0.35, 0.25, 0.0), "FX2": REV("PLATE", 0.35, 0.1)},   # (round 2: WIDTH 0.8 -> 0: a combo organ's vibrato is one sound; its two sides swinging apart left the left and right unrelated, hollow in mono)
        {"ATTACK": 0.01, "DECAY": 0.2, "SUSTAIN": 1.0, "RELEASE": 0.1, "VEL AMT": 0.0},
        "SHP.CUTOFF .35 0 1 L; SRC.COLOR .2 0 1 L; SHP.RESO .2 .4 1 L; SHP.DRIVE .3 .5 1 SL", "rotor",
        tone_lab="TAB", tone_txt="A soft, hollow tone at 0; brighter tabs come on by the middle and the top is a buzzing, fuzzy combo organ.",
        voices=6, level=0.4, kind="organ",
        summary="A sixties combo organ: three squares an octave apart, the chorus in vibrato mode as the organ's own, a plate."))

    # ===================================================================================================== PLUCKS
    a(P("SPANISH", K, {"SRC": "BRAIDS", "SHP": "RINGS", **FX_EP},
        {"SRC": BR("/\\-_", 0.1, 0.3, 0.03), "SHP": RG("STRING", 0.22, 0.38, 0.62, 0.22, 0.45, 1.0, 0.2),
         "FX1": CHO(0.08, "CHORUS", 0.2, 0.2, 0.8), "FX2": REV("HALL", 0.45, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.75, "SUSTAIN": 0.0, "RELEASE": 0.4, "VEL AMT": 0.7},
        "SHP.BRIGHT .35 0 1 L; SHP.EXCITE .3 0 1 L; SHP.POSITION -.12 .3 1 L; SHP.STRUCT .2 .5 1 L", "drift", move_arg="SHP.POSITION",
        move_lab="BODY", move_txt="Still at 0; the body resonance moves and the image widens; the top wavers like a loose string.",
        tone_lab="FINGER", tone_txt="A soft thumb on nylon at 0, a brighter fingernail by the middle; the top is metallic.",
        rows=[["VELO", "SHP.EXCITE", 0.15]], voices=4, level=0.55, kind="pluck", rel=0.4,
        summary="A nylon-string guitar: a soft triangle plucks Rings' string, dark and warm, a small hall."))

    a(P("STEEL STRING", K, {"SRC": "BRAIDS", "SHP": "RINGS", **FX_EP},
        {"SRC": BR("//-_", 0.4, 0.5, 0.03), "SHP": RG("STRING", 0.3, 0.58, 0.55, 0.15, 0.5, 1.0, 0.4),
         "FX1": CHO(0.2, "CHORUS", 0.3, 0.3, 1.0), "FX2": REV("PLATE", 0.4, 0.1)},
        {"ATTACK": 0.0, "DECAY": 0.7, "SUSTAIN": 0.0, "RELEASE": 0.45, "VEL AMT": 0.7},
        "SHP.BRIGHT .35 0 1 L; SHP.EXCITE .3 0 1 L; SHP.POSITION -.1 .2 1 L; SHP.STRUCT .25 .5 1 L", "drift", move_arg="SHP.POSITION",
        move_lab="SHIMMER", move_txt="Still at 0; the strings beat and the chorus widens; the top is a seasick, out-of-phase jangle.",
        tone_lab="PICK", tone_txt="A soft pick on steel at 0, ringing and bright by the middle; the top is close to the bridge and clanging.",
        rows=[["VELO", "SHP.EXCITE", 0.2]], voices=4, level=0.55, kind="pluck", rel=0.4,
        summary="A steel-string acoustic guitar: a saw-square pluck into Rings' strings near the bridge, a wide spread, a chorus and a plate."))

    a(P("CELTIC HARP", K, {"SRC": "WAVE", "SHP": "RINGS", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": W(2, 4, 7, AD_ATK=0.0, AD_DEC=0.12, AD_VCA=True), "SHP": RG("STRING", 0.18, 0.4, 0.82, 0.25, 0.5, 1.0, 0.3),
         "FX1": DLY("1/4", 0.25, 0.08, "PING"), "FX2": REV("HALL", 0.7, 0.2)},
        {"ATTACK": 0.0, "DECAY": 0.85, "SUSTAIN": 0.0, "RELEASE": 0.6, "VEL AMT": 0.6},
        "SHP.BRIGHT .3 0 1 L; SHP.EXCITE .25 0 1 L; SHP.DAMPING .12 .3 1 L; SHP.STRUCT .2 .5 1 L", "drift", move_arg="SHP.POSITION",
        move_lab="RING", move_txt="Still at 0; the strings ring and drift across the stereo field; the top wavers like a harp out of tune.",
        tone_lab="TOUCH", tone_txt="A soft, round harp string at 0, brighter and longer by the middle; the top is glassy.",
        voices=4, level=0.55, kind="pluck", rel=0.5,
        summary="A Celtic harp: a short, near-sine wave from the wavetable plucks Rings' strings with little damping, a delay and a big hall."))

    a(P("RAGA STRING", K, {"SRC": "BRAIDS", "SHP": "RINGS", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": BR("SYN-", 0.3, 0.5, 0.03), "SHP": RG("STRING", 0.62, 0.55, 0.7, 0.12, 0.5, 1.0, 0.45),
         "FX1": CHO(0.1, "FLANGER", 0.15, 0.3, 0.8), "FX2": REV("HALL", 0.6, 0.18)},
        {"ATTACK": 0.0, "DECAY": 0.8, "SUSTAIN": 0.0, "RELEASE": 0.5, "VEL AMT": 0.6},
        "SHP.BRIGHT .3 0 1 L; SHP.STRUCT .2 0 1 L; SHP.POSITION -.08 .3 1 L; SRC.TIMBRE .25 .5 1 L", "vib", move_arg="SHP.POSITION",
        tone_lab="JAWARI", tone_txt="A soft, round twang at 0; the buzzing bridge comes forward by the middle and the top is a nasal, bright sitar.",
        voices=4, level=0.5, kind="pluck", rel=0.45,
        summary="A sitar-like string: Rings' strings tuned inharmonic (high structure) and plucked by a synced square, a slow flanger, a hall."))

    a(P("CANDY PLUCK", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("CSAW", 0.3, 0.3, 0.03), "SHP": FL("LP24", 0.18, 0.25, 0.1, 0.5, 0.6, 0.3, "OWN", 0.0, 0.2, 0.0, 0.2),
         "FX1": DLY("1/8D", 0.35, 0.15, "PING"), "FX2": REV("PLATE", 0.4, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.0, "RELEASE": 0.3, "VEL AMT": 0.6},
        "SHP.ENV AMT .3 0 1 L; SHP.F DEC .25 0 1 L; SHP.RESO .25 .3 1 L; SRC.TIMBRE .2 .5 1 L", "trem", move_arg="SHP.CUTOFF",
        tone_lab="SNAP", tone_txt="A short, soft blip at 0; the filter snaps open wider and rings longer by the middle; the top is a resonant zap.",
        rows=[["VELO", "SHP.ENV AMT", 0.15]], voices=6, level=0.5, kind="pluck",
        summary="A synth pluck: a soft saw through a four-pole low-pass with a short, snappy envelope, a ping-pong delay for arpeggios."))

    a(P("POWER STAB", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("//x3", 0.656, 0.75, 0.03), "SHP": FL("LP", 0.25, 0.15, 0.2, 0.45, 0.5, 0.35, "OWN", 0.0, 0.3, 0.2, 0.25),
         "FX1": DLY("1/4D", 0.3, 0.1, "PING"), "FX2": REV("HALL", 0.5, 0.15)},
        {"ATTACK": 0.0, "DECAY": 0.6, "SUSTAIN": 0.3, "RELEASE": 0.3, "VEL AMT": 0.6},
        "SHP.ENV AMT .3 0 1 L; SHP.CUTOFF .25 0 1 L; SHP.DRIVE .3 .3 1 L; SHP.RESO .2 .5 1 L", "trem", move_arg="SHP.CUTOFF",
        tone_lab="PUNCH", tone_txt="A soft, round chord at 0, punchier and brighter by the middle; the top is a driven rave stab.",
        voices=4, level=0.45, kind="pluck",
        summary="One key, a power chord: three saws at the root, fifth and octave, a filter envelope that punches each stab, a delay."))

    a(P("PRISM PLUCK", K, {"SRC": "WAVE", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": W(1, 2, 3, AD_ATK=0.0, AD_DEC=0.25, AD_X=0.35), "SHP": FL("LP", 0.52, 0.1, 0.05, 0.25, 0.6, 0.2, "OWN", 0.0, 0.3, 0.1, 0.25),
         "FX1": DLY("1/8D", 0.3, 0.12, "PING"), "FX2": REV("HALL", 0.45, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.65, "SUSTAIN": 0.1, "RELEASE": 0.3, "VEL AMT": 0.6},
        "SRC.AD>X .3 0 1 L; SRC.SCAN X .3 0 1 L; SHP.CUTOFF .25 .2 1 L; SRC.MORPH Y .2 .5 1 L", "trem", move_arg="SRC.SCAN X",
        tone_lab="SCAN", tone_txt="A soft pluck at 0; each note sweeps further across the wavetable by the middle, and the top flashes through bright waves.",
        rows=[["VELO", "SRC.AD>X", 0.15]], voices=6, level=0.5, kind="pluck",
        summary="A wavetable pluck: each note's own envelope sweeps the scan from soft to bright waves, a ping-pong delay."))

    a(P("PING PLUCK", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("FM", 0.2, 0.75, 0.03, AD_ATK=0.0, AD_DEC=0.15, AD_TIMB=0.35), "SHP": FL("LP", 0.5, 0.05, 0.05, 0.0, 0.6, 0.2),
         "FX1": DLY("1/8D", 0.45, 0.18, "PING"), "FX2": REV("HALL", 0.5, 0.15)},
        {"ATTACK": 0.0, "DECAY": 0.55, "SUSTAIN": 0.0, "RELEASE": 0.3, "VEL AMT": 0.6},
        "SRC.AD>TIMB .3 0 1 L; SRC.AD DEC .2 0 1 L; SHP.CUTOFF .25 .2 1 L; SRC.COLOR .15 .5 1 L", "trem", move_arg="SHP.CUTOFF",
        tone_lab="PING", tone_txt="A soft, woody pip at 0; the FM strike brightens and rings longer by the middle; the top is a metallic chime.",
        voices=6, level=0.5, kind="pluck",
        summary="An FM pluck for sequences: a short Braids FM strike on its own envelope, a long ping-pong delay that K3 feeds."))

    # ===================================================================================================== BELLS AND MALLETS
    a(P("VIBRAPHONE", K, {"SRC": "WAVE", "SHP": "FILTER", **FX_EP},
        {"SRC": W(2, 5, 7, AD_ATK=0.0, AD_DEC=0.35, AD_Y=-0.15), "SHP": FL("LP", 0.5, 0.0, 0.0, 0.0, 0.6, 0.2),
         "FX1": CHO(0.08, "CHORUS", 0.2, 0.2, 0.9), "FX2": REV("HALL", 0.5, 0.15)},
        {"ATTACK": 0.0, "DECAY": 0.82, "SUSTAIN": 0.0, "RELEASE": 0.5, "VEL AMT": 0.6},
        "SHP.CUTOFF .3 0 1 L; SRC.AD>Y -.2 0 1 L; SRC.SCAN X -.2 .3 1 L; SRC.AD DEC .2 .4 1 L", "trem", move_arg="SHP.CUTOFF",
        move_lab="MOTOR", tone_lab="MALLET", tone_txt="Soft yarn mallets at 0, harder ones by the middle; the top rings like struck steel.",
        lfo_tgt=[("AMP.LEVEL", 0.1), ("PAN", 0.05), None, None, ("PITCH", 0.0), None],
        voices=6, level=0.5, kind="thumb", rel=0.45,
        summary="A vibraphone: a near-sine wave with a short bright strike from the wave's own envelope, the motor's tremolo on K2, a hall."))

    a(P("LOG DRUM", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("FM", 0.3, 0.593783, 0.03, AD_ATK=0.0, AD_DEC=0.12, AD_TIMB=0.3), "SHP": FL("LP", 0.45, 0.1, 0.05, 0.0, 0.6, 0.25),
         "FX1": DLY("1/8D", 0.3, 0.08, "PING"), "FX2": REV("PLATE", 0.4, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.48, "SUSTAIN": 0.0, "RELEASE": 0.25, "VEL AMT": 0.7},
        "SRC.AD>TIMB .3 0 1 L; SHP.CUTOFF .25 0 1 L; SRC.AD DEC .2 .3 1 L; SRC.COLOR .15 .5 1 L", "trem", move_arg="SHP.CUTOFF",
        tone_lab="STICK", tone_txt="Soft mallets on a hollow log at 0, hard sticks by the middle; the top is a bright, knocking clang.",
        rows=[["VELO", "SRC.AD>TIMB", 0.15]], voices=6, level=0.55, kind="thumb",
        summary="A slit drum and marimba cousin: a short, low-ratio Braids FM knock on its own envelope, a dotted delay, a plate."))

    a(P("CHURCH BELL", K, {"SRC": "BRAIDS", "SHP": "RINGS", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": BR("/\\-_", 0.1, 0.3, 0.02), "SHP": RG("FM VOICE", 0.4166, 0.4, 0.8, 0.3, 0.55, 1.0, 0.3),
         "FX1": CHO(0.06, "CHORUS", 0.1, 0.2, 0.9), "FX2": REV("HALL", 0.85, 0.25, 0.6)},
        {"ATTACK": 0.0, "DECAY": 0.9, "SUSTAIN": 0.0, "RELEASE": 0.7, "VEL AMT": 0.6},
        "SHP.BRIGHT .3 0 1 L; SHP.STRUCT .2 0 1 L; SHP.EXCITE .2 .3 1 L; SHP.DAMPING .12 .5 1 L", "drift", move_arg="SHP.BRIGHT",
        move_lab="SWING", move_txt="Still at 0; the bell swings, its partials beating and panning; the top is a wild, swaying peal.",
        tone_lab="BRONZE", tone_txt="A dark, heavy bell at 0; more clangorous by the middle; the top is harsh and inharmonic.",
        voices=4, level=0.5, kind="thumb", rel=0.6,
        summary="A church bell: Rings' FM voice tuned to an inharmonic ratio, struck by a soft triangle, a long decay and a stone hall."))

    a(P("STARLIGHT", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("FM", 0.22, 0.875, 0.02, AD_ATK=0.0, AD_DEC=0.3, AD_TIMB=0.2, OCTAVE=1), "SHP": FL("LP", 0.5, 0.0, 0.0, 0.0, 0.6, 0.15),
         "FX1": DLY("1/4D", 0.4, 0.15, "PING"), "FX2": REV("SHIMMER", 0.75, 0.22, SHIMMER=0.2)},
        {"ATTACK": 0.0, "DECAY": 0.75, "SUSTAIN": 0.0, "RELEASE": 0.5, "VEL AMT": 0.5},
        "SRC.TIMBRE .3 0 1 L; SHP.CUTOFF .3 0 1 L; SRC.AD>TIMB .2 .3 1 L; FX 2.SHIMMER .3 .5 1 SL", "trem", move_arg="SHP.CUTOFF",
        tone_lab="SPARKLE", tone_txt="A soft, high chime at 0, brighter and glassier by the middle; the top sparkles into the shimmer.",
        voices=6, level=0.5, kind="thumb",
        summary="A music-box chime an octave up: high-ratio Braids FM with a short bright strike, a dotted delay and a shimmer reverb."))

    a(P("TEMPLE GONG", K, {"SRC": "BRAIDS", "SHP": "RINGS", "MODA": "TIDES", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("RING", 0.35, 0.45, 0.02, AD_ATK=0.0, AD_DEC=0.6, AD_VCA=True), "SHP": RG("FM VOICE", 0.7, 0.4, 0.85, 0.4, 0.75, 1.0, 0.4),
         "MODA": TD("LOOP", 0.08, 0.5), "FX1": DLY("1/4D", 0.35, 0.1, "PING"), "FX2": REV("HALL", 0.85, 0.25, 0.6)},
        {"ATTACK": 0.0, "DECAY": 0.9, "SUSTAIN": 0.0, "RELEASE": 0.8, "VEL AMT": 0.6},
        "SHP.BRIGHT .3 0 1 L; SHP.STRUCT .15 0 1 L; SHP.EXCITE .2 .3 1 L; SHP.DAMPING .1 .5 1 L", "drift", move_arg="SHP.BRIGHT",
        move_lab="SHIVER", move_txt="A slow shiver at 0; the metal's partials wander and pan; the top is a restless, swirling wash.",
        tone_lab="METAL", tone_txt="A dark, distant gong at 0; brighter and more clangorous by the middle; the top crashes.",
        rows=[["A TIDES", "SHP.BRIGHT", 0.1]], voices=3, level=0.5, kind="thumb", rel=0.6,
        summary="A temple gong: a short ring-modulated burst strikes Rings' FM voice, tuned far from harmonic, a Tides loop moving its brightness, a dotted delay and a hall."))

    a(P("CALYPSO", K, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": BR("FM", 0.25, 0.593783, 0.03, AD_ATK=0.0, AD_DEC=0.2, AD_TIMB=0.25), "SHP": FL("LP", 0.5, 0.05, 0.05, 0.0, 0.6, 0.25),
         "FX1": CHO(0.08, "CHORUS", 0.2, 0.2, 0.9), "FX2": REV("PLATE", 0.45, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.65, "SUSTAIN": 0.1, "RELEASE": 0.3, "VEL AMT": 0.7},
        "SRC.AD>TIMB .3 0 1 L; SRC.TIMBRE .2 0 1 L; SHP.CUTOFF .25 .2 1 L; SRC.COLOR .1 .5 1 L", "trem", move_arg="SHP.CUTOFF",
        tone_lab="STICK", tone_txt="Rubber sticks on a tenor pan at 0, harder and brighter by the middle; the top is a hard, ringing strike.",
        rows=[["VELO", "SRC.AD>TIMB", 0.15]], voices=6, level=0.5, kind="thumb",
        summary="A steel pan: Braids FM at a pan's bright ratio, a quick strike on its own envelope, a plate."))

    a(P("CELESTA", K, {"SRC": "WAVE", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": W(0, 1, 1, AD_ATK=0.0, AD_DEC=0.2, AD_X=0.12, OCTAVE=1), "SHP": FL("LP", 0.55, 0.0, 0.0, 0.0, 0.6, 0.15),
         "FX1": DLY("1/4", 0.3, 0.1, "PING"), "FX2": REV("HALL", 0.6, 0.18)},
        {"ATTACK": 0.0, "DECAY": 0.72, "SUSTAIN": 0.0, "RELEASE": 0.45, "VEL AMT": 0.5},
        "SRC.AD>X .25 0 1 L; SHP.CUTOFF .3 0 1 L; SRC.AD DEC .2 .3 1 L; SRC.MORPH Y .15 .5 1 L", "trem", move_arg="SHP.CUTOFF",
        tone_lab="SPARKLE", tone_txt="A pure, round celesta at 0; higher harmonics flick in at each strike by the middle; the top is a glassy sparkle.",
        voices=6, level=0.5, kind="thumb",
        summary="A celesta from the additive bank: single harmonics, each strike stepping briefly up the series, a delay and a hall."))

    # ===================================================================================================== BASS
    B = "BASS"
    mono = {"MODE": "LEGATO", "GLIDE": 0.08}
    BFX = {"FX1": "CHORUS", "FX2": "REVERB"}
    a(P("ROUND SUB", B, {"SRC": "BRAIDS", "SHP": "FILTER", **BFX},
        {"SRC": BR("SIx3", 0.25, 0.428, 0.02), "SHP": FL("LP", 0.4, 0.05, 0.15, 0.0, 0.5, 0.1),   # (round 11: with knob 1 at rest the third sine is in unison; it sat 1.6 semitones sharp)
         "FX1": CHO(0.0, "CHORUS", 0.2, 0.2, 0.6), "FX2": REV("PLATE", 0.3, 0.0)},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.9, "RELEASE": 0.15, "VEL AMT": 0.4, **mono},
        "SRC.COLOR .25 0 1 L; SHP.CUTOFF .3 0 1 L; SHP.DRIVE .3 .2 1 L; SRC.TIMBRE .25 .5 1 L", "wah",
        tone_lab="WEIGHT", tone_txt="A deep, pure sub at 0; an octave above comes in and the drive warms it by the middle; the top is a driven organ bass.",
        voices=1, level=0.5,
        summary="A sub bass: three sines with the second an octave down, mono with a short glide, a touch of drive."))

    a(P("FAT MONO", B, {"SRC": "BRAIDS", "SHP": "FILTER", **BFX},
        {"SRC": BR("CSAW", 0.4, 0.3, 0.03), "SHP": FL("LP24", 0.22, 0.25, 0.25, 0.4, 0.5, 0.3, "OWN", 0.0, 0.3, 0.25, 0.15),
         "FX1": CHO(0.0, "CHORUS", 0.2, 0.2, 0.6), "FX2": REV("PLATE", 0.3, 0.0)},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.9, "RELEASE": 0.12, "VEL AMT": 0.6, **mono},
        "SHP.CUTOFF .3 0 1 L; SHP.ENV AMT .25 0 1 L; SHP.DRIVE .3 .3 1 L; SHP.RESO .2 .5 1 L", "wah",
        tone_lab="FILTER", tone_txt="A dark, round bass at 0; the filter opens with a pluck by the middle; the top is a driven, resonant growl.",
        osc={"WAVE": 3, "OCTAVE": -1, "OSC LVL": 0.25, "MAIN LVL": 0.9}, voices=1, level=0.45,
        summary="A fat mono bass: Braids' CS-80 saw and the OSC's square an octave down, through a four-pole low-pass with a short envelope."))

    a(P("FM PUNCH", B, {"SRC": "BRAIDS", "SHP": "FILTER", **BFX},
        {"SRC": BR("FM", 0.18, 0.5, 0.02, AD_ATK=0.0, AD_DEC=0.18, AD_TIMB=0.35), "SHP": FL("LP", 0.4, 0.1, 0.15, 0.0, 0.6, 0.2),
         "FX1": CHO(0.0, "CHORUS", 0.2, 0.2, 0.6), "FX2": REV("PLATE", 0.3, 0.0)},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.85, "RELEASE": 0.12, "VEL AMT": 0.6, **mono},
        "SRC.AD>TIMB .3 0 1 L; SRC.TIMBRE .25 0 1 L; SHP.CUTOFF .25 .2 1 L; SHP.DRIVE .3 .5 1 SL", "wah",
        tone_lab="PUNCH", tone_txt="A round, soft FM bass at 0; the attack punches harder by the middle; the top is a hard, metallic slap.",
        rows=[["VELO", "SRC.AD>TIMB", 0.15]], voices=1, level=0.5,
        summary="An FM bass with a punch: Braids FM at a 1:1 ratio, its index thrown up by the envelope at each note, a low-pass."))

    a(P("PICK BASS", B, {"SRC": "BRAIDS", "SHP": "FILTER", **BFX},
        {"SRC": BR("//-_", 0.3, 0.4, 0.03), "SHP": FL("LP", 0.25, 0.1, 0.15, 0.35, 0.5, 0.35, "OWN", 0.0, 0.35, 0.3, 0.2),
         "FX1": CHO(0.0, "CHORUS", 0.2, 0.2, 0.6), "FX2": REV("PLATE", 0.3, 0.0)},
        {"ATTACK": 0.0, "DECAY": 0.55, "SUSTAIN": 0.8, "RELEASE": 0.12, "VEL AMT": 0.7, **mono},
        "SHP.ENV AMT .3 0 1 L; SHP.CUTOFF .25 0 1 L; SRC.TIMBRE .2 .3 1 L; SHP.DRIVE .3 .5 1 SL", "wah",
        tone_lab="PICK", tone_txt="Fingers near the neck at 0, a pick by the middle; the top is a bright, growling attack.",
        osc={"WAVE": 0, "OCTAVE": -1, "OSC LVL": 0.2, "MAIN LVL": 0.9}, rows=[["VELO", "SHP.ENV AMT", 0.15]], voices=1, level=0.5,
        summary="A picked bass guitar: a saw-square through a low-pass with a quick pluck, the OSC's sine an octave down for weight."))

    a(P("SLIDE LINE", B, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("CSAW", 0.2, 0.4, 0.02), "SHP": FL("LP24", 0.18, 0.55, 0.3, 0.45, 0.4, 0.3, "OWN", 0.0, 0.22, 0.1, 0.15),
         "FX1": DLY("1/8D", 0.3, 0.0, "PING"), "FX2": REV("PLATE", 0.3, 0.0)},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.9, "RELEASE": 0.1, "VEL AMT": 0.5, "MODE": "LEGATO", "GLIDE": 0.18},
        "SHP.ENV AMT .35 0 1 L; SHP.RESO .25 0 1 L; SHP.CUTOFF .25 0 1 L; SHP.DRIVE .3 .5 1 SL", "wah",
        tone_lab="ACID", tone_txt="A soft, rubbery line at 0; the envelope and resonance rise to a squelch by the middle; the top screams.",
        rows=[["VELO", "SHP.ENV AMT", 0.2]], voices=1, level=0.45,
        summary="An acid line: a saw through a resonant four-pole low-pass swept by each note, velocity as accent, long slides."))

    a(P("OCTAVE PULSE", B, {"SRC": "BRAIDS", "SHP": "FILTER", **BFX},
        {"SRC": BR("SUB-", 0.45, 0.45, 0.02), "SHP": FL("LP", 0.3, 0.1, 0.2, 0.2, 0.5, 0.2, "OWN", 0.0, 0.3, 0.3, 0.15),
         "FX1": CHO(0.0, "CHORUS", 0.2, 0.2, 0.6), "FX2": REV("PLATE", 0.3, 0.0)},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.9, "RELEASE": 0.12, "VEL AMT": 0.5, **mono},
        "SHP.CUTOFF .3 0 1 L; SRC.COLOR .3 0 1 L; SRC.TIMBRE .25 .2 1 L; SHP.ENV AMT .2 .3 1 L", "wah",
        tone_lab="PULSE", tone_txt="A hollow square and its sub at 0; the pulse narrows and the filter opens by the middle; the top buzzes.",
        voices=1, level=0.5,
        summary="A square bass with its own sub-octave (Braids SUB-), a low-pass with a short envelope, mono."))

    a(P("DUB WOBBLE", B, {"SRC": "BRAIDS", "SHP": "FILTER", **BFX},
        {"SRC": BR("//x3", 0.484, 0.516, 0.02), "SHP": FL("LP", 0.22, 0.4, 0.3, 0.0, 0.5, 0.0),
         "FX1": CHO(0.0, "CHORUS", 0.2, 0.2, 0.6), "FX2": REV("PLATE", 0.3, 0.0)},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 1.0, "RELEASE": 0.12, "VEL AMT": 0.3, **mono},
        "SHP.CUTOFF .3 0 1 L; SHP.RESO .2 0 1 L; SRC.TIMBRE .1 .2 1 L; SHP.DRIVE .35 .4 1 SL", None,
        k2="ROW 13 .25 0 1 L; LFO.RATE 1 .5 .3 1 T; ROW 14 .2 .4 1 SL; SHP.RESO .15 .5 1 SL",
        move_lab="WOBBLE", move_txt="A slow wobble at 0, deeper towards the middle; past 30% it steps to faster note values, and the top chatters.",
        lfo_tgt=[("SHP.CUTOFF", 0.12), ("SRC.TIMBRE", 0.0), None, None, None, None], lfo={"RATE 1": 0.3, "SYNC 1": "1/4"},
        tone_lab="FILTER", tone_txt="Dark and closed at 0, opening and resonating towards the middle; the top is a driven, biting growl.",
        voices=1, level=0.45,
        summary="A dub wobble: three slightly detuned saws through a resonant low-pass that a tempo-synced LFO sweeps; K2 deepens it."))

    a(P("GRIND", B, {"SRC": "BRAIDS", "SHP": "FILTER", **BFX},
        {"SRC": BR("WTFM", 0.2, 0.5, 0.02), "SHP": FL("LP", 0.35, 0.15, 0.25, 0.0, 0.5, 0.2),   # (round 11: a harmonic ratio; at 0.3 most of its sound sat off the note's harmonics)
         "FX1": CHO(0.0, "CHORUS", 0.2, 0.2, 0.6), "FX2": REV("PLATE", 0.3, 0.0)},
        {"ATTACK": 0.0, "DECAY": 0.5, "SUSTAIN": 0.9, "RELEASE": 0.12, "VEL AMT": 0.5, "M ATTACK": 0.0, "M DECAY": 0.35, **mono},
        "SRC.TIMBRE .35 0 1 L; SRC.COLOR .25 0 1 L; SHP.CUTOFF .25 .2 1 L; SHP.DRIVE .3 .5 1 SL", "wah",
        tone_lab="GRIND", tone_txt="A dark, rough bass at 0; the wavetable FM grinds harder by the middle; the top is a metallic snarl.",
        rows=[["MOD ENV", "SRC.TIMBRE", 0.15]], voices=1, level=0.45,
        summary="A gritty modern bass: Braids' wavetable FM, its index lifted by the mod envelope on each note, a low-pass to keep it dark."))

    # ===================================================================================================== PADS
    D = "PAD"
    PADAMP = {"ATTACK": 0.45, "DECAY": 0.5, "SUSTAIN": 0.9, "RELEASE": 0.55, "VEL AMT": 0.3, "SPREAD": 0.6}
    a(P("SYMPHONIC", D, {"SRC": "BRAIDS", "SHP": "FILTER", **FX_EP},
        {"SRC": BR("//x3", 0.484, 0.53, 0.04), "SHP": FL("LP", 0.36, 0.05, 0.05, 0.0, 0.5, 0.1),
         "FX1": CHO(0.35, "CHORUS", 0.2, 0.45, 1.0), "FX2": REV("HALL", 0.7, 0.2)},
        dict(PADAMP, ATTACK=0.4), "SHP.CUTOFF .35 0 1 L; SRC.TIMBRE -.06 0 1 L; SRC.COLOR .06 .2 1 L; SHP.DRIVE .3 .6 1 SL", "drift",
        move_arg="SHP.CUTOFF", tone_lab="BOW", tone_txt="A soft, distant section at 0, bowing harder and brighter by the middle; the top is a wide, sharp edge.",
        voices=6, level=0.45, kind="chords",
        summary="A string ensemble: three saws detuned a little, a wide chorus for the section, a slow bow and a hall."))

    a(P("BRASS SWELL", D, {"SRC": "BRAIDS", "SHP": "FILTER", **FX_EP},
        {"SRC": BR("CSAW", 0.35, 0.3, 0.04), "SHP": FL("LP", 0.3, 0.1, 0.15, 0.3, 0.6, 0.35, "OWN", 0.3, 0.5, 0.6, 0.35),
         "FX1": CHO(0.12, "CHORUS", 0.2, 0.25, 0.8), "FX2": REV("HALL", 0.6, 0.15)},
        {"ATTACK": 0.2, "DECAY": 0.5, "SUSTAIN": 0.9, "RELEASE": 0.35, "VEL AMT": 0.6, "SPREAD": 0.5},
        "SHP.ENV AMT .3 0 1 L; SHP.CUTOFF .25 0 1 L; SHP.F ATK -.25 .3 1 L; SHP.DRIVE .3 .55 1 SL", "vib", move_arg="SHP.CUTOFF",
        tone_lab="BLARE", tone_txt="A soft, swelling section at 0; it blares brighter and sooner by the middle; the top is a hard, buzzing tutti.",
        rows=[["VELO", "SHP.ENV AMT", 0.15]], voices=6, level=0.45, kind="horn",
        summary="A brass section that swells in: a saw through a low-pass whose slow envelope opens each chord, a vibrato K2 fades in."))

    a(P("CHOIR LOFT", D, {"SRC": "BRAIDS", "SHP": "FILTER", "MODA": "TIDES", **FX_EP},
        {"SRC": BR("VFOF", 0.25, 0.3, 0.04), "SHP": FL("LP", 0.45, 0.05, 0.0, 0.0, 0.5, 0.1), "MODA": TD("LOOP", 0.07, 0.5),
         "FX1": CHO(0.35, "CHORUS", 0.15, 0.45, 1.0), "FX2": REV("HALL", 0.85, 0.25, 0.6)},
        dict(PADAMP, ATTACK=0.5), "SRC.TIMBRE .35 0 1 L; SRC.COLOR .2 0 1 L; SHP.CUTOFF .25 .2 1 L; SHP.DRIVE .2 .6 1 SL", "drift",
        move_arg="SRC.TIMBRE", tone_lab="VOWEL", tone_txt="A low, closed 'oo' at 0; the vowel opens through 'oh' to 'ah' by the middle; the top is a bright choir.",
        rows=[["A TIDES", "SRC.TIMBRE", 0.08]], voices=6, level=0.45, kind="chords",
        summary="A choir: Braids' FOF formant voice on a low vowel that a slow Tides loop moves, a wide chorus for the voices, a big hall."))

    a(P("SUNRISE", D, {"SRC": "BRAIDS", "SHP": "FILTER", "MODA": "TIDES", **FX_EP},
        {"SRC": BR("//x3", 0.516, 0.75, 0.04), "SHP": FL("LP", 0.25, 0.15, 0.05, 0.0, 0.5, 0.1), "MODA": TD("AR", 0.05, 0.6),
         "FX1": CHO(0.3, "CHORUS", 0.2, 0.4, 1.0), "FX2": REV("HALL", 0.8, 0.22)},
        dict(PADAMP, ATTACK=0.6, RELEASE=0.65), "SHP.CUTOFF .3 0 1 L; SHP.RESO .15 0 1 L; SRC.TIMBRE .06 .3 1 L; SHP.DRIVE .25 .6 1 SL", "drift",
        move_arg="SHP.CUTOFF", tone_lab="DAWN", tone_txt="A dark glow at 0, opening to warm daylight by the middle; the top is a bright, resonant blaze.",
        rows=[["A TIDES", "SHP.CUTOFF", 0.3]], voices=6, level=0.45, kind="chords",
        summary="A rising pad: detuned saws with an octave on top, the filter slowly opened over each chord by a Tides rise, chorus and hall."))

    a(P("CRYSTAL", D, {"SRC": "WAVE", "SHP": "FILTER", "MODA": "TIDES", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": W(0, 3, 2), "SHP": FL("LP", 0.5, 0.0, 0.0, 0.0, 0.5, 0.1), "MODA": TD("LOOP", 0.1, 0.5),
         "FX1": DLY("1/4D", 0.4, 0.12, "PING"), "FX2": REV("SHIMMER", 0.8, 0.25, SHIMMER=0.25)},
        PADAMP, "SRC.SCAN X .2 0 1 L; SRC.MORPH Y .15 0 1 L; SHP.CUTOFF .25 .2 1 L; FX 2.SHIMMER .3 .5 1 SL", "drift",
        move_arg="SRC.SCAN X", tone_lab="HARMONIC", tone_txt="A soft, glassy tone at 0; the scan climbs to higher harmonics by the middle and the top glitters.",
        rows=[["A TIDES", "SRC.SCAN X", 0.08]], voices=6, level=0.45, kind="chords",
        summary="A glass pad from the additive bank: a few pure harmonics, a Tides loop stepping slowly between them, a dotted delay and shimmer."))

    a(P("HORIZON", D, {"SRC": "WAVE", "SHP": "FILTER", "MODA": "TIDES", **FX_EP},
        {"SRC": W(1, 1, 3), "SHP": FL("LP", 0.4, 0.05, 0.05, 0.0, 0.5, 0.1), "MODA": TD("LOOP", 0.06, 0.5),
         "FX1": CHO(0.3, "CHORUS", 0.2, 0.4, 1.0), "FX2": REV("HALL", 0.8, 0.22)},
        dict(PADAMP, ATTACK=0.55), "SRC.SCAN X .3 0 1 L; SHP.CUTOFF .25 0 1 L; SRC.MORPH Y .2 .3 1 L; SHP.DRIVE .25 .6 1 SL", "drift",
        move_arg="SRC.SCAN X", tone_lab="LIGHT", tone_txt="Soft, dim waves at 0; the scan moves into bright ones by the middle; the top is a buzzing glare.",
        rows=[["A TIDES", "SRC.SCAN X", 0.15], ["A TIDE+", "SRC.MORPH Y", 0.08]], voices=6, level=0.45, kind="chords",
        summary="An evolving wavetable pad: a Tides loop scans the soft-to-bright bank slowly in two directions, chorus and a hall."))

    a(P("MIST", D, {"SRC": "BRAIDS", "SHP": "FILTER", **FX_EP},
        {"SRC": BR("CLOU", 0.35, 0.0, 0.05), "SHP": FL("LP", 0.4, 0.05, 0.0, 0.0, 0.5, 0.1),
         "FX1": CHO(0.35, "CHORUS", 0.15, 0.45, 1.0), "FX2": REV("HALL", 0.9, 0.3, 0.6)},
        dict(PADAMP, ATTACK=0.6, RELEASE=0.7), "SRC.TIMBRE .3 0 1 L; SRC.COLOR .25 0 1 L; SHP.CUTOFF .25 .2 1 L; SHP.RESO .15 .6 1 SL", "drift",
        move_arg="SHP.CUTOFF", tone_lab="CLOUD", tone_txt="A soft, thin haze at 0, denser and brighter by the middle; the top is a thick, rushing cloud.",
        voices=6, level=0.45, kind="chords",
        summary="A misty pad: Braids' granular cloud of tiny sine grains around each note, a wide chorus and a long hall."))

    a(P("SPECTRAL", D, {"SRC": "WAVE", "SHP": "FILTER", "MODA": "TIDES", **FX_EP},
        {"SRC": W(2, 3, 3), "SHP": FL("LP", 0.45, 0.05, 0.05, 0.0, 0.5, 0.1), "MODA": TD("LOOP", 0.05, 0.5),
         "FX1": CHO(0.3, "CHORUS", 0.2, 0.4, 1.0), "FX2": REV("HALL", 0.8, 0.22)},
        PADAMP, "SRC.MORPH Y .3 0 1 L; SRC.SCAN X .2 0 1 L; SHP.CUTOFF .25 .2 1 L; SHP.DRIVE .2 .6 1 SL", "drift",
        move_arg="SRC.MORPH Y", tone_lab="VOICE", tone_txt="A hollow, distant tone at 0; it turns vocal and reedy by the middle; the top is nasal and bright.",
        rows=[["A TIDES", "SRC.MORPH Y", 0.12]], voices=6, level=0.45, kind="chords",
        summary="A vocal wavetable pad: the hollow, reedy bank scanned by a slow Tides loop, so the chord seems to sing changing vowels."))

    a(P("ZEPHYR", D, {"SRC": "BRAIDS", "SHP": "FILTER", "MODA": "TIDES", **FX_EP},
        {"SRC": BR("ZPKF", 0.3, 0.4, 0.04), "SHP": FL("LP", 0.45, 0.05, 0.0, 0.0, 0.5, 0.1), "MODA": TD("LOOP", 0.06, 0.5),
         "FX1": CHO(0.3, "CHORUS", 0.2, 0.4, 1.0), "FX2": REV("HALL", 0.8, 0.22)},
        PADAMP, "SRC.TIMBRE .3 0 1 L; SRC.COLOR .2 0 1 L; SHP.CUTOFF .25 .2 1 L; SHP.DRIVE .2 .6 1 SL", "drift",
        move_arg="SRC.TIMBRE", tone_lab="SWEEP", tone_txt="A soft, closed tone at 0; the oscillator's own filter peak sweeps higher by the middle; the top whistles.",
        rows=[["A TIDES", "SRC.TIMBRE", 0.12]], voices=6, level=0.45, kind="chords",
        summary="A swept pad: Braids' peaking-filter oscillator, its peak drifted by a slow Tides loop like a breeze, chorus and hall."))

    # ===================================================================================================== LEADS
    E = "LEAD"
    LEADAMP = {"ATTACK": 0.01, "DECAY": 0.4, "SUSTAIN": 0.85, "RELEASE": 0.2, "VEL AMT": 0.4, "MODE": "LEGATO", "GLIDE": 0.12}
    a(P("VINTAGE MONO", E, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("//x3", 0.5, 0.25, 0.05), "SHP": FL("LP24", 0.32, 0.2, 0.2, 0.25, 0.6, 0.2, "OWN", 0.02, 0.35, 0.4, 0.2),
         "FX1": DLY("1/8D", 0.3, 0.1, "PING"), "FX2": REV("HALL", 0.5, 0.12)},
        LEADAMP, "SHP.CUTOFF .35 0 1 L; SHP.ENV AMT .2 0 1 L; SHP.RESO .2 .3 1 L; SHP.DRIVE .3 .55 1 SL", "vib", move_arg="SHP.CUTOFF",
        tone_lab="BITE", tone_txt="A dark, soft lead at 0; the filter opens and bites by the middle; the top is a driven, resonant scream.",
        voices=1, level=0.45,
        summary="A vintage mono lead: two saws in unison and one an octave down, a four-pole low-pass with its own envelope, glide and vibrato."))

    a(P("CLARINET", E, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "REVERB", "FX2": "DELAY"},
        {"SRC": BR("/\\-_", 0.6, 0.3, 0.03), "SHP": FL("LP", 0.35, 0.05, 0.1, 0.1, 0.7, 0.3, "OWN", 0.08, 0.4, 0.8, 0.2),
         "FX1": REV("HALL", 0.55, 0.15), "FX2": DLY("1/4", 0.2, 0.06, "PING")},
        dict(LEADAMP, ATTACK=0.06, GLIDE=0.05), "SHP.CUTOFF .3 0 1 L; SRC.TIMBRE .2 0 1 L; SHP.ENV AMT .15 .3 1 L; SHP.DRIVE .2 .6 1 SL", "vib",
        move_arg="SHP.CUTOFF", tone_lab="REED", tone_txt="A soft, woody chalumeau at 0; the reed brightens by the middle; the top is a shrill, edgy clarion.",
        rows=[["VELO", "SHP.CUTOFF", 0.12]], voices=1, level=0.45,
        summary="A clarinet: a triangle-square morph (odd harmonics, the clarinet's own), a soft breathy attack, a delayed vibrato, a hall."))

    a(P("PAN PIPES", E, {"SRC": "WAVE", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": W(2, 5, 7), "SHP": FL("LP", 0.55, 0.05, 0.0, 0.0, 0.6, 0.1),
         "FX1": DLY("1/4", 0.25, 0.1, "PING"), "FX2": REV("HALL", 0.7, 0.2)},
        dict(LEADAMP, ATTACK=0.05, GLIDE=0.04), "SRC.SCAN X -.2 0 1 L; SHP.CUTOFF .25 0 1 L; SRC.MORPH Y -.15 .3 1 L; SHP.DRIVE .2 .5 1 SL", "vib",
        move_arg="SHP.CUTOFF", tone_lab="BREATH", tone_txt="A pure, round pipe at 0; more breath and a sharper edge by the middle; the top is a windy overblow.",
        osc={"WAVE": 5, "OCTAVE": 0, "OSC LVL": 0.05, "MAIN LVL": 1.0}, voices=1, level=0.45,
        summary="Pan pipes: a near-sine wave from the hollow bank with a breath of the OSC's noise under it, a vibrato K2 fades in, a hall."))

    a(P("WILDFIRE", E, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("FOLD", 0.2, 0.3, 0.03), "SHP": FL("LP", 0.4, 0.15, 0.25, 0.0, 0.6, 0.2),
         "FX1": DLY("1/8D", 0.3, 0.1, "PING"), "FX2": REV("HALL", 0.45, 0.1)},
        LEADAMP, "SRC.TIMBRE .4 0 1 L; SHP.CUTOFF .3 0 1 L; SRC.COLOR .2 .3 1 L; SHP.DRIVE .3 .5 1 SL", "vib", move_arg="SRC.TIMBRE",
        tone_lab="FOLD", tone_txt="A smooth, round lead at 0; the folds add edge by the middle and the top screams like an overdriven guitar.",
        voices=1, level=0.45,
        summary="A wavefolder lead: Braids folding a soft wave into a screaming one as K1 rises, a low-pass, a dotted delay."))

    a(P("OTHERWORLD", E, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("SIx3", 0.5, 0.5, 0.02), "SHP": FL("LP", 0.7, 0.0, 0.0, 0.0, 0.6, 0.0),
         "FX1": DLY("1/4", 0.35, 0.12, "PING"), "FX2": REV("HALL", 0.7, 0.2)},
        dict(LEADAMP, ATTACK=0.08, GLIDE=0.3, RELEASE=0.3), "SRC.COLOR .03 0 1 L; SRC.TIMBRE .25 .3 1 L; SHP.CUTOFF .2 0 1 L; SHP.DRIVE .3 .5 1 SL",
        None, k2="ROW 17 .03 0 1 L; LFO.RATE 3 .3 .3 1 SL; ROW 13 .2 .4 1 SL; AMP.GLIDE .3 .5 1 L",
        move_lab="WAVER", move_txt="A gentle vibrato at 0, wider and faster by the middle; the top swoops between notes like a hand near an antenna.",
        lfo_tgt=[("AMP.LEVEL", 0.0), ("PAN", 0.04), None, None, ("PITCH", 0.006), None], lfo={"RATE 1": 0.3, "SHAPE 3": "SINE", "RATE 3": 0.45},
        tone_lab="VOICE", tone_txt="A pure sine at 0; a faint beating voice joins by the middle, and the top adds an octave and a driven edge.",
        voices=1, level=0.45,
        summary="A theremin: three sines in unison (K1 detunes the third), a long glide and a vibrato, a delay and a hall."))

    # ===================================================================================================== TEXTURES
    X = "FX"
    a(P("NEBULA", X, {"SRC": "BRAIDS", "SHP": "RINGS", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("CLOU", 0.5, 0.08, 0.05), "SHP": RG("STR+VERB", 0.35, 0.45, 0.75, 0.3, 0.6, 1.0, 0.45),
         "FX1": DLY("1/4D", 0.4, 0.15, "PING"), "FX2": REV("HALL", 0.85, 0.25)},
        dict(PADAMP, ATTACK=0.5, RELEASE=0.7), "SRC.TIMBRE .3 0 1 L; SHP.BRIGHT .3 0 1 L; SRC.COLOR .2 .3 1 L; SHP.STRUCT .25 .5 1 L", "drift",
        move_arg="SHP.BRIGHT", tone_lab="DENSITY", tone_txt="A thin haze of grains on the strings at 0, a dense swarm by the middle; the top is a roaring cloud.",
        voices=3, level=0.45, kind="chords",
        summary="A nebula: Braids' granular cloud excites Rings' strings and reverb, tuned to the held notes, a long dotted delay."))

    a(P("STEP GATE", X, {"SRC": "BRAIDS", "SHP": "FILTER", "MODA": "TIDES", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("//x3", 0.484, 0.75, 0.03), "SHP": FL("LP", 0.34, 0.25, 0.1, 0.0, 0.5, 0.1), "MODA": TD("AD", 0.4, 0.2, GATE="1/16"),
         "FX1": DLY("1/8D", 0.35, 0.12, "PING"), "FX2": REV("HALL", 0.6, 0.15)},
        dict(PADAMP, ATTACK=0.05, RELEASE=0.4), "SHP.CUTOFF .25 0 1 L; SHP.RESO .2 0 1 L; MOD A.FREQ -.2 .3 1 L; SHP.DRIVE .25 .6 1 SL", "drift",
        move_arg="SHP.CUTOFF", tone_lab="GATE", tone_txt="Soft, dark pulses in sixteenths at 0; they open and snap harder by the middle; the top is a resonant chatter.",
        rows=[["A TIDES", "SHP.CUTOFF", 0.45], ["A TIDES", "AMP.LEVEL", 0.3]], voices=6, level=0.45, kind="chords",
        summary="A rhythmic pad: Tides fires a short decay on every sixteenth that opens the filter and the level, so held chords pulse in time."))

    a(P("SANDSTORM", X, {"SRC": "BRAIDS", "SHP": "FILTER", "MODA": "TIDES", "FX1": "CHORUS", "FX2": "REVERB"},
        {"SRC": BR("CSAW", 0.3, 0.3, 0.05, LEVEL=0.0), "SHP": FL("BP", 0.35, 0.45, 0.1, 0.0, 0.3, 0.0), "MODA": TD("LOOP", 0.12, 0.5),
         "FX1": CHO(0.3, "CHORUS", 0.15, 0.4, 1.0), "FX2": REV("HALL", 0.85, 0.3)},
        dict(PADAMP, ATTACK=0.6, RELEASE=0.65), "SHP.RESO .25 0 1 L; SHP.CUTOFF .25 0 1 L; MOD A.FREQ .2 .3 1 L; SHP.DRIVE .25 .6 1 SL", "drift",
        move_arg="SHP.CUTOFF", tone_lab="HOWL", tone_txt="A soft hiss at 0; the band-pass rings into a howl by the middle, and the top whistles.",
        osc={"WAVE": 5, "OCTAVE": 0, "OSC LVL": 0.8, "MAIN LVL": 0.0},
        rows=[["A TIDES", "SHP.CUTOFF", 0.25]], voices=6, level=0.45, kind="chords",
        summary="Wind and sand: the OSC's noise alone through a resonant band-pass that follows the keys, a slow Tides loop gusting the cutoff."))

    a(P("MODEM", X, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("QPSK", 0.3, 0.3, 0.02), "SHP": FL("LP", 0.45, 0.1, 0.05, 0.0, 0.5, 0.1),
         "FX1": DLY("1/16", 0.4, 0.15, "PING"), "FX2": REV("PLATE", 0.45, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.6, "SUSTAIN": 0.9, "RELEASE": 0.3, "VEL AMT": 0.4},
        "SRC.TIMBRE .3 0 1 L; SRC.COLOR .25 0 1 L; SHP.CUTOFF .25 .2 1 L; SHP.RESO .2 .5 1 L", None,
        k2="LFO.RATE 1 .4 0 1 T; ROW 13 .2 0 1 L; ROW 14 .15 .2 1 L; ROW 15 .1 .4 1 SL",
        move_lab="SCATTER", move_txt="A gentle random step in the data at 0; it scatters faster and wider in tempo, and the top is chattering noise.",
        lfo_tgt=[("SRC.TIMBRE", 0.05), ("SRC.COLOR", 0.05), ("PAN", 0.1), None, None, None],
        lfo={"SHAPE 1": "S&H", "SYNC 1": "1/16", "SHAPE 2": "S&H", "SYNC 2": "1/8"},
        tone_lab="BAUD", tone_txt="Slow, soft data tones at 0; the symbol rate and its noise rise by the middle; the top is a hissing handshake.",
        voices=6, level=0.45, kind="arp",
        summary="A dial-up modem: Braids' QPSK data oscillator, a sample-and-hold LFO stepping its data in tempo, a fast ping-pong delay."))

    a(P("CIRCUIT BEND", X, {"SRC": "BRAIDS", "SHP": "FILTER", "FX1": "DELAY", "FX2": "REVERB"},
        {"SRC": BR("WMAP", 0.3, 0.35, 0.05, AD_ATK=0.0, AD_DEC=0.3, AD_TIMB=0.25), "SHP": FL("LP", 0.45, 0.15, 0.15, 0.0, 0.5, 0.1),
         "FX1": DLY("1/8D", 0.35, 0.12, "PING"), "FX2": REV("PLATE", 0.45, 0.12)},
        {"ATTACK": 0.0, "DECAY": 0.6, "SUSTAIN": 0.8, "RELEASE": 0.3, "VEL AMT": 0.5},
        "SRC.TIMBRE .3 0 1 L; SRC.COLOR .3 0 1 L; SRC.AD>TIMB .2 .3 1 L; SHP.CUTOFF .2 .5 1 L", "trem", move_arg="SRC.TIMBRE",
        tone_lab="BEND", tone_txt="A soft, buzzy tone at 0; the map jumps through stranger waves on every note by the middle; the top glitches.",
        voices=6, level=0.45, kind="arp",
        summary="A circuit-bent toy: Braids' wave map, its position thrown on every note by the envelope, a dotted delay and a plate."))

    L = put_signature(L) if SIGNATURE_ON else L
    L = [liven(q) for q in L] if LIVEN else L
    return L                    # (round 6: the knob fit, knob_fit below, runs after the loudness fit, in presets_bank45.py)


# ===================================================================================================== ROUND 4 (22 Dec 2026)
# Josh picked three of the 18 signature presets as the direction for the banks: HALO LEAD (Phase 2), SILK STRINGS and PHASE BASS
# (ModFM1). What the three share, and most of this bank lacked (38 of 50 had no modulator at work at rest), is one living connection
# that moves the sound while it is played, before any knob is touched, and tidy effects. LIVEN applies those rules to every preset
# here, on top of what it was; nothing it had is taken away.
#   BASS  (PHASE BASS): a Peaks envelope struck by each note opens the tone and lets it fall back; velocity on the filter envelope;
#         mono with a short glide; the reverb's low cut high, so the low end stays dry.
#   LEAD  (HALO LEAD): the vibrato waits: Tides, struck by each note, fades LFO 2's vibrato in after the attack; legato with glide;
#         the delay ducked under the playing; the reverb with pre-delay and a low cut.
#   PAD   (SILK STRINGS): a slow Peaks LFO swings the tone like an ensemble, and each note a little of its own (RANDOM); wide;
#         the reverb with pre-delay and a low cut.
#   KEYS  (plucks, bells, keys; poly, so per voice): each voice's own envelope brightens its strike, a little RANDOM per note.
#   FX    textures keep their own motion; a little RANDOM per note.
# Loudness: the picks play at about -16 LUFS, the bank at -17 to -21; presets_bank45_levels.json (the loudness fit) carries the new
# levels, raised towards -16 LUFS at most +4 dB, and never past a peak of 0.7 at rest (the picks' own).
# A preset that already has a modulator at work keeps it, and gets only the rest of its rule.
TRIPLE = ("//x3", "-_x3", "/\\x3", "SIx3")   # Braids' triple oscillators: TIMBRE is their detune, not their tone


def _tone_dest(q):
    src, shp = q["slots"].get("SRC"), q["slots"].get("SHP")
    if src == "BRAIDS" and q["p"].get("SRC", {}).get("MODEL") in TRIPLE:
        return "SHP.CUTOFF" if shp == "FILTER" else "SRC.COLOR"
    if shp == "RINGS" and q["cat"] in ("KEYS",):
        return "SHP.BRIGHT"
    return {"BRAIDS": "SRC.TIMBRE", "WAVE": "SRC.SCAN X", "PLAITS": "SRC.TIMBRE"}.get(src, "SHP.CUTOFF")


def _free_mod(q):
    for sid in ("MODA", "MODB"):
        if not q["slots"].get(sid):
            return sid
    return None


def _has_mod(q):
    return any(r[0][:2] in ("A ", "B ") and abs(r[2]) > 0.001 for r in q["matrix"])


def _fx(q, mod):
    for sid in ("FX1", "FX2"):
        if q["slots"].get(sid) == mod:
            return q["p"].setdefault(sid, {})
    return None


def _row(q, *r):
    if len(q["matrix"]) < 12 and not any(x[0] == r[0] and x[1] == r[1] for x in q["matrix"]):
        q["matrix"].append(list(r))


LEAD_TD = ("AR", 0.0, 0.5, 0.6, 0.5, "MID")   # Tides for the vibrato that waits: AR rises while the key is held (about 3 s to full) and stays


def liven(q):
    kind = {"BASS": "bass", "LEAD": "lead", "PAD": "pad", "FX": "fx"}.get(q["cat"], "keys")
    tone, alive = _tone_dest(q), _has_mod(q)
    rev, dly = _fx(q, "REVERB"), _fx(q, "DELAY")
    amp = q["amp"]
    if kind == "bass":
        sid = None if alive else _free_mod(q)
        if sid:
            q["slots"][sid] = "PEAKS"
            q["p"][sid] = PK(0.03, 0.3, "ENV")
            _row(q, f"{sid[-1]} PEAKS", tone, 0.12 if tone in ("SRC.SCAN X", "SHP.CUTOFF") else 0.25)
        if q["slots"].get("SHP") == "FILTER":
            _row(q, "VELO", "SHP.ENV AMT", 0.15)
        if q["fm1_voices"] == 1 and amp.get("MODE") not in ("LEGATO", "MONO"):
            amp["MODE"] = "LEGATO"
        amp.setdefault("GLIDE", 0.05)
        if rev: rev["LO CUT"] = max(rev.get("LO CUT", 0.0), 0.75)
        if dly: dly["DUCK"] = max(dly.get("DUCK", 0.0), 0.5)
    elif kind == "lead":
        vib = any(r[0] == "LFO 2" and r[1] == "PITCH" for r in q["matrix"])   # (round 6: a lead with its own vibrato row, HALO LEAD, gets no second Tides: it had nothing to drive)
        sid = None if alive or vib else _free_mod(q)
        if sid:
            q["slots"][sid] = "TIDES"
            q["p"][sid] = TD(*LEAD_TD)
            _row(q, "LFO 2", "PITCH", 0.012, f"{sid[-1]} TIDE+")   # (TIDE+, unipolar: 0 at the note, up to 1; TIDES is -1 there)
            q["lfo"].update({"RATE 2": 0.75, "SHAPE 2": "SINE", "SYNC 2": "FREE"})
        if amp.get("MODE") not in ("LEGATO", "MONO"):
            amp["MODE"] = "LEGATO"
        amp["GLIDE"] = max(amp.get("GLIDE", 0.0), 0.1)
        if dly: dly["DUCK"] = max(dly.get("DUCK", 0.0), 0.55)
        if rev: rev["PRE"] = max(rev.get("PRE", 0.0), 0.3); rev["LO CUT"] = max(rev.get("LO CUT", 0.0), 0.45)
    elif kind == "pad":
        sid = None if alive else _free_mod(q)
        if sid:
            q["slots"][sid] = "PEAKS"
            q["p"][sid] = PK(0.18, 0.35, "LFO")
            _row(q, f"{sid[-1]} PEAKS", {"SRC.SCAN X": "SRC.MORPH Y"}.get(tone, tone), 0.15)
        _row(q, "RANDOM", tone, 0.06)
        amp["SPREAD"] = max(amp.get("SPREAD", 0.0), 0.8)
        if rev: rev["PRE"] = max(rev.get("PRE", 0.0), 0.28); rev["LO CUT"] = max(rev.get("LO CUT", 0.0), 0.45)
    elif kind == "keys":
        _row(q, "AMP ENV", tone, 0.08)
        _row(q, "RANDOM", tone, 0.04)
        if rev: rev["LO CUT"] = max(rev.get("LO CUT", 0.0), 0.45)
        if dly: dly["DUCK"] = max(dly.get("DUCK", 0.0), 0.5)
    else:
        _row(q, "RANDOM", tone, 0.05)
    return q


# ===================================================================================================== ROUND 5 (22 Dec 2026)
# The 9 signature presets (signature.py) join the bank. Each takes the place of a preset that measured as a near-duplicate of another
# in its category (the distance between their spectra and how they move, rendered on round 4's phrases; work file r5/sim.py), so
# the bank stays at 50 and every sound in it is a different one. KEYS had 23 of 50 and LEAD 5, so two leads and an FX texture take
# keys' places. A new preset goes at the end of its category; LIVEN then runs on it like any other (it adds only the effects' rules,
# since each already has its connection).
SIGNATURE = {           # out: (in, the preset it was closest to); none of the out-going is one the checks or simulator scripts use
    "DUB WOBBLE": ("NEON REESE", "OCTAVE PULSE"),
    "SLIDE LINE": ("SUBTERRA", "FAT MONO"),
    "SYMPHONIC": ("AURORA", "BRASS SWELL"),
    "PING PLUCK": ("GLASS ARP", "CANDY PLUCK"),
    "SPANISH": ("RING FORGE", "STEEL STRING"),
    "RAGA STRING": ("TIDEPOOL", "SPINET"),
    "TRANSISTOR": ("VOX MACHINA", "PUNCH REED"),
    "CELTIC HARP": ("HALO LEAD", "UPRIGHT"),
    "CANDY PLUCK": ("GRID PULSE", "PING PLUCK"),
}


def put_signature(L):
    from signature import signature
    new = {q["name"]: q for q in signature()}
    names = [q["name"] for q in L]
    for out, (inn, _) in SIGNATURE.items():
        if out not in names or inn not in new:
            raise SystemExit(f"bank50: signature swap {out} -> {inn}: not found")
    L = [q for q in L if q["name"] not in SIGNATURE]
    for out, (inn, _) in SIGNATURE.items():
        q = new[inn]
        last = max((i for i, x in enumerate(L) if x["cat"] == q["cat"]), default=len(L) - 1)
        L.insert(last + 1, q)
    return L


# ===================================================================================================== ROUND 6 (22 Dec 2026)
# Every knob earns its place. Each preset's four knobs were rendered across their travel (work file r6/audit.py: a held note or
# chord, each knob at 0, 1/4, 1/2, 3/4 and 1 with the others at rest) and the ones that did too little or swung the loudness were
# fitted; presets_knobfit.json carries the result, as presets_bank45_levels.json carries the loudness fit:
#   "widen": f   the knob's LIN targets (and any target that starts above the knob's rest) reach f times as far; a LIN target
#                that is already under way at the rest position has its base moved back by as much, so the preset sounds the same
#                with its knobs at rest and only the travel either side grows. STEP targets (the glitch at the top) are left alone,
#                and so are targets under way at rest on anything but a module's own parameter (a matrix row, an effect, the envelope
#                or the LFOs: their sum at rest is not a plain one).
#   "add": [[dst, depth, start, end, curve], ...]   (round 7) targets shaped by hand for knobs the two rules above could not fix;
#                start "rest" is the knob's rest position, so they leave the rest sound alone; "ROW main" is the preset's strongest
#                module row (its own connection), its depth taking that row's sign
#   "level": [lo, hi]   dB to add at the knob's 0 and at its top (against the rest position), by AMP.LEVEL targets either side of
#                the rest position, so the knob no longer swings the loudness; the level at rest stays as the loudness fit set it
KNOBFIT = __import__("pathlib").Path(__file__).with_name("presets_knobfit.json")


def _kf_base(q, dst):
    """(get, set) for the value a knob target adds to, or None where the bank does not hold it"""
    if dst.startswith("ROW "):
        n = int(dst[4:])
        if n <= 12:
            if n > len(q["matrix"]): return None
            r = q["matrix"][n - 1]
            return (lambda: r[2], lambda v: r.__setitem__(2, v), (-1.27, 1.27))
        tg = q.get("lfo_tgt") or []
        j = n - 13
        if j >= len(tg) or not tg[j]: return None
        def put(v, j=j):
            tg[j] = (tg[j][0], v)
        return (lambda: tg[j][1], put, (-1.27, 1.27))
    pre, _, par = dst.partition(".")
    box = {"LFO": q.get("lfo"), "AMP": q.get("amp"), "SRC": q["p"].get("SRC"), "SHP": q["p"].get("SHP"), "MOD A": q["p"].get("MODA"),
           "MOD B": q["p"].get("MODB"), "FX 1": q["p"].get("FX1"), "FX 2": q["p"].get("FX2")}.get(pre)
    if box is None or not isinstance(box.get(par), (int, float)): return None
    return (lambda: box[par], lambda v: box.__setitem__(par, v), (0.0, 1.0))


def _touch(q, tr):
    """round 8: how a preset answers playing harder. "vel": the amp's VEL AMT, the level moved so a note at velocity 0.75 (the
    usual playing strength, and the phrases the loudness fit measured) plays as loud as before; "row": [dest, amount] a VELO row
    on the tone, its parameter's base moved back by 0.75 x amount so a note at 0.75 sounds as before"""
    amp = q["amp"]
    if "vel" in tr:
        a, b = amp.get("VEL AMT", 0.0), tr["vel"]
        amp["VEL AMT"] = b
        amp["LEVEL"] = round(min(1.0, amp["LEVEL"] * ((1 - 0.25 * a) / (1 - 0.25 * b)) ** 0.5), 4)   # (gain = LEVEL^2 x (1 - va + va x vel))
    if "db" in tr:                      # the measured trim that brings a note at 0.75 back to the loudness it had
        amp["LEVEL"] = round(min(1.0, amp["LEVEL"] * 10 ** (tr["db"] / 40)), 4)
    if "row" in tr and len(q["matrix"]) < 12:
        dst, amt = tr["row"]
        b = _kf_base(q, dst)
        if b is not None and dst.startswith(("SRC.", "SHP.")):
            get, put, (lo, hi) = b
            nb = get() - 0.75 * amt
            if lo <= nb <= hi:
                put(round(nb, 4))
                q["matrix"].append(["VELO", dst, amt])


def knob_fit(q, fit):
    f = fit.get(q["name"])
    if not f:
        return q
    if "touch" in f:
        _touch(q, f["touch"])
        f = {k: v for k, v in f.items() if k != "touch"}
    q["mtgt"] = [list(t) for t in q["mtgt"]]
    for ks, rule in f.items():
        k = int(ks)
        m = q["macros"][k - 1]
        if "widen" in rule:
            g = rule["widen"]
            for t in q["mtgt"]:
                _, dst, d, s, e, cv = t
                if t[0] != k or cv == "STEP":
                    continue
                nd = max(-1.27, min(1.27, d * g))
                if m <= s:                      # not under way at rest: the rest sound does not move
                    t[2] = round(nd, 3)
                    continue
                if cv != "LIN" or not dst.startswith(("SRC.", "SHP.", "MOD A.", "MOD B.")) or dst.endswith("AMT"):   # (only the modules' own 0..1 parameters, not the bipolar AMTs: a row's depth, the effects' sends and the envelope and LFO times are not plain sums at rest)
                    continue
                b = _kf_base(q, dst)
                if b is None:
                    continue
                get, put, (lo, hi) = b
                nb = get() - (nd - d) * min(1.0, (m - s) / max(e - s, 1e-6))
                if lo <= nb <= hi:
                    put(round(nb, 4))
                    t[2] = round(nd, 3)
        for dst, d, s, e, cv in rule.get("add", []):   # (round 7: targets added by hand; "rest" = the knob's rest position, so nothing moves at rest)
            if dst == "ROW main":       # the preset's own strongest modulator row (a module's, A or B)
                rows = [(abs(r[2]), i) for i, r in enumerate(q["matrix"]) if r[0][:2] in ("A ", "B ")]
                if not rows:
                    continue
                i = max(rows)[1]
                dst, d = f"ROW {i + 1}", d if q["matrix"][i][2] >= 0 else -d
            s = m if s == "rest" else s
            if sum(1 for t in q["mtgt"] if t[0] == k) < 8 and s < e:
                q["mtgt"].append([k, dst, d, round(s, 3), e, cv])
        if "level" in rule:             # after the loudness fit, so q["amp"]["LEVEL"] is the level the preset plays at
            lev = q["amp"]["LEVEL"]
            lo, hi = rule["level"]          # dB at the knob's 0 and its top, against its rest position
            if lo:
                base = min(1.0, lev * 10 ** (lo / 40))       # (LEVEL is a squared gain: 40 log10)
                q["amp"]["LEVEL"] = round(base, 4)
                q["mtgt"].append([k, "AMP.LEVEL", round(lev - base, 3), 0.0, round(m, 3), "LIN"])
            if hi and m < 1:
                q["mtgt"].append([k, "AMP.LEVEL", round(lev * 10 ** (hi / 40) - lev, 3), round(m, 3), 1.0, "LIN"])
    return q
