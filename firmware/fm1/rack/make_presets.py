#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0
# FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
"""Writes presets.h for the FM1 Rack firmware from the FM-1's factory presets' engine calls
(firmware/tests/presets-fm1-calls.json, written by fm1_presets.py from the page's presets and presets_fm1.py).

  python3 make_presets.py          (from this folder; presets.h is committed, so only after the presets change)
  python3 make_presets.py --full   presets_full.h: the same presets' own calls, whole, for rack_host's check

Every preset whose modules the Lite firmware has (no Elements, Warps, Marbles) is kept. INIT is stored
whole; each other preset as what it changes from INIT (its six modules, then every call whose value differs), as
the benchmark's cases.h, which bench_host checked gives the same sound sample for sample. Parameter ranges
(set_meta) depend only on the module in a slot (slots 6-8: on the slot), so they are stored once per module in
META, not per preset; the loader applies them for the modules a preset has. The calls are packed as
bytes (an op, its small numbers as signed bytes, its values as 32-bit floats) to keep the flash small."""
import json
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE.parent.parent / "tests" / "presets-fm1-calls.json"
LITE_OUT = {3, 11, 22}   # Elements, Warps, Marbles (2.48: no Clouds either: a saved Clouds slot loads empty)

# op: (code, small ints, floats)
OPS = {"set_module": (1, 2, 0), "set_param": (2, 2, 1), "set_meta": (3, 2, 3), "set_route": (4, 4, 2),
       "set_macro": (5, 1, 1), "set_master": (6, 0, 1), "set_master_fx": (7, 0, 4), "set_legato": (8, 0, 1),
       "set_vintage": (9, 0, 1), "set_ext_slew": (10, 1, 1), "set_tune": (11, 1, 1),
       "set_macro_target": (12, 8, 0)}      # (the knob layer: k, entry, slot, param, depth %, start %, end %, curve: all small numbers)
KEYLEN = {"set_module": 1, "set_param": 2, "set_meta": 2, "set_route": 1, "set_macro": 1, "set_master": 0,
          "set_master_fx": 0, "set_legato": 0, "set_vintage": 0, "set_ext_slew": 1, "set_tune": 1, "set_macro_target": 2}
MOD_SLOTS = (0, 1, 2, 3, 4, 5, 9)   # the module slots (round 3: 9 is FX 3, the rack's reverb; 6-8 are AMP, GLO, LFO)
CATS = ["INIT", "BASS", "LEAD", "PAD", "KEYS", "FX", "OTHER"]


def differs(init, k, c):
    """(13 Dec 2026) whether a preset must store call c: it differs from INIT's. A module parameter (slots 0-5) that INIT never
    sets is 0 after the load's rk_init (base_ cleared), so a 0 there is left out too: rack_host's check 1 compares the packed
    load with the full calls sample by sample. (The OSC's parameters, AMP 24-30, start from osc_defaults, not 0: kept.)"""
    if k in init:
        return init[k] != c
    return not (c[0] == "set_param" and int(c[1]) in MOD_SLOTS and float(c[3]) == 0.0)


def final_state(calls):
    st = {}
    for c in calls:
        if c[0] == "set_hw" or (c[0] == "set_tune" and c[2] == 0):
            continue
        k = (c[0], *c[1:1 + KEYLEN[c[0]]])
        st.pop(k, None)
        st[k] = c
    return st


FLOATS = []                                     # (update 44) every float the presets use, once: the ops hold a byte
FIDX = {}                                       # each (bit for bit the same number: lossless; 164 of them, 3,191 uses)


def fidx(v):
    k = struct.pack("<f", float(v))
    if k not in FIDX:
        FIDX[k] = len(FLOATS)
        FLOATS.append(k)
    return FIDX[k]


def pack(c):
    code, ni, nf = OPS[c[0]]
    a = c[1:]
    if c[0] == "set_route":                     # i, src, slot, param, amount, via
        ints, fl = [a[0], a[1], a[2], a[3]], [a[4], a[5]]
    elif c[0] == "set_module":
        ints, fl = [a[0], a[1]], []
    else:
        ints, fl = list(a[:ni]), list(a[ni:ni + nf])
    for v in ints:
        if not -128 <= int(v) <= 127:
            raise SystemExit(f"make_presets: {c} has a small number out of range")
    return bytes([code, *(int(v) & 0xFF for v in ints), *(fidx(v) for v in fl)])


def category(name, p=None):
    if p is not None and p.get("fm1", {}).get("cat"):      # update 11: a preset may name its category (the granular batch: no prefix)
        return p["fm1"]["cat"]
    pre = name.split(" ")[0]
    return {"BS": "BASS", "LD": "LEAD", "PD": "PAD", "CH": "KEYS", "FX": "FX", "INIT": "INIT"}.get(pre, "OTHER")


