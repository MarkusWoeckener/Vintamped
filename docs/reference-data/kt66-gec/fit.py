"""Fit of the KT66 law used in src/dsp/circuits/poweramps/TubeKT66.h to the GEC KT66 table values.

Law (voltages relative to cathode, one valve), the same as Tube6L6GC / Tube6V6GT:
  E   = vg + vs/mu ; Es = s*ln(1+exp(E/s)) ; Ik = G*Es^ex
  kn  = va'/sqrt(va'^2 + (kv*vs)^2), va' = 0.5*(va + sqrt(va^2 + 0.25))
  Ia  = Ik*(1-r0)*kn*(1+va/(kl*vs)) ; Ig2 = Ik*(1-(1-r0)*kn)
Triode-connected rows (screen tied to the anode) constrain the space current alone:
Ik(vg, vs = va) = Ia + Ig2, triode gm = dIk/dvg, triode rp = 1/(dIk/dva).
The tetrode push-pull row is simulated with an ideal transformer (script of ../6l6gc-sylvania).
Run: python3 fit.py  (writes fit_params.json and prints the residual table)
"""
import json, math
import numpy as np
from scipy.optimize import least_squares, brentq

D = json.load(open(__file__.replace('fit.py', 'data.json')))
NAMES = ["mu", "G", "ex", "s", "r0", "kv", "kl"]

def space(p, E):
    mu, G, ex, s = p[:4]
    z = E / s
    Es = s * (z + math.log1p(math.exp(-z)) if z > 0 else math.log1p(math.exp(z)))
    return G * Es ** ex

def law(p, vg, vs, va):
    mu, G, ex, s, r0, kv, kl = p
    Ik = space(p, vg + vs / mu)
    vap = 0.5 * (va + math.sqrt(va * va + 0.25))
    kn = vap / math.sqrt(vap * vap + (kv * vs) ** 2)
    ia = Ik * (1 - r0) * kn * (1 + va / (kl * vs))
    return ia, Ik - ia / (1 + va / (kl * vs))

N = 256
def push_pull(p, vb, vs, vg0, zpp, drive):
    ph = 2 * math.pi * (np.arange(N) + 0.5) / N
    s = np.sin(ph)
    i1 = np.empty(N); i2 = np.empty(N); g = np.empty(N)
    for k in range(N):
        g1 = vg0 + drive * s[k]; g2 = vg0 - drive * s[k]
        def f(v):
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
    h = 1e-3
    mu = p[0]
    for a in D["triode_zero_signal"]:
        add(f"triode {a['va']}/{a['vg']} Ik", space(p, a["vg"] + a["va"] / mu), a["ik"], 3.0)
    for a in D["triode_characteristic"]:
        E = a["vg"] + a["va"] / mu
        d = (space(p, E + h) - space(p, E - h)) / (2 * h)
        add(f"triode {a['va']}/{a['vg']} gm", d, a["gm"], 2.0)
        add(f"triode {a['va']}/{a['vg']} rp", 1 / (d / mu), a["rp"], 1.0)
    for a in D["tetrode_characteristic"]:
        gm = (law(p, a["vg"] + h, a["vs"], a["va"])[0] - law(p, a["vg"] - h, a["vs"], a["va"])[0]) / (2 * h)
        gp = (law(p, a["vg"], a["vs"], a["va"] + 1)[0] - law(p, a["vg"], a["vs"], a["va"] - 1)[0]) / 2
        tag = f"tetrode {a['va']}/{a['vs']}/{a['vg']}"
        add(tag + " gm", gm, a["gm"], 2.0)
        add(tag + " rp", 1 / gp, a["rp"], 0.7)
    for a in D["classAB1_pushpull_pair"]:
        ia, ig2 = law(p, a["vg"], a["vs"], a["va"])
        tag = f"AB1 {a['va']}/{a['vs']}/{a['vg']}"
        add(tag + " Ia0 pair", 2 * ia, a["ia0"], 4.0)
        add(tag + " Ig2 0 pair", 2 * ig2, a["ig2_0"], 0.7)
        P, iam, igm = push_pull(p, a["va_max"], a["vs_max"], a["vg_max"], a["load_pp"], a["drive"])
        add(tag + " P (8k)", P, a["power"], 3.0)
        add(tag + " Ia max-sig pair", iam, a["ia_max"], 1.5)
        add(tag + " Ig2 max-sig pair", igm, a["ig2_max"], 0.7)
    if report:
        for n, ref, m in rows:
            print(f"{n:34s} ref {ref:10.5g} model {m:10.5g} ({100*(m-ref)/ref:+6.1f} %)")
    return np.array(r)

p0 = np.array([8.0, 0.001, 1.5, 3.0, 0.06, 0.12, 8.0])
lo = [4, 1e-5, 1.0, 0.3, 0.0, 0.01, 1.0]; hi = [25, 0.05, 2.2, 10.0, 0.4, 0.6, 400.0]
res = least_squares(residuals, p0, bounds=(lo, hi), x_scale='jac', max_nfev=600)
p = res.x
print(dict(zip(NAMES, map(float, p))))
residuals(p, report=True)
json.dump({"params": dict(zip(NAMES, map(float, p))), "cost": float(res.cost)},
          open(__file__.replace('fit.py', 'fit_params.json'), 'w'), indent=2)
