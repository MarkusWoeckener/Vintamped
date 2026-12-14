#!/usr/bin/env python3
"""EF86 pentode law fit to the Philips EF86 data sheet (4.4.1956).

Same law as the EL84 (src/dsp/circuits/poweramps/EL84DataSheet.h), all voltages
relative to the cathode:
  E   = Vg1 + Vg2/mu + c,  Es = s*ln(1+exp(E/s))
  Ik  = G*Es^ex
  kn  = (2/pi)*atan(Va/kvb)
  Ia  = Ik*(1-r0)*kn*(1+Va/Vl)
  Ig2 = Ik*(r0 + kd*(1-r0)*(1-kn))
mu is the printed mu g2g1 = 38 (fixed).

Targets (ef86_data.json):
  - typical point (Ia, Ig2, S, Ri),
  - the two pentode RC-amplifier tables: cathode current and small-signal gain,
    solved as the printed circuit (Ra, Rg2, Rk; g2 and cathode decoupled; load
    Ra || Rg1' of the next stage),
  - the three triode-connected RC tables (g2 strapped to the anode): Ia and gain.

Run: python3 fit.py  (writes fit_params.json and prints the residual table).
"""
import json
import math
import os

import numpy as np
from scipy.optimize import least_squares, brentq

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = json.load(open(os.path.join(HERE, "ef86_data.json")))
MU = 38.0
NAMES = ["G", "ex", "s", "r0", "kvb", "Vl", "c", "kd"]


def law(p, vg, vs, va):
    G, ex, s, r0, kvb, Vl, c, kd = p
    e = vg + vs / MU + c
    z = e / s
    es = e if z > 30 else s * math.log1p(math.exp(z))
    es = max(es, 1e-30)
    ik = G * es ** ex
    vap = max(va, 0.0)
    kn = 2 / math.pi * math.atan(vap / kvb)
    ia = ik * (1 - r0) * kn * (1 + vap / Vl)
    ig2 = ik * (r0 + kd * (1 - r0) * (1 - kn))
    return ia, ig2


def d(f, x, h):
    return (f(x + h) - f(x - h)) / (2 * h)


def pentode_stage(p, vb, ra, rg2, rk):
    """DC point of the printed RC stage: unknowns Vk (cathode), Va, Vg2 (to ground)."""
    def solve_for_vk(vk):
        # inner: given vk, solve va and vg2 by fixed-point / 2D Newton
        va, vs = vb * 0.4, vb * 0.45
        for _ in range(200):
            ia, ig2 = law(p, -vk, vs - vk, va - vk)
            fa = va - (vb - ia * ra)
            fs = vs - (vb - ig2 * rg2)
            h = 1e-4
            j = np.zeros((2, 2))
            for k, (dva, dvs) in enumerate(((h, 0), (0, h))):
                ia2, ig22 = law(p, -vk, vs + dvs - vk, va + dva - vk)
                j[0, k] = ((va + dva) - (vb - ia2 * ra) - fa) / h
                j[1, k] = ((vs + dvs) - (vb - ig22 * rg2) - fs) / h
            dx = np.linalg.solve(j, [fa, fs])
            va -= dx[0]; vs -= dx[1]
            va = min(max(va, 0.5), vb); vs = min(max(vs, 0.5), vb)
            if abs(dx[0]) + abs(dx[1]) < 1e-9:
                break
        ia, ig2 = law(p, -vk, vs - vk, va - vk)
        return ia, ig2, va, vs

    def res(vk):
        ia, ig2, _, _ = solve_for_vk(vk)
        return (ia + ig2) * rk - vk
    vk = brentq(res, 1e-4, 20.0, xtol=1e-10)
    ia, ig2, va, vs = solve_for_vk(vk)
    return ia, ig2, va, vs, vk


def pentode_gain(p, va, vs, vk, load):
    gm = d(lambda x: law(p, x, vs - vk, va - vk)[0], -vk, 1e-4)
    ga = d(lambda x: law(p, -vk, vs - vk, x)[0], va - vk, 1e-3)
    return gm / (1 / load + ga)


def triode_stage(p, vb, ra, rk):
    def ik_of(vg, va):
        ia, ig2 = law(p, vg, va, va)
        return ia + ig2

    def res(vk):
        va = brentq(lambda v: v - (vb - ik_of(-vk, v - vk) * ra), 0.1, vb)
        return ik_of(-vk, va - vk) * rk - vk, va
    vk = brentq(lambda x: res(x)[0], 1e-4, 30.0, xtol=1e-10)
    va = res(vk)[1]
    return ik_of(-vk, va - vk), va, vk


