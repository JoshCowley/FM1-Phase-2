# SPDX-License-Identifier: GPL-3.0
"""Helpers for the factory bank of 50 (bank50.py): module parameter shorthands and the four-knob grammar.

Every preset has four knobs of 4 to 8 targets each (presets_bank45's grammar, "DEST depth start end curve", curves L SL F T S).
The bank follows the 2.49 tuning (FM1 Phase 2, presets revised from on-device feedback, 1 Dec 2026): each preset is darker and
quieter in its movement at rest than the older banks, and every knob opens the sound up from clean at 0, moves it musically
through the lower two thirds and reaches glitch, wash or crush only near the top. Rest positions are low (about 0.1 to 0.35)."""
import re

from presets_bank45 import newp
from presets_batch2 import CHO, LF
from presets_batch3 import FL, PK, TD
from presets_granular import REV, DLY

RND = ["RANDOM", "PITCH", 0.0]
_ARROW = {"AD_TIMB": "AD>TIMB", "AD_COLR": "AD>COLR", "AD_PTCH": "AD>PTCH", "AD_X": "AD>X", "AD_Y": "AD>Y", "ENV_TIMB": "ENV>TIMB",
          "ENV_MRPH": "ENV>MRPH", "ENV_FM": "ENV>FM"}


def _kw(kw):
    """keyword parameters: AD_TIMB is AD>TIMB, other underscores are spaces; AD VCA takes True or False"""
    out = {}
    for k, v in kw.items():
        k = _ARROW.get(k, k.replace("_", " "))
        if k in ("AD VCA", "INT EXC"):
            v = "ON" if v else "OFF"
        out[k] = v
    return out       # ROW @1 in every preset: K4's per-note pitch scatter


def DX(bank, idx):
    """Plaits' 6-op FM: bank 1 to 3 and the patch (0 to 31); HARMO picks the patch as six_op_engine.cc does (floor(h x 1.02 x 32))"""
    return {"MODEL": f"6OP FM {bank}", "HARMO": round((idx + 0.5) / 32.64, 4)}


def PL(model, harmo=0.5, timbre=0.5, morph=0.5, lpg=False, decay=0.5, colour=0.5, level=0.8, **kw):
    d = {"MODEL": model, "HARMO": harmo, "TIMBRE": timbre, "MORPH": morph, "LPG": "ON" if lpg else "OFF", "DECAY": decay,
         "COLOUR": colour, "LEVEL": level}
    if isinstance(model, dict):
        d.update(model)
        d["HARMO"] = model["HARMO"]
    d.update(_kw(kw))
    return d


def BR(model, timbre=0.5, color=0.5, drift=0.04, level=1.0, **kw):
    d = {"MODEL": model, "TIMBRE": timbre, "COLOR": color, "DRIFT": drift, "LEVEL": level}
    d.update(_kw(kw))
    return d


def WV(bank, x, y, drift=0.05, level=1.0, **kw):
    d = {"BANK": bank, "SCAN X": x, "MORPH Y": y, "DRIFT": drift, "LEVEL": level}
    d.update(_kw(kw))
    return d


def RG(model="STRING", struct=0.3, bright=0.45, damp=0.6, pos=0.3, excite=0.4, mix=1.0, spread=0.2, **kw):
    d = {"MODEL": model, "STRUCT": struct, "BRIGHT": bright, "DAMPING": damp, "POSITION": pos, "EXCITE": excite, "MIX": mix,
         "SPREAD": spread, "FINE": 0.0}
    d.update(_kw(kw))
    return d


# ------------------------------------------------------------------------------------------------ knob 2: movement
# each returns (knob targets, the six LFO routes, the LFO settings that differ from INIT's). ROW 13/14 follow LFO 1, 15/16 LFO 2,
# 17/18 LFO 3. INIT's LFOs are LFO 1 SINE 0.35 free, LFO 2 TRI 0.2 at 2 bars, LFO 3 DRIFT 0.5 free; the templates keep to them
# where the sound allows, since every setting that differs from INIT costs flash (ModFM1 has little left), and leave unused
# routes empty for the same reason.
def m_trem(tone, amp=0.03, pan=0.06):
    """tremolo and pan on LFO 1, a vibrato kept for the top on LFO 3"""
    k = "ROW 13 .45 0 1 L; ROW 14 .5 .1 1 L; LFO.RATE 1 .45 .2 1 L; ROW 17 .012 .55 1 SL"
    return k, [("AMP.LEVEL", amp), ("PAN", pan), None, None, ("PITCH", 0.0), None], {"RATE 1": 0.42, "SHAPE 3": "SINE", "RATE 3": 0.3}


