#!/usr/bin/env python3
# q30_shapes.py RENDER_PRESET OUTDIR (env NOTES=36,48,... LIS=list indices) : every Braids list entry (0-46) of the INIT preset, five notes, rendered with the 2.50 quality mask (511) and the 2.51 one (1023),
# compared: pitch of the strongest partial, third-octave band levels 100 Hz - 9 kHz, band above 12 kHz, overall RMS.
import subprocess, sys, os, struct, numpy as np, json
RP, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)
NOTES = [int(x) for x in os.environ.get('NOTES','36,48,60,72,84').split(',')]
LIS = [int(x) for x in os.environ.get('LIS','').split(',') if x] or list(range(47))
PAR = sys.argv[3:] 
def render(shape, note, q, tag):
    sc = f"{OUT}/s.txt"
    open(sc, "w").write(f"secs 2\nvoices 1\non 0.1 1.7 {note} 0.8\npar 0 0 {shape}\n" + "".join(f"par {p}\n" for p in PAR))
    wav = f"{OUT}/{tag}.wav"
    env = dict(os.environ, RP_Q=str(q))
    subprocess.run([RP, "INIT", sc, wav], env=env, capture_output=True)
    d = open(wav, "rb").read()
    x = np.frombuffer(d[44:], dtype="<f4").reshape(-1, 2)
    return x[:, 0]
def spec(x):
    seg = x[int(0.5 * 44100):int(1.6 * 44100)]
    w = np.hanning(len(seg)); X = np.abs(np.fft.rfft(seg * w)) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / 44100)
    return f, X
def bands(f, X):
    edges = [100 * 2 ** (k / 3) for k in range(0, 18)]  # 100 Hz .. ~ 6.4k
    edges = [e for e in edges if e < 9500] + [9500]
    out = []
    for a, b in zip(edges[:-1], edges[1:]):
        out.append(10 * np.log10(X[(f >= a) & (f < b)].sum() + 1e-20))
    return np.array(out), edges
res = {}
names = ["CSAW","MORPH","SAW_SQUARE","SINE_TRIANGLE","BUZZ","SQUARE_SUB","SAW_SUB","SQUARE_SYNC","SAW_SYNC","TRIPLE_SAW","TRIPLE_SQUARE","TRIPLE_TRIANGLE","TRIPLE_SINE","TRIPLE_RING_MOD","SAW_SWARM","SAW_COMB","TOY","DF_LP","DF_PK","DF_BP","DF_HP","VOSIM","VOWEL","VOWEL_FOF","HARMONICS","FM","FB_FM","CHAOTIC_FM","PLUCKED","BOWED","BLOWN","FLUTED","STRUCK_BELL","STRUCK_DRUM","KICK","CYMBAL","SNARE","WAVETABLES","WAVE_MAP","WAVE_LINE","WAVE_PARAPHONIC","FILTERED_NOISE","TWIN_PEAKS","CLOCKED_NOISE","GRANULAR","PARTICLE","DIGITAL_MOD","QMARK"]
BR_KEPT = [0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,25,27,0,21,17,22,13,12,3,14,44,37,38,39,40,16,46,16,44,46,46]
done = {}
for li in LIS:
    sh = BR_KEPT[li]
    if sh in done: res[li] = res[done[sh]]; continue
    done[sh] = li
    row = []
    for n in NOTES:
        a = render(li, n, 511, "a"); b = render(li, n, 1023, "b")
        fa, Xa = spec(a); fb, Xb = spec(b)
        ba, edges = bands(fa, Xa); bb, _ = bands(fb, Xb)
        ra = 20 * np.log10(np.sqrt(np.mean(a[22050:70000] ** 2)) + 1e-12); rb = 20 * np.log10(np.sqrt(np.mean(b[22050:70000] ** 2)) + 1e-12)
        pa = fa[np.argmax(Xa)]; pb = fb[np.argmax(Xb)]
        hi_a = 10 * np.log10(Xa[fa >= 12000].sum() + 1e-20); hi_b = 10 * np.log10(Xb[fb >= 12000].sum() + 1e-20)
        d = bb - ba
        sig = ba > ba.max() - 50   # bands that hold something
        row.append(dict(note=n, rms_a=ra, rms_b=rb, peak_a=float(pa), peak_b=float(pb), maxband=float(np.max(np.abs(d[sig]))) if sig.any() else 0.0, hi=float(hi_b - hi_a),
                        lo4k=float(np.max(np.abs(d[sig & (np.array(edges[:-1]) < 4000)]))) if (sig & (np.array(edges[:-1]) < 4000)).any() else 0.0))
    res[li] = row
for li in LIS:
    if li not in res: continue
    row = res[li]; sh = BR_KEPT[li]
    print("%2d (shape %2d %-16s) " % (li, sh, names[sh] if sh < len(names) else "?") + "  ".join("n%d d%.1f/%.1f pk %.0f>%.0f hi%+.0f" % (r["note"], r["rms_b"] - r["rms_a"], r["lo4k"], r["peak_a"], r["peak_b"], r["hi"]) for r in row))
json.dump(res, open(f"{OUT}/res.json", "w"), default=float)
