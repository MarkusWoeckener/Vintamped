"""#116: cabinet IRs + speaker load impedance for any cabinet from fdtd_cab_general.py ring data and the
driver FEM (driver_model.py / cone_dc.py). Closed back: the net box volume per driver acts as an air spring
on the cone (Vb_net / N). IR = pressure at the mic per volt at the terminals (N drivers in parallel, each
driven by the same voltage), 48 kHz 24 bit, 40 ms, 5 ms fade, band limit 9-10 kHz (FDTD grid).
python3 make_ir_general.py <ring dir> <le json> <outdir>"""
import sys, json, pathlib, wave
import numpy as np
here = pathlib.Path(__file__).parent; sys.path.insert(0, str(here))
from driver_model import params
from cone_dc import response_dc
rd, lej, out = map(pathlib.Path, sys.argv[1:4]); out.mkdir(parents=True, exist_ok=True)
setup = json.load(open(rd / "setup.json")); edges = np.array(setup["edges"]); dt = setup["dt"]
if "cabinet" not in setup:   # ring data of the first 1x12 run (fdtd_cab_rings.py, same geometry as cabs.json Blackface1x12)
    setup.update(cab="Blackface1x12", cabinet=json.load(open(here / "config/cabs.json"))["Blackface1x12"], driver_name="C12N", n_drivers=1)
cab = setup["cabinet"]; name = setup["driver_name"]; N = setup["n_drivers"]
fs = 48000; nfft = 2 ** int(np.ceil(np.log2(0.04 * fs * 2)))
f = np.fft.rfftfreq(nfft, 1 / fs); fpos = f.copy(); fpos[0] = 1.0
Vb = cab.get("Vb_net") / N if cab.get("back") == "closed" else None
p = params(name, str(lej), Vb=Vb)
spl_ib, Ze, fl = response_dc(p, fpos, return_fields=True)
P, A, nc, j, vel = fl["P"], fl["A"], fl["nc"], fl["j"], fl["vel"] / 2.83   # per volt
rn, rcn = p["r_neck"], p["r_cone"]; rs = setup["rs"]
# normal velocity per node: cone nodes along the cone normal, dome + neck axial, surround mapped rc..rs
L = np.hypot(rcn - rn, p["depth"]); sa, ca = p["depth"] / L, (rcn - rn) / L
r = P[:, 0].copy(); isc = np.zeros(len(P), bool); isc[:nc] = (r[:nc] > rn + 1e-6) & (r[:nc] <= rcn + 1e-9)
vn = np.where(isc[None, :], -sa * vel[:, :, 0] + ca * vel[:, :, 1], vel[:, :, 1])
surr = np.zeros(len(P), bool); surr[:nc] = r[:nc] > rcn + 1e-9
r[surr] = np.linspace(rcn, rs, surr.sum() + 1)[1:]
K = len(edges) - 1; Vk = np.zeros((len(f), K), complex)
for k in range(K):
    m = (r > edges[k]) & (r <= edges[k + 1]) & (A > 0)
    if m.any(): Vk[:, k] = (vn[:, m] * A[m]).sum(1) / A[m].sum()
Vk[0] = 0
info = dict(cab=setup["cab"], driver=name, n_drivers=N, Vb_per_driver=Vb, masses_g=p["_masses_g"], fs=fs, length_s=0.04, mics={})
for mic in setup["mics"]:
    H = np.zeros((len(f), K), complex)
    for k in range(K):
        d = np.load(rd / f"ring_{k:02d}.npz"); n = len(d["pulse"]) * 4
        Fq = np.fft.rfftfreq(n, dt); Vp = np.fft.rfft(d["pulse"], n); Hk = np.fft.rfft(d[mic], n) / Vp
        Hk[(Fq > 10000) | (np.abs(Vp) < 1e-3 * np.abs(Vp).max())] = 0
        H[:, k] = np.interp(f, Fq, Hk.real) + 1j * np.interp(f, Fq, Hk.imag)
    Pm = (Vk * H).sum(1)
    taper = np.where(f > 9000, 0.5 * (1 + np.cos(np.pi * np.clip((f - 9000) / 1000, 0, 1))), 1.0)
    ir = np.fft.irfft(Pm * taper, nfft)[: int(0.04 * fs)]
    nf = int(0.005 * fs); ir[-nf:] *= 0.5 * (1 + np.cos(np.pi * np.arange(nf) / nf))
    peak = float(np.max(np.abs(ir))); y = ir / peak * 0.891
    pcm = (np.clip(y, -1, 1) * (2**23 - 1)).astype(np.int32)
    b = bytearray()
    for s in pcm: b += int(s).to_bytes(4, "little", signed=True)[:3]
    with wave.open(str(out / f"{setup['cab']}_{mic}.wav"), "wb") as wv:
        wv.setnchannels(1); wv.setsampwidth(3); wv.setframerate(fs); wv.writeframes(bytes(b))
    info["mics"][mic] = dict(peak_Pa_per_V=peak, spl_1k_2p83V=round(float(20 * np.log10(np.interp(1000, f, np.abs(Pm)) * 2.83 / 20e-6)), 1))
# load seen by the amp: N drivers in parallel (box coupling included for closed back)
fz = np.geomspace(20, 20000, 400); Zd = np.interp(fz, fpos, Ze.real) + 1j * np.interp(fz, fpos, Ze.imag)
info["impedance"] = dict(f=fz.round(2).tolist(), re=(Zd.real / N).round(4).tolist(), im=(Zd.imag / N).round(4).tolist())
info["infinite_baffle_spl_1k_2p83V"] = round(float(np.interp(1000, fpos, spl_ib)), 1)
json.dump(info, open(out / f"{setup['cab']}_info.json", "w"), indent=1)
print(json.dumps({k: v for k, v in info.items() if k != "impedance"}, indent=1))
