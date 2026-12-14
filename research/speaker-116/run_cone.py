"""Nominal run + uncertainty band of the cone FEM vs Jensen measured curves (reference only).
python3 -I run_cone.py <deluxe-cabinet-dir> <outdir> [nmc]"""
import sys, json, csv, pathlib, os
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).parent))
from cone_axisym import response, static_axial_stiffness, build

ref = pathlib.Path(sys.argv[1]); out = pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
nmc = int(sys.argv[3]) if len(sys.argv) > 3 else 0
def load(n):
    a = np.array([[float(x) for x in r] for r in list(csv.reader(open(ref / n)))[1:]]); return a[:, 0], a[:, 1]
f, zref = load("jensen-c12n-8ohm-impedance.csv"); _, splref = load("jensen-c12n-8ohm-response.csv")
rho0 = 1.204
LE = None
RIB = float(os.environ.get('RIB_H', '0'))
if len(sys.argv) > 4:
    _d = json.load(open(sys.argv[4]))['results']
    _f = np.array([r['f'] for r in _d]); _Z = np.array([r['R_eddy_ohm'] + 1j * r['X_ohm'] for r in _d])
    LE = lambda fq: complex(np.interp(np.log(fq), np.log(_f), _Z.real) + 1j * np.interp(np.log(fq), np.log(_f), _Z.imag))
def params(**kw):
    p = dict(r_neck=0.0195, r_cone=0.122, R_surr=0.0080, depth=0.072, nu=0.3,
             E_cone=2.0e9, eta_cone=0.05, rho_cone=600.0, t_cone=0.00040,
             E_surr=0.5e9, eta_surr=0.08, rho_surr=700.0, t_surr=0.00030, eta_spider=0.1,
             Re=6.05, Le=0.9e-3, Bl=10.46, Sd=490.9e-4, Mms=29.9e-3, Cms=66e-6, surr_frac=0.4, rib_h=0.0)
    p.update(kw)
    if LE is not None: p['ZL'] = LE
    a = np.sqrt(p["Sd"] / np.pi)
    m_air_free = 2 * rho0 * np.pi * 0.6133 * a**3          # free-air mass load in the measured Mms
    # neck mass (coil + former + dust cap) from a literature band; cone paper density closes the measured Mms
    p.setdefault("m_neck", 6.0e-3)
    _, _, Mc, _ = build(dict(p, rho_surr=0.0)); m_cone = Mc[1::3, 1::3].sum()
    _, _, Ms, _ = build(dict(p, rho_cone=0.0)); m_surr = Ms[1::3, 1::3].sum()
    p["rho_cone"] *= (p["Mms"] - m_air_free - p["m_neck"] - m_surr) / m_cone
    m_struct = m_cone * p["rho_cone"] / kw.get("rho_cone", 600.0) + m_surr if False else None
    _, _, M, mats = build(p); m_struct = M[1::3, 1::3].sum()
    ks = static_axial_stiffness(p, "surr")
    target = p["surr_frac"] / p["Cms"]
    p["E_surr"] *= target / ks
    p["k_spider"] = (1 - p["surr_frac"]) / p["Cms"]
    p["_m_air_free"] = m_air_free; p["_m_struct"] = m_struct
    return p
def bands(x, y):
    r = {}
    for lo, hi in [(60, 200), (200, 1000), (1000, 3000), (3000, 8000)]:
        m = (f >= lo) & (f <= hi); d = x[m] - y[m]; r[f"{lo}-{hi}"] = [round(float(np.max(np.abs(d))), 2), round(float(np.mean(d)), 2)]
    return r
p0 = params(rib_h=RIB)
spl0, z0 = response(p0, f)
res = dict(nominal=dict(rho_cone=p0["rho_cone"], areal_g_m2=p0["rho_cone"]*p0["t_cone"]*1e3, m_neck_g=p0["m_neck"] * 1e3, m_struct_g=p0["_m_struct"] * 1e3, m_air_free_g=p0["_m_air_free"] * 1e3,
           E_surr_GPa=p0["E_surr"] / 1e9, spl_err=bands(spl0, splref), z_err_dB=bands(20*np.log10(z0), 20*np.log10(zref))))
print(json.dumps(res, indent=1))
rng = np.random.default_rng(116)
S = []
for i in range(nmc):
    kw = dict(E_cone=np.exp(rng.uniform(np.log(1.0e9), np.log(10.0e9))), eta_cone=rng.uniform(0.02, 0.08), m_neck=rng.uniform(4e-3, 8e-3),
              t_cone=rng.uniform(0.00040, 0.00060), depth=rng.uniform(0.060, 0.082), eta_surr=rng.uniform(0.04, 0.15),
              surr_frac=rng.uniform(0.25, 0.6), R_surr=rng.uniform(0.006, 0.010), rib_h=RIB * rng.uniform(0.5, 1.5) if RIB else 0.0)
    ts = (dict(Mms=29.9e-3, Cms=66e-6, Re=6.05, Bl=10.46) if rng.random() < 0.5 else dict(Mms=25.2e-3, Cms=82e-6, Re=6.50, Bl=10.39))
    try:
        p = params(**kw, **ts)
        if not (300 <= p["rho_cone"] <= 900): continue
        s, z = response(p, f); S.append(s)
    except np.linalg.LinAlgError:
        continue
if S:
    S = np.array(S); lo, med, hi = np.percentile(S, [5, 50, 95], axis=0)
    inside = float(np.mean((splref >= lo - 1) & (splref <= hi + 1)))
    res["mc"] = dict(n=len(S), median_err=bands(med, splref), fraction_of_ref_inside_band_pm1dB=round(inside, 3))
    np.savez(out / "mc.npz", f=f, lo=lo, med=med, hi=hi, spl0=spl0, z0=z0)
json.dump(res, open(out / "cone_result.json", "w"), indent=1)
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
fig, ax = plt.subplots(2, 1, figsize=(9, 8), sharex=True)
ax[0].semilogx(f, splref, "k", lw=1.5, label="Jensen gemessen (IEC-Schallwand) - nur Referenz")
if len(S): ax[0].fill_between(f, lo, hi, color="C0", alpha=.25, label="Simulation 5-95 % Streuband")
ax[0].semilogx(f, spl0, "C0", label="Simulation nominal")
ax[0].set_ylim(60, 115); ax[0].set_ylabel("SPL 2,83 V/1 m [dB]"); ax[0].legend(fontsize=8); ax[0].grid(True, which="both", alpha=.3)
ax[1].semilogx(f, zref, "k", label="Jensen gemessen"); ax[1].semilogx(f, z0, "C0", label="Simulation nominal")
ax[1].set_ylabel("|Z| [Ohm]"); ax[1].set_xlabel("f [Hz]"); ax[1].legend(fontsize=8); ax[1].grid(True, which="both", alpha=.3)
fig.suptitle("C12N: Membran-FEM (achsensymmetrisch), ohne Anpassung an die Kurven"); fig.tight_layout(); fig.savefig(out / "cone.png", dpi=110)
print(json.dumps(res.get("mc"), indent=1))
