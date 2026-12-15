"""Identify cone paper E and eta from Jensen's measured IEC-baffle SPL (300 Hz-8 kHz, 1/6-oct smoothed),
all other parameters nominal (Mms/Cms/Le(f) as before). Grid search (log E x eta), FEM + Rayleigh.
Independent checks afterwards: impedance curve (not used in the fit) and the older T/S data set.
python3 -I identify_paper.py <deluxe-cabinet dir> <le json> <outdir>"""
import sys, json, pathlib
import numpy as np
here = pathlib.Path(__file__).parent; sys.path.insert(0, str(here))
from cone_axisym import response
ref, lej, out = map(pathlib.Path, sys.argv[1:4]); out.mkdir(parents=True, exist_ok=True)
sys.argv = ["run_cone.py", str(ref), str(out), "0", str(lej)]
src = open(here / "run_cone.py").read().split("p0 = params(")[0]; g = {"__file__": str(here / "run_cone.py")}; exec(src, g)
f, splref, zref, params = g["f"], g["splref"], g["zref"], g["params"]
def smooth(y, frac=1/6):
    o = np.empty_like(y)
    for i, fi in enumerate(f):
        m = (f >= fi * 2**(-frac / 2)) & (f <= fi * 2**(frac / 2)); o[i] = 10 * np.log10(np.mean(10**(y[m] / 10)))
    return o
band = (f >= 300) & (f <= 8000)
sref = smooth(splref)
Es = np.exp(np.linspace(np.log(1e9), np.log(20e9), 22)); etas = np.array([0.01, 0.02, 0.03, 0.045, 0.06, 0.08, 0.10, 0.13])
cost = np.zeros((len(Es), len(etas)))
for i, E in enumerate(Es):
    for j, eta in enumerate(etas):
        s, _ = response(params(E_cone=E, eta_cone=eta), f)
        d = smooth(s)[band] - sref[band]; cost[i, j] = np.sqrt(np.mean(d**2))
    print(f"E {E/1e9:.2f} GPa best rms {cost[i].min():.2f} dB at eta {etas[np.argmin(cost[i])]}", flush=True)
i, j = np.unravel_index(np.argmin(cost), cost.shape); Eb, etab = Es[i], etas[j]
pb = params(E_cone=Eb, eta_cone=etab); s, z = response(pb, f)
def bands(x, y):
    o = {}
    for lo, hi in [(60, 200), (200, 1000), (1000, 3000), (3000, 8000)]:
        m = (f >= lo) & (f <= hi); d = x[m] - y[m]; o[f"{lo}-{hi}"] = [round(float(np.max(np.abs(d))), 2), round(float(np.mean(d)), 2)]
    return o
# independent checks
pold = params(E_cone=Eb, eta_cone=etab, Mms=25.2e-3, Cms=82e-6, Re=6.50, Bl=10.39); s_old, z_old = response(pold, f)
res = dict(E_GPa=Eb / 1e9, eta=float(etab), rms_fit_dB_300_8k_smoothed=float(cost[i, j]),
           rho_cone=pb["rho_cone"], t_cone_mm=pb["t_cone"] * 1e3, specific_modulus_E_over_rho=Eb / pb["rho_cone"],
           spl_err=bands(s, splref), check_impedance_dB=bands(20*np.log10(z), 20*np.log10(zref)),
           check_old_TS_set_spl_err=bands(s_old, splref), check_old_TS_set_impedance_dB=bands(20*np.log10(z_old), 20*np.log10(zref)),
           cost_grid=dict(E_GPa=(Es / 1e9).tolist(), eta=etas.tolist(), rms=cost.round(3).tolist()))
json.dump(res, open(out / "identify_result.json", "w"), indent=1)
print(json.dumps({k: v for k, v in res.items() if k != "cost_grid"}, indent=1))
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
fig, ax = plt.subplots(2, 1, figsize=(9, 8), sharex=True)
ax[0].semilogx(f, splref, "k", label="Jensen gemessen (IEC-Schallwand)")
ax[0].semilogx(f, s, "C0", label=f"Simulation, Papier aus Kurve bestimmt: E={Eb/1e9:.1f} GPa, eta={etab}")
ax[0].semilogx(f, s_old, "C2--", lw=1, label="dto. mit älterem T/S-Datensatz (Prüfung)")
ax[0].axvspan(300, 8000, color="0.9", zorder=0, label="Bereich der Bestimmung"); ax[0].set_ylim(60, 115); ax[0].legend(fontsize=8); ax[0].grid(True, which="both", alpha=.3)
ax[0].set_ylabel("SPL 2,83 V/1 m [dB]")
ax[1].semilogx(f, zref, "k", label="Jensen gemessen (nicht für die Bestimmung benutzt)"); ax[1].semilogx(f, z, "C0", label="Simulation")
ax[1].set_ylabel("|Z| [Ohm]"); ax[1].set_xlabel("f [Hz]"); ax[1].legend(fontsize=8); ax[1].grid(True, which="both", alpha=.3)
fig.tight_layout(); fig.savefig(out / "identify.png", dpi=110)