def m_vib(tone, delay=0.1):
    """a vibrato that the knob fades in (LFO 3), a slow tone and pan wander on LFO 1"""
    k = f"ROW 17 .018 {delay} 1 SL; LFO.RATE 3 .3 .45 1 SL; ROW 13 .35 .1 1 L; ROW 14 .45 .2 1 L"
    return k, [(tone, 0.0), ("PAN", 0.04), None, None, ("PITCH", 0.0), None], {"RATE 1": 0.25, "SHAPE 3": "SINE", "RATE 3": 0.3}


def m_drift(tone, base=0.03):
    """pads: a random, slow tone wander (LFO 3, INIT's DRIFT shape) and a sine pan, deeper and quicker; the drift also reaches
    the pitch near the top"""
    k = "LFO.RATE 3 .35 .2 1 L; ROW 17 .4 .05 1 L; ROW 13 .45 .1 1 L; ROW 18 .008 .55 1 SL"
    return k, [("PAN", 0.08), None, None, None, (tone, base), ("PITCH", 0.0)], {"RATE 1": 0.12, "RATE 3": 0.2}


def m_rotor(chorus="FX 1"):
    """organs: the chorus as a rotor, slow to fast, with LFO 1 swinging the pan"""
    k = f"{chorus}.RATE .6 .2 1 SL; {chorus}.DEPTH .4 .1 1 L; LFO.RATE 1 .5 .2 1 L; ROW 14 .5 .1 1 L; ROW 13 .25 .3 1 L"
    return k, [("AMP.LEVEL", 0.0), ("PAN", 0.06), None, None, None, None], {}


def m_wah(cut="SHP.CUTOFF"):
    """filter presets: LFO 1 on the cutoff, faster and deeper, a vibrato late"""
    k = "LFO.RATE 1 .45 .2 1 L; ROW 13 .4 .05 1 L; ROW 14 .4 .1 1 L; ROW 17 .012 .55 1 SL"
    return k, [(cut, 0.0), ("PAN", 0.05), None, None, ("PITCH", 0.0), None], {"RATE 1": 0.3, "SHAPE 3": "SINE", "RATE 3": 0.3}


# ------------------------------------------------------------------------------------------------ knob 3: space
def space(slots, rel=0.3):
    """the effects' mixes from dry, the last effect's tail (feedback or size) late, the release"""
    fx = [(nm, slots.get(key)) for key, nm in (("FX1", "FX 1"), ("FX2", "FX 2")) if slots.get(key) in ("CHORUS", "REVERB", "DELAY")]
    out = [f"{nm}.MIX {'.35' if m == 'REVERB' else '.3'} 0 1 L" for nm, m in fx]
    if fx:
        nm, m = fx[-1]
        out.append({"CHORUS": f"{nm}.FEEDBACK .45 .65 1 SL", "REVERB": f"{nm}.SIZE .3 .3 1 L", "DELAY": f"{nm}.FEEDBACK .4 .6 1 SL"}[m])
    out.append(f"AMP.RELEASE {rel} .55 1 S")
    if len(out) < 4:
        out.append("AMP.SPREAD .3 .3 1 L")
    return "; ".join(out)


# ------------------------------------------------------------------------------------------------ knob 4: grit
def grit(slots, extra=()):
    """the per-note pitch scatter (ROW @1) late, one crush or age for the source, one drive for the shaper"""
    src, shp = slots.get("SRC"), slots.get("SHP")
    out = ["ROW @1 .05 .7 1 SL"]
    pad = []
    if src == "BRAIDS":
        out.append("SRC.BITS -.5 .8 1 T")
        pad.append("SRC.DRIFT .4 .3 1 L")
    elif src == "WAVE":
        out.append("SRC.BITS -.4 .8 1 T")
        pad.append("SRC.DRIFT .4 .3 1 L")
    elif src == "PLAITS":
        out.append("AMP.VINTAGE .8 0 1 L")
    if shp == "FILTER":
        out.append("SHP.DRIVE .5 0 1 L")
        pad.append("SHP.RESO .25 .4 1 L")
    elif shp == "RINGS":
        out.append("SHP.STRUCT .3 .2 1 L")
        pad.append("SHP.FINE .15 .6 1 SL")
    out += list(extra)
    for t in pad + ["AMP.SPREAD .3 .4 1 L", "AMP.DETUNE .3 .4 1 L"]:
        if len(out) >= 4:
            break
        out.append(t)
    return "; ".join(out[:8])


