"""#116 Phase 1: lumped baseline of the Jensen C12N 8 ohm from measured T/S only.

Inputs: Jensen spec sheet T/S (docs/reference-data/deluxe-cabinet/thiele-small.json values,
Qes taken from the spec sheet PDF = 1.18). No fitting to any curve.
References (independent, measured by Jensen): free-air impedance and SPL on IEC baffle
(DIN 45575), 1 W / 1 m, from docs/reference-data/deluxe-cabinet/*.csv.
Usage: python3 lumped_baseline.py <path-to-deluxe-cabinet-dir> <out-dir>
"""
import sys, json, csv, pathlib
import numpy as np

ref_dir = pathlib.Path(sys.argv[1]); out = pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)

def load(name):
    with open(ref_dir / name) as f:
        r = list(csv.reader(f))[1:]
    a = np.array([[float(x) for x in row] for row in r]); return a[:, 0], a[:, 1]

f, zref = load("jensen-c12n-8ohm-impedance.csv")
f2, splref = load("jensen-c12n-8ohm-response.csv")
assert np.allclose(f, f2)

ts = json.load(open(ref_dir / "thiele-small.json"))
Re = ts["Re_ohm"]; Le = ts["Le_mH_at_1kHz"] * 1e-3; Fs = ts["Fs_hz"]; Qms = ts["Qms"]
Mms = ts["Mms_g"] * 1e-3; Cms = ts["Cms_um_per_N"] * 1e-6; Bl = ts["Bl_Tm"]; Sd = ts["Sd_cm2"] * 1e-4
rho, c = 1.204, 343.2
Rms = 1.0 / (2 * np.pi * Fs * Cms * Qms) * 1.0  # = w0*Mms/Qms with w0 from Mms,Cms
Rms = np.sqrt(Mms / Cms) / Qms
a = np.sqrt(Sd / np.pi)

w = 2 * np.pi * f; s = 1j * w
Zm = Rms + s * Mms + 1 / (s * Cms)
Ze = Re + s * Le + Bl**2 / Zm
e = np.sqrt(1.0 * 8.0)                     # 1 W into nominal 8 ohm = 2.83 V
i = e / Ze; v = Bl * i / Zm
k = w / c; r = 1.0
p_exact = 2 * rho * c * np.abs(v) * np.abs(np.sin(k * (np.sqrt(r**2 + a**2) - r) / 2))  # rigid baffled piston, on axis
p_far = rho * w * Sd * np.abs(v) / (2 * np.pi * r)
spl = 20 * np.log10(p_exact / np.sqrt(2) / 20e-6)   # |v| is a peak amplitude of e -> RMS via sqrt(2)? e is RMS, so v RMS:
spl = 20 * np.log10(p_exact / 20e-6)
spl_far = 20 * np.log10(p_far / 20e-6)

def band(lo, hi, x, y):
    m = (f >= lo) & (f <= hi); d = x[m] - y[m]; return float(np.max(np.abs(d))), float(np.mean(d))

zmag = np.abs(Ze)
res = {
  "inputs": dict(Re=Re, Le=Le, Fs=Fs, Qms=Qms, Mms=Mms, Cms=Cms, Bl=Bl, Sd=Sd, Rms=Rms, a_eff_m=a),
  "derived": dict(fs_from_Mms_Cms=float(1/(2*np.pi*np.sqrt(Mms*Cms))),
                  Qes=float(2*np.pi*Fs*Mms*Re/Bl**2), Zmax_model=float(zmag.max()),
                  f_Zmax_model=float(f[np.argmax(zmag)]), Zmax_ref=float(zref.max()), f_Zmax_ref=float(f[np.argmax(zref)])),
  "impedance_dB_err": {}, "spl_err_dB": {},
}
for lo, hi in [(20, 60), (60, 200), (200, 1000), (1000, 3000), (3000, 20000)]:
    res["impedance_dB_err"][f"{lo}-{hi}"] = band(lo, hi, 20*np.log10(zmag), 20*np.log10(zref))
    res["spl_err_dB"][f"{lo}-{hi}"] = band(lo, hi, spl, splref)
res["spl_1kHz"] = dict(model=float(np.interp(1000, f, spl)), ref=float(np.interp(1000, f, splref)))
json.dump(res, open(out / "baseline_result.json", "w"), indent=2)

import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
fig, ax = plt.subplots(2, 1, figsize=(9, 8), sharex=True)
ax[0].semilogx(f, zref, label="Jensen gemessen (Freiluft)"); ax[0].semilogx(f, zmag, "--", label="Ersatzschaltbild aus T/S")
ax[0].set_ylabel("|Z| [Ohm]"); ax[0].legend(); ax[0].grid(True, which="both", alpha=.3)
ax[1].semilogx(f, splref, label="Jensen gemessen (IEC-Schallwand, 1 W/1 m)")
ax[1].semilogx(f, spl, "--", label="Kolben in unendl. Schallwand (exakt auf Achse)")
ax[1].set_ylabel("SPL [dB]"); ax[1].set_xlabel("f [Hz]"); ax[1].legend(); ax[1].grid(True, which="both", alpha=.3)
ax[1].set_ylim(60, 110)
fig.suptitle("C12N 8 Ohm: Grundlinie aus gemessenen T/S, ohne Anpassung"); fig.tight_layout()
fig.savefig(out / "baseline.png", dpi=110)
print(json.dumps(res, indent=2))