def triode_gain(p, va, vk, load, rk):
    # g2 strapped: dIk/dVg and dIk/dVa with Vg2 = Va; cathode bypassed on the sheet (gain at small input)
    gm = d(lambda x: sum(law(p, x, va - vk, va - vk)), -vk, 1e-4)
    ga = d(lambda x: sum(law(p, -vk, x, x)), va - vk, 1e-3)
    return gm / (1 / load + ga)


def evaluate(p):
    rows = []
    t = DATA["typical"]
    ia, ig2 = law(p, t["vg1"], t["vg2"], t["va"])
    s = d(lambda x: law(p, x, t["vg2"], t["va"])[0], t["vg1"], 1e-4)
    ga = d(lambda x: law(p, t["vg1"], t["vg2"], x)[0], t["va"], 1e-3)
    rows.append(("typ Ia mA", t["ia_mA"], ia * 1e3, 6.0))
    rows.append(("typ Ig2 mA", t["ig2_mA"], ig2 * 1e3, 3.0))
    rows.append(("typ S mA/V", t["s_mA_per_V"], s * 1e3, 3.0))
    rows.append(("typ Ri Mohm", t["ri_Mohm"], 1e-6 / ga, 0.5))
    for tab in DATA["rc_pentode"]["tables"]:
        for r in tab["rows"]:
            if "excluded" in r:
                continue
            ia, ig2, va, vs, vk = pentode_stage(p, r["vb"], tab["ra"], r["rg2"], r["rk"])
            load = 1 / (1 / tab["ra"] + 1 / tab["rg1_next"])
            g = pentode_gain(p, va, vs, vk, load)
            rows.append((f"pent Ra{tab['ra']//1000}k Vb{r['vb']} Ik mA", r["ik_mA"], (ia + ig2) * 1e3, 4.0))
            rows.append((f"pent Ra{tab['ra']//1000}k Vb{r['vb']} gain", r["gain"], g, 2.0))
    for q in DATA["anode_family_vg2_140"]["points"]:
        ia, _ = law(p, q["vg1"], 140.0, q["va"])
        rows.append((f"fam Vg1={q['vg1']} Va={q['va']} Ia mA", q["ia_mA"], ia * 1e3, 1.5))
    for tab in DATA["rc_triode"]["tables"]:
        for r in tab["rows"]:
            ik, va, vk = triode_stage(p, r["vb"], tab["ra"], tab["rk"])
            load = 1 / (1 / tab["ra"] + 1 / tab["rg1_next"])
            g = triode_gain(p, va, vk, load, tab["rk"])
            rows.append((f"tri Ra{tab['ra']//1000}k Vb{r['vb']} Ia mA", r["ia_mA"], ik * 1e3, 2.0))
            rows.append((f"tri Ra{tab['ra']//1000}k Vb{r['vb']} gain", r["gain"], g, 1.0))
    return rows


def residuals(x):
    p = list(x)
    try:
        rows = evaluate(p)
    except Exception:
        return np.full(64, 10.0)
    return np.array([w * (m - s) / s for (_, s, m, w) in rows])


def main():
    starts = [
        [1.2e-3, 1.45, 0.8, 0.17, 12.0, 7000.0, 0.5, 1.0],
        [0.8e-3, 1.6, 1.2, 0.15, 20.0, 5000.0, 0.0, 1.0],
    ]
    lo = [1e-5, 1.0, 0.05, 0.02, 0.5, 500.0, -3.0, 0.0]
    hi = [1e-1, 2.5, 5.0, 0.5, 80.0, 1e5, 3.0, 2.0]
    best = None
    for x0 in starts:
        r = least_squares(residuals, x0, bounds=(lo, hi), x_scale="jac", max_nfev=3000)
        if best is None or r.cost < best.cost:
            best = r
    p = list(best.x)
    json.dump(dict(zip(NAMES, p), mu=MU), open(os.path.join(HERE, "fit_params.json"), "w"), indent=2)
    print("params:", dict(zip(NAMES, p)))
    print(f"{'point':38s} {'sheet':>8s} {'model':>8s} {'err %':>7s}")
    for name, s, m, _ in evaluate(p):
        print(f"{name:38s} {s:8.3f} {m:8.3f} {100 * (m - s) / s:7.1f}")


if __name__ == "__main__":
    main()