SPACE_TXT = "Close and nearly dry at 0; the effects open through the middle, and past 60% the tail feeds back and runs on into a wash."
GRIT_TXT = "Clean at 0; warmth and drive grow through the middle, and near the top a per-note pitch scatter and a crush break it up."
MOVE_TXT = {"trem": "Still at 0; a soft tremolo and pan grow with the speed, and the top is a fast, wide shimmer with a little vibrato.",
            "vib": "No vibrato at 0; a slow vibrato fades in and the tone wanders gently, quicker and deeper towards the top.",
            "drift": "A slow, even drift at 0; the tone and the stereo image wander further and faster, with a slight vibrato near the top.",
            "rotor": "A slow rotor at 0, speeding up through the middle; the top is a fast, spinning blur.",
            "wah": "Still at 0; the filter starts to sway, faster and deeper, and the top is a quick auto-wah with vibrato."}
MOVES = {"trem": m_trem, "vib": m_vib, "drift": m_drift, "rotor": m_rotor, "wah": m_wah}



FIX = {}   # per preset, after measuring (bank45_report): "x" scales each knob's depths, "late" moves each knob's targets' starts later


def retune(spec, x, late):
    """one knob's targets with their depths times x (kept within -1..1) and their starts moved late of the way to their ends"""
    if x == 1 and late == 0:
        return spec
    out = []
    for seg in (t.strip() for t in spec.split(";") if t.strip()):
        w = seg.split()
        dest, (d, a, b, c) = w[:-4], w[-4:]
        d = float(d) if dest[0].startswith("LFO.RATE") else max(-1.0, min(1.0, float(d) * x))   # (the LFO rate keeps its depth)
        a = float(a) + (float(b) - float(a)) * late
        out.append(" ".join(dest + [f"{d:.3g}", f"{a:.3g}", b, c]))
    return "; ".join(out)

def P(name, cat, slots, p, amp, tone, move, tone_lab="TONE", tone_txt="", move_arg=None, move_lab=None, move_txt=None,
      k2=None, space_k=None, space_lab="SPACE", space_txt=SPACE_TXT, grit_k=None, grit_extra=(), grit_lab="GRIT", grit_txt=GRIT_TXT,
      rows=(), lfo_tgt=None, lfo=None, macros=(0.3, 0.2, 0.25, 0.1), voices=6, level=0.5, motion="subtle", summary="", kind="",
      osc=None, rel=0.3):
    """one preset: tone is K1's targets (written per preset, the engine's own colour), move a movement template (m_*), the
    space and grit knobs follow the modules unless given"""
    if k2 is None:
        mk, mt, ml = MOVES[move](*(move_arg if isinstance(move_arg, tuple) else (move_arg,) if move_arg else ()))
        lfo_tgt = lfo_tgt or mt
        lfo = lfo or ml
        k2 = mk
        move_txt = move_txt or MOVE_TXT[move]
        move_lab = move_lab or {"trem": "TREMOLO", "vib": "VIBRATO", "drift": "DRIFT", "rotor": "ROTOR", "wah": "WAH"}[move]
    k = [(tone_lab, tone_txt, tone), (move_lab, move_txt, k2), (space_lab, space_txt, space_k or space(slots, rel)),
         (grit_lab, grit_txt, grit_k or grit(slots, grit_extra))]
    fx = FIX.get(name)
    if fx:
        k = [(lab, txt, retune(spec, fx.get("x", (1, 1, 1, 1))[i], fx.get("late", (0, 0, 0, 0))[i])) for i, (lab, txt, spec) in enumerate(k)]
    lt = list(lfo_tgt or []) + [None] * (6 - len(lfo_tgt or []))
    used = {int(m) for kk in k for m in re.findall(r"ROW (1[3-8])\b", kk[2])}
    for r in used:
        if lt[r - 13] is None:
            raise SystemExit(f"{name}: a knob moves ROW {r}, whose LFO route is empty")
    return newp(name, cat, slots, p, amp, k, lfo=dict(lfo or {"SHAPE 1": "SINE"}), lfo_tgt=lt, rows=[list(RND)] + [list(r) for r in rows],
                macros=macros, voices=voices, level=level, move=motion, summary=summary, kind=kind, osc=osc)