def meta_table(data):
    """(module id, or 100 + slot for slots 6-8) -> {param: (lo, hi, span)}; checks it is the same in every preset"""
    tab = {}
    for p in data:
        mods = {}
        for c in p["calls"]:
            if c[0] == "set_module":
                mods[c[1]] = c[2]
            elif c[0] == "set_meta":
                key = mods.get(c[1], 0) if c[1] in MOD_SLOTS else 100 + c[1]
                v = tuple(c[3:6])
                if tab.setdefault(key, {}).setdefault(c[2], v) != v:
                    raise SystemExit(f"make_presets: {key} param {c[2]} has two ranges")
    return tab


def full(keep):
    """presets_full.h: each preset's own calls (after INIT's, as the page loads a preset), unpacked"""
    fn = {k: v[0] for k, v in OPS.items()}
    out = ["// SPDX-License-Identifier: GPL-3.0", "/* Generated by make_presets.py --full: each kept preset's own calls, for rack_host.c. */", ""]
    rows = []
    for p in keep:
        ident = "FULL_" + "".join(ch if ch.isalnum() else "_" for ch in p["name"])
        out.append(f"static const full_op_t {ident}[] = {{")
        for c in p["calls"]:
            if c[0] == "set_hw":
                continue
            if c[0] == "set_meta":
                o = (13, c[1], c[2], 0, 0, c[3], c[4], c[5], 0)
            elif c[0] == "set_route":
                o = (4, c[1], c[2], c[3], c[4], c[5], c[6], 0, 0)
            elif c[0] == "set_master_fx":
                o = (7, 0, 0, 0, 0, *c[1:5])
            elif c[0] == "set_module":
                o = (1, c[1], c[2], 0, 0, 0, 0, 0, 0)
            elif c[0] == "set_param":
                o = (2, c[1], c[2], 0, 0, c[3], 0, 0, 0)
            elif c[0] == "set_macro_target":
                o = (12, c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8])
            elif c[0] in ("set_macro", "set_ext_slew", "set_tune"):
                o = (fn[c[0]], c[1], 0, 0, 0, c[2], 0, 0, 0)
            else:
                o = (fn[c[0]], 0, 0, 0, 0, c[1], 0, 0, 0)
            out.append("    {%d, %d, %d, %d, %d, %rf, %rf, %rf, %rf}," % (*o[:5], *(float(v) for v in o[5:])))
        out.append("};")
        rows.append(f"    {{{ident}, {sum(1 for c in p['calls'] if c[0] != 'set_hw')}}},")
    out += ["static const struct { const full_op_t *ops; int n; } FULL[] = {", *rows, "};", ""]
    (HERE / "presets_full.h").write_text("\n".join(out))
    print(f"presets_full.h: {len(keep)} presets")


def macro_test_header(init):
    """presets_macrotest.h: the knob-layer test preset (fm1_presets.py writes its calls) packed as a factory preset is, for
    rack_host's check 8. It is not in PRESETS, so the factory list and its numbers do not move; its floats must already be in PRESET_F."""
    f = SRC.with_name("presets-macrotest-calls.json")
    if not f.exists():
        return
    p = json.loads(f.read_text())[:1]
    migrate_filter(p)
    p = p[0]
    st = {k: c for k, c in final_state(p["calls"]).items() if c[0] != "set_meta"}
    mods = {c[1]: c[2] for c in p["calls"] if c[0] == "set_module"}
    ops = [["set_module", s, mods.get(s, 0)] for s in MOD_SLOTS] + [c for k, c in st.items() if c[0] != "set_module" and differs(init, k, c)]
    n = len(FLOATS)
    blob = b"".join(pack(c) for c in ops)
    if len(FLOATS) != n:
        raise SystemExit("make_presets: the test preset has a number PRESET_F lacks")
    out = ["// SPDX-License-Identifier: GPL-3.0", "/* Generated by make_presets.py: the knob-layer test preset, packed as presets.h packs a factory preset (rack_host check 8). */",
           f"static const uint8_t MACRO_TEST_OPS[{len(blob)}] = {{"]
    for i in range(0, len(blob), 24):
        out.append("    " + ", ".join(f"0x{b:02X}" for b in blob[i:i + 24]) + ",")
    out += ["};", f"#define MACRO_TEST_MODE {int(p['mode'])}", f"#define MACRO_TEST_VOICES {int(p['voices'])}", ""]
    (HERE / "presets_macrotest.h").write_text("\n".join(out))
    print(f"presets_macrotest.h: {len(blob)} bytes")


OSC_KEYS = ["WAVE", "OCTAVE", "SEMI", "FINE", "PW", "OSC LVL", "MAIN LVL"]   # AMP's parameters 24-30 (engine/rack.cc)


