"""Fit of the 6L6GC law used in src/dsp/circuits/poweramps/Tube6L6GC.h to Sylvania table values.

Law (voltages relative to cathode, one valve):
  E   = vg + vs/mu ; Es = s*ln(1+exp(E/s)) ; Ik = G*Es^ex
  kn  = va'/sqrt(va'^2 + (kv*vs)^2), va' = 0.5*(va + sqrt(va^2 + 0.25))
  Ia  = Ik*(1-r0)*kn*(1+va/(kl*vs)) ; Ig2 = Ik*(1-(1-r0)*kn)
Knee and anode slope scale with the screen voltage (Child-law scaling: with all
electrode voltages scaled by k, a beam tetrode's curves keep their shape and the
currents scale by k^1.5). The Deluxe Reverb runs the screens at ~410 V, outside
the RCA rows (180-285 V), so the knee must follow the screen voltage.
Run: python3 fit.py  (writes fit_params.json and prints the residual table)
"""
import json, math, sys
import numpy as np
from scipy.optimize import least_squares, brentq

D = json.load(open(__file__.replace('fit.py', 'data.json')))
NAMES = ["mu", "G", "ex", "s", "r0", "kv", "kl"]

def law(p, vg, vs, va):
    mu, G, ex, s, r0, kv, kl = p
    kvb = kv * vs; Vl = kl * vs
    E = vg + vs / mu
    z = E / s
    Es = s * (z + math.log1p(math.exp(-z)) if z > 0 else math.log1p(math.exp(z)))
    Ik = G * Es ** ex
    vap = 0.5 * (va + math.sqrt(va * va + 0.25))
    kn = vap / math.sqrt(vap * vap + kvb * kvb)
    ia = Ik * (1 - r0) * kn * (1 + va / Vl)
    ig2 = Ik * (1 - (1 - r0) * kn)
    return ia, ig2

N = 256
def single_ended(p, vb, vs, vg0, rl, drive):
    """Grid sine with peak |vg0|; ideal OT: va = vb - rl*(ia - mean ia)."""
    ph = 2 * math.pi * (np.arange(N) + 0.5) / N
    vg = vg0 + drive * np.sin(ph)
    mean = law(p, vg0, vs, vb)[0]
    for _ in range(40):
        ia = np.empty(N); ig = np.empty(N)
        for k in range(N):
            f = lambda i: i - law(p, vg[k], vs, vb - rl * (i - mean))[0]
            ia[k] = brentq(f, 0.0, 2.0)
            ig[k] = law(p, vg[k], vs, vb - rl * (ia[k] - mean))[1]
        nm = ia.mean()
        if abs(nm - mean) < 1e-9: break
        mean = nm
    vac = rl * (ia - ia.mean())
    return float(np.mean(vac ** 2) / rl), float(ia.mean()), float(ig.mean())

def push_pull(p, vb, vs, vg0, zpp, drive):
    """Two valves, grid drive peak |vg0| in antiphase; Vaa = zpp/2 (i1-i2), plates vb -+ Vaa/2."""
    ph = 2 * math.pi * (np.arange(N) + 0.5) / N
    s = np.sin(ph)
    i1 = np.empty(N); i2 = np.empty(N); g = np.empty(N)
    for k in range(N):
        g1 = vg0 + drive * s[k]; g2 = vg0 - drive * s[k]
        def f(v):  # v = Vaa
            a = law(p, g1, vs, vb - v / 2)[0]; b = law(p, g2, vs, vb + v / 2)[0]
            return v - zpp / 2 * (a - b)
        v = brentq(f, -2 * vb, 2 * vb)
        a, ga = law(p, g1, vs, vb - v / 2); b, gb = law(p, g2, vs, vb + v / 2)
        i1[k] = a; i2[k] = b; g[k] = ga + gb
    vaa = zpp / 2 * (i1 - i2)
    return float(np.mean(vaa ** 2) / zpp), float((i1 + i2).mean()), float(g.mean())

def residuals(p, report=False):
    r = []; rows = []
    def add(name, model, ref, w):
        r.append(w * (model - ref) / abs(ref)); rows.append((name, ref, model))
    for a in D["classA_single"]:
        ia, ig2 = law(p, a["vg"], a["vs"], a["va"])
        h = 1e-3
        gm = (law(p, a["vg"] + h, a["vs"], a["va"])[0] - law(p, a["vg"] - h, a["vs"], a["va"])[0]) / (2 * h)
        gp = (law(p, a["vg"], a["vs"], a["va"] + 1)[0] - law(p, a["vg"], a["vs"], a["va"] - 1)[0]) / 2
        tag = f"A {a['va']}/{a['vs']}/{a['vg']}"
        add(tag + " Ia", ia, a["ia"], 4.0)
        add(tag + " Ig2", ig2, a["ig2"], 1.5)
        add(tag + " gm", gm, a["gm"], 2.0)
        add(tag + " rp", 1 / gp, a["rp"], 0.5)
        if not report and len(r) and False: pass
        P, iam, igm = single_ended(p, a["va"], a["vs"], a["vg"], a["load"], a["drive"])
        add(tag + " P", P, a["power"], 1.5)
        add(tag + " Ia max-sig", iam, a["ia_max"], 1.0)
        add(tag + " Ig2 max-sig", igm, a["ig2_max"], 0.5)
    for a in D["classAB1_pushpull_pair"]:
        ia, ig2 = law(p, a["vg"], a["vs"], a["va"])
        w = a.get("weight", 1.0)
        tag = f"AB1 {a['va']}/{a['vs']}/{a['vg']}"
        add(tag + " Ia0 pair", 2 * ia, a["ia0"], w * 4.0)
        add(tag + " Ig2 0 pair", 2 * ig2, a["ig2_0"], w * 1.0)
        P, iam, igm = push_pull(p, a["va"], a["vs"], a["vg"], a["load_pp"], a["drive"])
        add(tag + " P", P, a["power"], w * 2.0)
        add(tag + " Ia max-sig pair", iam, a["ia_max"], w * 1.0)
        add(tag + " Ig2 max-sig pair", igm, a["ig2_max"], w * 0.7)
    if report:
        for n, ref, m in rows:
            print(f"{n:34s} ref {ref:10.5g} model {m:10.5g} ({100*(m-ref)/ref:+6.1f} %)")
    return np.array(r)

p0 = np.array([8.0, 0.002, 1.45, 2.0, 0.08, 0.13, 10.0])
lo = [5, 1e-5, 1.0, 0.3, 0.0, 0.01, 1.0]; hi = [25, 0.05, 2.2, 10.0, 0.4, 0.6, 400.0]
res = least_squares(residuals, p0, bounds=(lo, hi), x_scale='jac', max_nfev=400)
p = res.x
print(dict(zip(NAMES, p)))
residuals(p, report=True)
json.dump({"params": dict(zip(NAMES, map(float, p))), "cost": float(res.cost)},
          open(__file__.replace('fit.py', 'fit_params.json'), 'w'), indent=2)
