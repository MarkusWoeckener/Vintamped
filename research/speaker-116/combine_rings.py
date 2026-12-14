"""Combine FEM ring velocities with FDTD ring transfer functions -> pressure at the microphones.
python3 -I combine_rings.py <ring dir> <deluxe-cabinet dir> <le json> <outdir> [mic]"""
import sys, json, csv, pathlib
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import importlib.util
spec = importlib.util.spec_from_file_location("rc", pathlib.Path(__file__).parent / "run_cone.py")
rd, ref, lej, out = map(pathlib.Path, sys.argv[1:5]); mic = sys.argv[5] if len(sys.argv) > 5 else "axis_1m"
out.mkdir(parents=True, exist_ok=True)
from cone_axisym import response
setup = json.load(open(rd / "setup.json")); edges = np.array(setup["edges"]); dt = setup["dt"]
def load(n):
    a = np.array([[float(x) for x in r] for r in list(csv.reader(open(ref / n)))[1:]]); return a[:, 0], a[:, 1]
f, zref = load("jensen-c12n-8ohm-impedance.csv"); _, splref = load("jensen-c12n-8ohm-response.csv")
# ring transfer functions
K = len(edges) - 1; H = []
for k in range(K):
    d = np.load(rd / f"ring_{k:02d}.npz"); n = len(d["pulse"]) * 4
    Fq = np.fft.rfftfreq(n, dt); P = np.fft.rfft(d[mic], n); V = np.fft.rfft(d["pulse"], n)
    Hk = P / V; H.append(np.interp(f, Fq, Hk.real) + 1j * np.interp(f, Fq, Hk.imag))
H = np.array(H)
# FEM (nominal parameters from run_cone.params, Le(f) from json)
sys.argv = ["run_cone.py", str(ref), str(out), "0", str(lej)]
src = open(pathlib.Path(__file__).parent / "run_cone.py").read().split("p0 = params(")[0]
g = {"__file__": str(pathlib.Path(__file__).parent / "run_cone.py")}; exec(src, g)
p = g["params"](depth=setup["depth"])
spl_ray, zmag, (pts, vel) = response(p, f, return_fields=True)
r = pts[:, 0]; z = pts[:, 1]
# node normals and areas on the meridian (cone part straight, surround treated as flat annulus)
seg = np.diff(pts, axis=0); sl = np.hypot(seg[:, 0], seg[:, 1]); ca_s = seg[:, 0] / sl; sa_s = seg[:, 1] / sl
nrm = np.zeros((len(r), 2)); nrm[:, 1] = 1.0
cone_nodes = (r > p["r_neck"] + 1e-6) & (r <= p["r_cone"] + 1e-9)
nrm[cone_nodes, 0] = -np.mean(sa_s[:10]); nrm[cone_nodes, 1] = np.mean(ca_s[:10])
redge = np.concatenate([[r[0]], 0.5 * (r[1:] + r[:-1]), [r[-1]]])
area = np.pi * np.abs(redge[1:]**2 - redge[:-1]**2) / np.where(cone_nodes, np.mean(ca_s[:10]), 1.0)
area[0] += np.pi * r[0]**2
# map surround nodes to flat annulus radius rc..rs (ring model geometry)
rr = r.copy(); surr = r > p["r_cone"] + 1e-9
rr[surr] = np.linspace(setup["rc"], setup["rs"], surr.sum() + 1)[1:]
vn = vel[:, :, 0] * nrm[None, :, 0] + vel[:, :, 1] * nrm[None, :, 1]       # (nf, nodes)
Vk = np.zeros((len(f), K), complex)
for k in range(K):
    m = (rr > edges[k]) & (rr <= edges[k + 1])
    if m.any(): Vk[:, k] = (vn[:, m] * area[m]).sum(1) / area[m].sum()
pres = (Vk * H.T).sum(1)
spl = 20 * np.log10(np.abs(pres) / 20e-6)
def bands(x, y):
    o = {}
    for lo, hi in [(60, 200), (200, 1000), (1000, 3000), (3000, 8000)]:
        mm = (f >= lo) & (f <= hi); d = x[mm] - y[mm]; o[f"{lo}-{hi}"] = [round(float(np.max(np.abs(d))), 2), round(float(np.mean(d)), 2)]
    return o
res = dict(mic=mic, spl_err_fdtd=bands(spl, splref), spl_err_rayleigh=bands(spl_ray, splref))
json.dump(res, open(out / f"combine_{mic}.json", "w"), indent=1); print(json.dumps(res, indent=1))
np.savez(out / f"combine_{mic}.npz", f=f, spl=spl, spl_ray=spl_ray, splref=splref)
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
fig, ax = plt.subplots(figsize=(9, 5))
ax.semilogx(f, splref, "k", label="Jensen gemessen (IEC-Schallwand) - nur Referenz")
ax.semilogx(f, spl_ray, "C1--", label="FEM + Rayleigh (ohne Konus-Hohlraum)")
ax.semilogx(f, spl, "C0", label="FEM + FDTD (echte Konusgeometrie, RTX)")
ax.set_ylim(60, 115); ax.grid(True, which="both", alpha=.3); ax.legend(fontsize=8); ax.set_xlabel("f [Hz]"); ax.set_ylabel("SPL 2,83 V/1 m [dB]")
fig.tight_layout(); fig.savefig(out / f"combine_{mic}.png", dpi=110)
