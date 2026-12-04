#!/usr/bin/env python3
# q30_cmp.py OLD_BIN NEW_BIN OUT.json : per preset, 6 notes, with / without drums: level, band, bandwidth and top-end differences of the 2.50 and the 2.51 render
import subprocess, sys, os, json, wave, numpy as np
from concurrent.futures import ThreadPoolExecutor
OLD, NEW, OUT = sys.argv[1:4]
names = subprocess.check_output([NEW, "--names"], text=True).splitlines()[1:]
TMP = "/tmp/q30cmp"; os.makedirs(TMP, exist_ok=True)
def wav(binp, n, N, D, tag):
    f = f"{TMP}/{tag}_{n.replace(' ','_')}_{N}_{D}.wav"
    subprocess.run([binp, "--wav", n.replace(" ", "_"), str(N), str(D), f, "4"], capture_output=True)
    w = wave.open(f); x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(np.float32) / 32768.0; w.close(); os.remove(f)
    return x.reshape(-1, 2).mean(axis=1)
def envdiff(a, b):
    sr = 44100; w = sr // 10; m = min(len(a), len(b)) // w * w
    ea = 20 * np.log10(np.sqrt(np.mean(a[:m].reshape(-1, w) ** 2, axis=1)) + 1e-9); eb = 20 * np.log10(np.sqrt(np.mean(b[:m].reshape(-1, w) ** 2, axis=1)) + 1e-9)
    k = ea > -35
    return float(np.max(np.abs((eb - ea)[k]))) if k.any() else 0.0
def an(a, b):
    a0, b0 = a, b
    sr = 44100; a = a[:int(2.5 * sr)]; b = b[:int(2.5 * sr)]; m = min(len(a), len(b)); a = a[:m]; b = b[:m]
    ra = 20 * np.log10(np.sqrt(np.mean(a ** 2)) + 1e-9); rb = 20 * np.log10(np.sqrt(np.mean(b ** 2)) + 1e-9)
    w = np.hanning(m); Xa = np.abs(np.fft.rfft(a * w)) ** 2; Xb = np.abs(np.fft.rfft(b * w)) ** 2; f = np.fft.rfftfreq(m, 1 / sr)
    edges = [100 * 2 ** (k / 3) for k in range(0, 21)]; edges = [e for e in edges if e < 14000]
    ba = np.array([10 * np.log10(Xa[(f >= x) & (f < y)].sum() + 1e-20) for x, y in zip(edges[:-1], edges[1:])])
    bb = np.array([10 * np.log10(Xb[(f >= x) & (f < y)].sum() + 1e-20) for x, y in zip(edges[:-1], edges[1:])])
    sig = ba > ba.max() - 40
    def roll(X, p):
        c = np.cumsum(X); return float(f[np.searchsorted(c, p * c[-1])])
    hi = lambda X, lo: 10 * np.log10(X[f >= lo].sum() + 1e-20)
    # the envelope: 100 ms windows of the first 3 s (from t = 0), the largest difference of those above -35 dB in the old one
    return dict(level=float(rb - ra), env=envdiff(a0, b0), band=float(np.max(np.abs((bb - ba)[sig]))), band_mean=float(np.mean(np.abs((bb - ba)[sig]))),
                roll99_a=roll(Xa, .99), roll99_b=roll(Xb, .99), roll999_a=roll(Xa, .999), roll999_b=roll(Xb, .999),
                hi12=float(hi(Xb, 12000) - hi(Xa, 12000)), hi16=float(hi(Xb, 16000) - hi(Xa, 16000)),
                hi16_rel_a=float(hi(Xa, 16000) - 10 * np.log10(Xa.sum())), hi16_rel_b=float(hi(Xb, 16000) - 10 * np.log10(Xb.sum())))
def one(j):
    n, N, D = j
    return "%s|%d|%d" % j, an(wav(OLD, n, N, D, "o"), wav(NEW, n, N, D, "n"))
jobs = [(n, N, D) for n in names for N in (4, 6) for D in (0, 1)]
res = {}
with ThreadPoolExecutor(2) as ex:
    for k, r in ex.map(one, jobs): res[k] = r
json.dump(res, open(OUT, "w"), indent=0)
