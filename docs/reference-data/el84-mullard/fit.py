"""EL84 law fit: Mullard EL84 Issue 1 (454-1..454-4) + Philips push-pull tables.

Issue #46 refit. Run from this directory: python3 fit.py  (numpy + scipy, ~1-2 min).
Writes fit_params.json; the constants go into
src/dsp/circuits/poweramps/EL84DataSheet.h.

Law (voltages relative to cathode, same as the C++ code):
  E   = Vg1 + Vg2/mu + c,  Es = s*ln(1+exp(E/s)),  Ik = G*Es^ex
  Vp  = 0.25*ln(1+exp(Va/0.25))           (smooth clamp of Va at 0 V)
  kn  = (2/pi)*atan(Vp/kvb)
  Ia  = Ik*(1-r0)*kn*(1+Vp/Vl)
  Ig2 = Ik*(r0 + kd*(1-r0)*(1-kn))

What the fit weighs (the maintainer's rule: table values are the reference, curve
families only shape the knee):
  - Mullard 454-1 table points, 454-2 push-pull quiescent (Rk 130), gm, ra.
  - Philips push-pull tables (class AB Rk 130 and class B fixed bias, with and
    without drive), solved with two valves and an ideal 8k a-a transformer.
  - Mullard 454-3 anode family and 454-4 transfer curve (shape only).
  - Gate penalties: the accuracy gates of tests/test_class_a30_output.cpp
    (454-1 Ia 3 %, Ig2 6 %, gm 5 %, ra 25 %, class AB power 8 %) are kept with
    margin, so the near-cutoff improvement is not bought by loosening them.

The two manufacturers' sheets disagree near cutoff: the Mullard 454-4 transfer
curve gives about 12 mA at Va=Vg2=250 V, Vg1=-11.6 V; Philips class B prints
10 mA. The result sits between them (see README.md).
"""
import json, statistics
import numpy as np
from scipy.optimize import least_squares

NAMES = ['mu', 'G', 'ex', 's', 'r0', 'kvb', 'Vl', 'c', 'kd']
D = json.load(open('el84_data.json'))
T = json.load(open('transfer_points.json'))
PH = D['philips_pushpull_sheet4_1955']['rows']
RAA = 8000.0

W_PHILIPS = 2.0   # weight of the Philips push-pull rows
U_TAB = 0.15      # mA, 454-1 table anode current
U_XFER = 1.5      # mA, 454-4 transfer curve reading
U_ANODE = 2.5     # mA, 454-3 anode family reading
PEN = 30.0        # gate penalty weight


def model(p, Va, Vg2, Vg1):
    mu, G, ex, s, r0, kvb, Vl, c, kd = p
    E = Vg1 + Vg2 / mu + c
    Es = s * np.logaddexp(0, E / s)
    Ik = G * Es ** ex
    Vp = 0.25 * np.logaddexp(0, np.asarray(Va, dtype=float) / 0.25)
    kn = (2 / np.pi) * np.arctan(Vp / kvb)
    Ia = Ik * (1 - r0) * kn * (1 + Vp / Vl)
    Ig2 = Ik * (r0 + kd * (1 - r0) * (1 - kn))
    return Ia, Ig2


# Two valves, ideal OT: same procedure as el84PushPull() in tests/test_class_a30_output.cpp.
N = 96
PHASE = np.sin(2 * np.pi * np.arange(N) / N)


def pp_pass(p, vb, vi, vk, vgb):
    v = vi * np.sqrt(2) * PHASE
    lo = -np.ones(N); hi = np.ones(N)
    for _ in range(50):
        m = 0.5 * (lo + hi)
        f = (model(p, vb - RAA / 4 * m - vk, vb - vk, -vgb + v)[0]
             - model(p, vb + RAA / 4 * m - vk, vb - vk, -vgb - v)[0] - m)
        lo = np.where(f > 0, m, lo); hi = np.where(f > 0, hi, m)
    d = 0.5 * (lo + hi)
    a, ag = model(p, vb - RAA / 4 * d - vk, vb - vk, -vgb + v)
    b, bg = model(p, vb + RAA / 4 * d - vk, vb - vk, -vgb - v)
    vaa = RAA / 2 * (a - b)
    return np.mean(0.5 * (a + b)), np.mean(0.5 * (ag + bg)), np.mean(vaa ** 2 / RAA)


def push_pull(p, row):
    if row['bias'] > 0:
        return pp_pass(p, row['Vb'], row['Vi'], 0.0, row['bias'])
    lo, hi = 1.0, 40.0
    for _ in range(30):
        m = 0.5 * (lo + hi)
        ia, ig, _w = pp_pass(p, row['Vb'], row['Vi'], m, m)
        if 2 * row['Rk'] * (ia + ig) - m > 0: lo = m
        else: hi = m
    m = 0.5 * (lo + hi)
    return pp_pass(p, row['Vb'], row['Vi'], m, m)


def clean(pts, tol):
    """Drop scan artefacts: points far from the median of their neighbours
    (the 454-4 row scan picked up the Ig2 trace at Vg1 = -5.3 V)."""
    out = []
    for k, (v, i) in enumerate(pts):
        k0 = max(0, k - 5)
        nb = [x[1] for j, x in enumerate(pts[k0:k + 6]) if j + k0 != k]
        if abs(i - statistics.median(nb)) <= tol: out.append((v, i))
    return out


rows = []
for t in D['table_454_1']: rows.append(('tab', t['Va'], t['Vg2'], t['Vg1'], t['Ia'], t['Ig2'], U_TAB))
for vg, pts in D['anode_454_3_Vg2_250_readings_mA'].items():
    for va, ia in pts: rows.append(('anode', va, 250, float(vg), ia, None, U_ANODE))