FLT_SLOT, FLT_P0 = 7, 8      # (update 26) the filter, always in the chain, sits on GLO's parameters 8-22 (SWEEP: 23); engine/rack.cc FLT_*
MT_ROW = 9                   # a knob target's slot of 9 means a matrix row's depth, not a slot


def migrate_filter(data):
    """The filter is no module of the shaper slot any more: a preset that had it there (module 12 in slot 1) gets it as GLO's
    parameters 8-22, in its set_param, set_meta, set_route and set_macro_target calls; the shaper slot is then empty. Rings and
    empty shapers are untouched (the filter then stays open: its default, transparent)."""
    for p in data:
        if not any(c[0] == "set_module" and c[1] == 1 and c[2] == 12 for c in p["calls"]):
            continue
        out = []
        for c in p["calls"]:
            c = list(c)
            if c[0] == "set_module" and c[1] == 1:
                c[2] = 0
            elif c[0] in ("set_param", "set_meta") and c[1] == 1:
                c[1], c[2] = FLT_SLOT, c[2] + FLT_P0
            elif c[0] == "set_route" and c[3] == 1:
                c[3], c[4] = FLT_SLOT, c[4] + FLT_P0
            elif c[0] == "set_macro_target" and c[3] == 1:
                c[3], c[4] = FLT_SLOT, c[4] + FLT_P0
            out.append(c)
        p["calls"] = out


def add_osc(data):
    """the firmware's OSC (the page has none): a preset's "osc" as set_param calls on AMP (slot 6), 24-30"""
    for p in data:
        for k, v in p.get("fm1", {}).get("osc", {}).items():
            p["calls"].append(["set_param", 6, 24 + OSC_KEYS.index(k), float(v)])


