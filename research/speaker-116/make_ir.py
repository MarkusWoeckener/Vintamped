"""Build cabinet IRs (WAV, 48 kHz, 24-bit) from FDTD ring transfer functions + FEM ring velocities.
IR = pressure at the mic for a unit voltage impulse at the voice coil (then normalised, gain stored in json).
python3 -I make_ir.py <ring dir> <deluxe-cabinet dir> <le json> <outdir> [E_cone_Pa] [eta_cone]"""
import sys, json, pathlib, wave
import numpy as np
here = pathlib.Path(__file__).parent; sys.path.insert(0, str(here))
from cone_axisym import response
rd, ref, lej, out = map(pathlib.Path, sys.argv[1:5]); out.mkdir(parents=True, exist_ok=True)
E = float(sys.argv[5]) if len(sys.argv) > 5 else None; eta = float(sys.argv[6]) if len(sys.argv) > 6 else None
setup = json.load(open(rd / "setup.json")); edges = np.array(setup["edges"]); dt = setup["dt"]; nt = setup["nt"]
fs = 48000; nfft = 2 ** int(np.ceil(np.log2(setup["nt"] * dt * fs * 1.0)))
f = np.fft.rfftfreq(nfft, 1 / fs); fpos = f.copy(); fpos[0] = 1.0
sys.argv = ["run_cone.py", str(ref), str(out), "0", str(lej)]
src = open(here / "run_cone.py").read().split("p0 = params(")[0]; g = {"__file__": str(here / "run_cone.py")}; exec(src, g)
kw = dict(depth=setup["depth"])
if E: kw["E_cone"] = E
if eta: kw["eta_cone"] = eta
p = g["params"](**kw)
_, _, (pts, vel) = response(p, fpos, return_fields=True)
vel = vel / 2.83                                         # per volt
r = pts[:, 0]; seg = np.diff(pts, axis=0); sl = np.hypot(seg[:, 0], seg[:, 1]); ca_c = np.mean(seg[:10, 0] / sl[:10]); sa_c = np.mean(seg[:10, 1] / sl[:10])
cone = (r > p["r_neck"] + 1e-6) & (r <= p["r_cone"] + 1e-9)
nrm = np.zeros((len(r), 2)); nrm[:, 1] = 1; nrm[cone] = (-sa_c, ca_c)
redge = np.concatenate([[r[0]], 0.5 * (r[1:] + r[:-1]), [r[-1]]])
area = np.pi * np.abs(redge[1:]**2 - redge[:-1]**2) / np.where(cone, ca_c, 1.0); area[0] += np.pi * r[0]**2
rr = r.copy(); surr = r > p["r_cone"] + 1e-9; rr[surr] = np.linspace(setup["rc"], setup["rs"], surr.sum() + 1)[1:]
vn = vel[:, :, 0] * nrm[None, :, 0] + vel[:, :, 1] * nrm[None, :, 1]
K = len(edges) - 1; Vk = np.zeros((len(f), K), complex)
for k in range(K):
    m = (rr > edges[k]) & (rr <= edges[k + 1])
    if m.any(): Vk[:, k] = (vn[:, m] * area[m]).sum(1) / area[m].sum()
Vk[0] = 0
res = {}
for mic in setup["mics"]:
    H = np.zeros((len(f), K), complex)
    for k in range(K):
        d = np.load(rd / f"ring_{k:02d}.npz"); n = len(d["pulse"]) * 4
        Fq = np.fft.rfftfreq(n, dt); Vp = np.fft.rfft(d["pulse"], n); Hk = np.fft.rfft(d[mic], n) / Vp
        Hk[(Fq > 10000) | (np.abs(Vp) < 1e-3 * np.abs(Vp).max())] = 0                                  # beyond the validated FDTD band
        H[:, k] = np.interp(f, Fq, Hk.real) + 1j * np.interp(f, Fq, Hk.imag)
    P = (Vk * H).sum(1)
    taper = np.where(f > 9000, 0.5 * (1 + np.cos(np.pi * np.clip((f - 9000) / 1000, 0, 1))), 1.0)
    ir = np.fft.irfft(P * taper, nfft)
    ir = ir[: int(0.04 * fs)]
    nf = int(0.005 * fs); ir[-nf:] *= 0.5 * (1 + np.cos(np.pi * np.arange(nf) / nf))   # 5 ms fade-out, no truncation click
    peak = float(np.max(np.abs(ir))); y = ir / peak * 0.891
    pcm = (np.clip(y, -1, 1) * (2**23 - 1)).astype(np.int32)
    b = bytearray()
    for s in pcm: b += int(s).to_bytes(4, "little", signed=True)[:3]
    with wave.open(str(out / f"c12n_openback_{mic}.wav"), "wb") as wv:
        wv.setnchannels(1); wv.setsampwidth(3); wv.setframerate(fs); wv.writeframes(bytes(b))
    spl1k = 20 * np.log10(np.abs(np.interp(1000, f, np.abs(P))) * 2.83 / 20e-6)
    res[mic] = dict(peak_Pa_per_V=peak, spl_at_1kHz_2p83V=round(float(spl1k), 1))
json.dump(dict(E_cone=p["E_cone"], eta_cone=p["eta_cone"], fs=fs, length_s=0.04, mics=res), open(out / "ir_info.json", "w"), indent=1)
print(json.dumps(res, indent=1))