for v, i in clean(sorted(T['ia']), 5.0)[::6]:
    if i > 3: rows.append(('xfer', 250, 250, v, i, None, U_XFER))
for v, i in sorted(T['ig2'])[::3]:
    if v > -12: rows.append(('xferg2', 250, 250, v, None, i, 0.6))


def gm_ra(p):
    a0, _ = model(p, 250, 250, -7.3); a1, _ = model(p, 250, 250, -7.29); a2, _ = model(p, 251, 250, -7.3)
    return (a1 - a0) / 0.01 * 1e3, 1 / (a2 - a0) / 1e3


def quiescent_454_2(p, q):
    # common cathode resistor carries both valves: vk = Rk*2*(Ia+Ig2), solved by bisection
    lo, hi = 0.0, 40.0
    for _ in range(60):
        vk = 0.5 * (lo + hi)
        a, g = model(p, q['Va'] - vk, q['Vg2'] - vk, -vk)
        if q['Rk_common'] * 2 * (a + g) - vk > 0: lo = vk
        else: hi = vk
    vk = 0.5 * (lo + hi)
    return model(p, q['Va'] - vk, q['Vg2'] - vk, -vk)


def res(p):
    r = []
    for kind, va, vg2, vg1, ia, ig2, u in rows:
        a, g = model(p, va, vg2, vg1)
        if ia is not None: r.append((a * 1e3 - ia) / u)
        if ig2 is not None: r.append((g * 1e3 - ig2) / (u if kind != 'tab' else 0.3))
    for q in D['table_454_2_pushpull_quiescent']:
        a, g = quiescent_454_2(p, q)
        r.append((a * 1e3 - q['Ia']) / 1.0); r.append((g * 1e3 - q['Ig2']) / 0.4)
    gm, ra = gm_ra(p)
    r.append((gm - 11.3) / 0.6); r.append((ra - 38) / 4)
    for row in PH:
        if row['Rk'] > 0 and row['Vi'] == 0: continue  # same numbers as Mullard 454-2 above
        ia, ig, w = push_pull(p, row)
        r.append(W_PHILIPS * (ia * 1e3 - row['Ia']) / max(0.5, 0.03 * row['Ia']))
        r.append(W_PHILIPS * (ig * 1e3 - row['Ig2']) / max(0.15, 0.06 * row['Ig2']))
        if row['Wo'] > 0:
            r.append(W_PHILIPS * (w - row['Wo']) / ((0.01 if row['cls'] == 'AB' else 0.04) * row['Wo']))

    def pen(err, lim): r.append(PEN * max(0.0, abs(err) - lim) / lim)
    for t in D['table_454_1']:
        a, g = model(p, t['Va'], t['Vg2'], t['Vg1']); pen(a * 1e3 / t['Ia'] - 1, 0.027); pen(g * 1e3 / t['Ig2'] - 1, 0.055)
    pen(gm / 11.3 - 1, 0.04); pen(ra / 38 - 1, 0.22)
    for vg, pts in D['anode_454_3_Vg2_250_readings_mA'].items():
        for va, ia in pts: pen(model(p, va, 250, float(vg))[0] * 1e3 - ia, 5.0)
    return np.array(r)


if __name__ == '__main__':
    lb = [10, 1e-5, 1.0, 0.05, 0.02, 1, 200, -5, 0.2]
    ub = [30, 0.05, 2.5, 3, 0.3, 100, 1e5, 5, 2]
    # Two starts (the problem has local minima): the pre-#46 Mullard fit, and a
    # sharp-cutoff start (small softplus, offset c, steeper exponent). Best cost wins.
    starts = [[19.85, 3.86e-3, 1.48, 2.58, 0.0836, 11.2, 2587, 0.0, 1.0],
              [21.5, 1.17e-3, 1.82, 1.3, 0.093, 11.5, 2440, 3.5, 0.55]]
    fits = [least_squares(res, p0, bounds=(lb, ub), diff_step=1e-6, x_scale='jac') for p0 in starts]
    for f in fits: print('start cost', f.cost)
    f = min(fits, key=lambda f: f.cost)
    p = f.x
    print('cost', f.cost)
    print('params', dict(zip(NAMES, [float(x) for x in p])))
    for t in D['table_454_1']:
        a, g = model(p, t['Va'], t['Vg2'], t['Vg1'])
        print('454-1', t['Va'], t['Vg2'], t['Vg1'], 'Ia', t['Ia'], round(float(a) * 1e3, 1), 'Ig2', t['Ig2'], round(float(g) * 1e3, 2))
    gm, ra = gm_ra(p); print('gm mA/V %.2f  ra k %.1f' % (gm, ra))
    worst = max(abs(model(p, va, 250, float(vg))[0] * 1e3 - ia)
                for vg, pts in D['anode_454_3_Vg2_250_readings_mA'].items() for va, ia in pts)
    print('454-3 worst %.1f mA' % worst)
    for q in D['table_454_2_pushpull_quiescent']:
        a, g = quiescent_454_2(p, q); print('454-2', q['Va'], 'Ia', q['Ia'], round(float(a) * 1e3, 2), 'Ig2', q['Ig2'], round(float(g) * 1e3, 2))
    for row in PH:
        ia, ig, w = push_pull(p, row)
        print('Philips', row['cls'], row['Vb'], 'Vi', row['Vi'], 'Ia %.1f/%.1f Ig2 %.2f/%.1f W %.1f/%s'
              % (ia * 1e3, row['Ia'], ig * 1e3, row['Ig2'], w, row['Wo']))
    json.dump(dict(zip(NAMES, [float(x) for x in p])), open('fit_params.json', 'w'), indent=1)