def main():
    global CAP
    data = json.loads(SRC.read_text())
    add_osc(data)
    migrate_filter(data)
    CAP = {p["name"]: p["fm1"]["fm1_voices"] for p in data if p.get("fm1", {}).get("fm1_voices")}
    meta = meta_table(data)
    from func_def import FUNC_ID, func_meta     # FUNC: the firmware's own module: its ranges as func_def has them
    # 21 Nov 2026 (GATE PATTERN): the lists that gained GATE 1 / GATE 2 have wider ranges than the page's data (tests/presets-fm1-calls.json)
    # gives them: FUNC's TRIG lists, LFO RETRIG 1-3 (OFF, KEY, GATE 1, GATE 2), PEAKS' and TIDES' GATE (+ 2). No preset uses the new values.
    meta[FUNC_ID] = func_meta()
    from wave_def import WAVE_ID, wave_meta     # 2.48: WAVE, the wavetable source: its ranges as wave_def has them
    meta[WAVE_ID] = wave_meta()
    for lp in (3, 7, 11):
        meta[108][lp] = (0, 3, 3)
    for m, i in ((20, 3), (21, 6)):             # (PEAKS, TIDES: only when a preset uses the module; the bank of 50 uses no PEAKS)
        if m in meta:
            meta[m][i] = (0, 7, 7)
    byname = {p["name"]: p for p in data}
    init = final_state(byname["INIT"]["calls"])
    keep = [p for p in data if not any(c[0] == "set_module" and c[2] in LITE_OUT for c in p["calls"])]
    bk = lambda p: p.get("fm1", {}).get("bank") or 0
    keep.sort(key=lambda p: (p["name"] != "INIT", not bk(p), bk(p), 0 if bk(p) else CATS.index(category(p["name"], p)), data.index(p)))   # update 11: INIT, then the banks (update 15: bank 1, then bank 2, each in its own order), then the rest by category
    if "--full" in sys.argv:
        return full(keep)
    blob, table = bytearray(), []
    for p in keep:
        st = {k: c for k, c in final_state(p["calls"]).items() if c[0] != "set_meta"}
        if p["name"] == "INIT":
            ops = list(st.values())
        else:
            mods = {c[1]: c[2] for c in p["calls"] if c[0] == "set_module"}
            ops = [["set_module", s, mods.get(s, 0)] for s in MOD_SLOTS]
            ops += [c for k, c in st.items() if c[0] != "set_module" and differs(init, k, c)]
            missing = [k for k in init if k not in st and k[0] not in ("set_module", "set_meta")]
            if missing:
                raise SystemExit(f"make_presets: {p['name']} leaves {missing[:3]} as INIT has them")
        at = len(blob)
        for c in ops:
            blob += pack(c)
        v = int(p["voices"])
        if p["name"] in CAP:                    # presets.json "fm1_voices": the FM-1's CPU allows fewer (benchmark)
            v = min(v, CAP[p["name"]])
        table.append((p["name"], category(p["name"], p), at, len(blob) - at, v, int(p.get("mode", 0))))
    out = ["// SPDX-License-Identifier: GPL-3.0", "/* Generated by make_presets.py from firmware/tests/presets-fm1-calls.json: do not edit. */",
           "/* PRESET_OPS: packed engine calls (app.c run_preset reads them); PRESETS: name, category, where. */", "",
           f"static const uint8_t PRESET_OPS[{len(blob)}] = {{"]
    for i in range(0, len(blob), 24):
        out.append("    " + ", ".join(f"0x{b:02X}" for b in blob[i:i + 24]) + ",")
    if len(FLOATS) > 256:
        raise SystemExit("make_presets: more than 256 different numbers: the ops' float index needs two bytes")
    out += ["};", "", f"/* PRESET_F: the {len(FLOATS)} numbers the ops point at (a byte each, update 44) */",
            f"static const float PRESET_F[{len(FLOATS)}] = {{"]
    for i in range(0, len(FLOATS), 6):
        out.append("    " + ", ".join(f"{struct.unpack('<f', k)[0]!r}f" for k in FLOATS[i:i + 6]) + ",")
    out += ["};", "", "static const rk_preset_t PRESETS[] = {"]
    for n, cat, at, ln, v, m in table:
        out.append(f'    {{"{n}", "{cat}", {at}, {ln}, {v}, {m}}},')
    out += ["};", f"#define NPRESETS {len(table)}", ""]
    # update 24: the bank is INIT and 45. MNAMES: each preset's four knob names (the home page's read-outs); OLD_TO_NEW: the old 125-preset bank's
    # numbers to the new ones, for the settings' preset and the user presets' base (a preset whose older source is gone maps to INIT)
    labs = [p.get("fm1", {}).get("mnames") or ["", "", "", ""] for p in keep]
    if any(len(l) > 9 for ls in labs for l in ls):
        raise SystemExit("make_presets: a knob name is longer than 9 characters")
    out += ["/* MNAMES: the four knob names of each factory preset (empty: the page names the knob by what it moves) */",
            f"static const char MNAMES[NPRESETS][4][10] = {{"]
    for p, ls in zip(keep, labs):
        out.append("    {" + ", ".join('"' + l + '"' for l in ls) + "},")
    out += ["};", ""]
    old = [n for n in (HERE / "presets_old_names.txt").read_text().split("\n") if n]
    new_of = {}
    for i, p in enumerate(keep):
        src = p.get("fm1", {}).get("src")
        if src and src != "new" and (src not in new_of or p["name"] == src):
            new_of[src] = i
    o2n = [0 if n == "INIT" else new_of.get(n, 0) for n in old]
    out += ["#define B45_NPRESETS 46   /* (13 Dec 2026) the size of the bank before this one (INIT and 45): saved settings and slots from it are moved on (app.c, save.c) */",
            f"#define OLD_NPRESETS {len(old)}",
            "/* OLD_TO_NEW: the number a preset of the old bank (update 23 and before) has in this one; 0 (INIT) where its sound is no longer in the bank */",
            f"static const uint8_t OLD_TO_NEW[{len(old)}] = {{"]
    for i in range(0, len(o2n), 20):
        out.append("    " + ", ".join(str(v) for v in o2n[i:i + 20]) + ",")
    out += ["};", ""]
    out += [

            "/* META: each module's parameter ranges (key: module id; 100 + slot for slots 6-8), as param, lo, hi (whole numbers; the span is hi - lo) */"]
    keys = sorted(meta)
    rows, idx = [], []
    for k in keys:
        idx.append((k, len(rows), len(meta[k])))
        for par, (lo, hi, sp) in sorted(meta[k].items()):
            # (2.42: META holds param, lo, hi as bytes: every range in the bank is a whole number from -128 to 127 and its span is hi - lo, so the span is not stored)
            assert float(lo) == int(lo) and float(hi) == int(hi) and -128 <= lo <= 127 and -128 <= hi <= 127 and float(sp) == float(hi) - float(lo), (k, par, lo, hi, sp)
            rows.append(f"    {{{par}, {int(lo)}, {int(hi)}}},")
    out += [f"static const rk_meta_t META[{len(rows)}] = {{", *rows, "};",
            "static const struct { uint8_t key; uint16_t at, n; } META_OF[] = {",
            *[f"    {{{k}, {a}, {n}}}," for k, a, n in idx], "};", f"#define NMETA_OF {len(idx)}", ""]
    (HERE / "presets.h").write_text("\n".join(out))
    print(f"presets.h: {len(table)} presets, {len(blob)} bytes of calls")
    macro_test_header(init)


if __name__ == "__main__":
    sys.exit(main())
