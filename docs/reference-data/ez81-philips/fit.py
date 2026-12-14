#!/usr/bin/env python3
"""EZ81 perveance from the Philips EZ81 operating characteristics (9.9.1957).

Each anode: I = k * Vd^1.5 (Vd = forward voltage across the diode), fed from its
half of the HT winding through the printed minimum series resistance Rt, into the
printed reservoir capacitor Cfilt with a constant load current Io. k is fitted so
the simulated mean output voltage matches the printed Vo (50 Hz mains).

Printed rows (Vtr per anode rms, Cfilt, Rt per anode, Io -> Vo):
  2x250 V, 50 uF, 2x150 R, 150 mA -> 245 V
  2x300 V, 50 uF, 2x200 R, 150 mA -> 293 V
  2x350 V, 50 uF, 2x240 R, 150 mA -> 347 V
"""
import math

ROWS = [(250, 50e-6, 150, 0.150, 245), (300, 50e-6, 200, 0.150, 293), (350, 50e-6, 240, 0.150, 347)]


def diode_current(vs, vc, rt, k):
    """Current of one anode: solve i = k*(vs - vc - i*rt)^1.5 (vs - vc > 0)."""
    u = vs - vc
    if u <= 0:
        return 0.0
    lo, hi = 0.0, u / rt
    for _ in range(60):
        m = 0.5 * (lo + hi)
        if k * max(u - m * rt, 0.0) ** 1.5 > m:
            lo = m
        else:
            hi = m
    return 0.5 * (lo + hi)


def simulate(vrms, c, rt, io, k, fs=48000, secs=1.0):
    vp = vrms * math.sqrt(2)
    vc = vp * 0.8
    acc, n = 0.0, 0
    steps = int(secs * fs)
    for s in range(steps):
        ph = 2 * math.pi * 50 * s / fs
        v = vp * math.sin(ph)
        i = diode_current(v, vc, rt, k) + diode_current(-v, vc, rt, k)
        vc += (i - io) / (c * fs)
        if s > steps // 2:
            acc += vc; n += 1
    return acc / n


def fit():
    best = None
    for kk in [x * 1e-4 for x in range(5, 200, 2)]:
        err = sum((simulate(v, c, rt, io, kk, secs=0.5) - vo) ** 2 for v, c, rt, io, vo in ROWS)
        if best is None or err < best[0]:
            best = (err, kk)
    k = best[1]
    step = 2e-4
    for _ in range(25):
        cand = [k - step, k, k + step]
        errs = [sum((simulate(v, c, rt, io, x, secs=0.5) - vo) ** 2 for v, c, rt, io, vo in ROWS) for x in cand]
        k = cand[errs.index(min(errs))]
        step *= 0.5
    print(f"k = {k:.6g} A/V^1.5")
    for v, c, rt, io, vo in ROWS:
        print(f"2x{v} V, Rt {rt}: sheet {vo} V, model {simulate(v, c, rt, io, k):.1f} V")


if __name__ == "__main__":
    fit()
