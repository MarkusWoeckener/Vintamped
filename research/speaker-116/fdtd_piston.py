"""#116 air-field FDTD prototype (FP32, CuPy on GPU or NumPy on CPU), test case:
rigid circular piston (a = 0.125 m, Sd of the C12N) in an infinite rigid baffle, on-axis
pressure at distance r. Analytic reference (exact on axis):
    p(t) = rho*c*[v(t - r/c) - v(t - sqrt(r^2+a^2)/c)]
Staggered-grid p/v scheme (Yee), rigid wall at z=0 (baffle), graded absorbing sponge on the
other 5 faces, piston = prescribed normal velocity on wall faces inside the disk
(area-weighted at the rim). Checkpoints every --ckpt steps so a run can be paused/resumed.

python fdtd_piston.py --out DIR [--dx 0.004] [--gpu] [--r 1.0] [--fmax 8000] [--resume]
"""
import argparse, json, pathlib, time, os, signal
import numpy as np

ap = argparse.ArgumentParser()
ap.add_argument("--out", required=True); ap.add_argument("--dx", type=float, default=0.004)
ap.add_argument("--gpu", action="store_true"); ap.add_argument("--r", type=float, default=1.0)
ap.add_argument("--fmax", type=float, default=8000.0); ap.add_argument("--resume", action="store_true")
ap.add_argument("--ckpt", type=int, default=500); ap.add_argument("--half", type=float, default=0.45)
args = ap.parse_args()
if args.gpu:
    import cupy as xp
else:
    xp = np
out = pathlib.Path(args.out); out.mkdir(parents=True, exist_ok=True)

rho, c, a = 1.204, 343.2, 0.125
dx = args.dx; dt = 0.95 * dx / (c * np.sqrt(3.0)); f32 = np.float32
nsp = 40                                   # sponge cells
L = args.half                               # half width of the lateral domain [m]
nx = ny = int(2 * L / dx) + 2 * nsp
nz = int((args.r + 0.08) / dx) + nsp
T = (np.sqrt(args.r**2 + a**2) / c) + 4e-3
nt = int(T / dt)
# excitation: piston velocity = Gaussian pulse, spectrum flat-ish to fmax
sig = 1.0 / (2 * np.pi * args.fmax / 2.5); t0 = 5 * sig
def vel(t): return np.exp(-0.5 * ((t - t0) / sig) ** 2).astype(f32)

# graded absorbing layer (non-split PML approximation): directional damping of v, summed damping of p
def sig_prof(n, lo_layer, hi_layer):
    smax = 3.0 * c * np.log(1e4) / (2.0 * nsp * dx)
    d = np.zeros(n)
    i = np.arange(n) + 0.5
    if lo_layer: d = np.maximum(d, (nsp - i) / nsp)
    if hi_layer: d = np.maximum(d, (i - (n - nsp)) / nsp)
    return (smax * np.clip(d, 0, 1) ** 3).astype(f32)
sgx = sig_prof(nx, True, True); sgy = sig_prof(ny, True, True); sgz = sig_prof(nz, False, True)
ex = lambda s_: np.exp(-s_ * dt).astype(f32)
dvx = xp.asarray(ex(np.concatenate([[sgx[0]], 0.5 * (sgx[1:] + sgx[:-1]), [sgx[-1]]]))[:, None, None])
dvy = xp.asarray(ex(np.concatenate([[sgy[0]], 0.5 * (sgy[1:] + sgy[:-1]), [sgy[-1]]]))[None, :, None])
dvz = xp.asarray(ex(np.concatenate([[sgz[0]], 0.5 * (sgz[1:] + sgz[:-1]), [sgz[-1]]]))[None, None, :])
damp = xp.asarray(ex(sgx[:, None, None] + sgy[None, :, None] + sgz[None, None, :]))

# piston mask on z=0 faces (vz at k=0 is the wall), area-weighted with 4x4 subsamples
xc = (np.arange(nx) - nx / 2 + 0.5) * dx; yc = xc.copy()
sub = (np.arange(4) + 0.5) / 4 - 0.5
X = xc[:, None, None, None] + sub[None, None, :, None] * dx
Y = yc[None, :, None, None] + sub[None, None, None, :] * dx
w = ((X**2 + Y**2) < a**2).mean(axis=(2, 3)).astype(f32)
wmask = xp.asarray(w)
area = float(w.sum() * dx * dx)

ck = out / "checkpoint.npz"
p = xp.zeros((nx, ny, nz), f32); vx = xp.zeros((nx + 1, ny, nz), f32)
vy = xp.zeros((nx, ny + 1, nz), f32); vz = xp.zeros((nx, ny, nz + 1), f32)
rec = np.zeros(nt, f32); n0 = 0
if args.resume and ck.exists():
    d = np.load(ck); n0 = int(d["n"]); rec[:] = d["rec"]
    p, vx, vy, vz = (xp.asarray(d[k]) for k in ("p", "vx", "vy", "vz"))
ic, jc = nx // 2, ny // 2; kr = int(round(args.r / dx - 0.5))
cv = f32(dt / (rho * dx)); cp = f32(rho * c * c * dt / dx)
stop = {"flag": False}
signal.signal(signal.SIGINT, lambda *_: stop.update(flag=True))
if hasattr(signal, "SIGBREAK"): signal.signal(signal.SIGBREAK, lambda *_: stop.update(flag=True))
t_start = time.time()
for n in range(n0, nt):
    vx[1:-1] -= cv * (p[1:] - p[:-1]); vy[:, 1:-1] -= cv * (p[:, 1:] - p[:, :-1])
    vz[:, :, 1:-1] -= cv * (p[:, :, 1:] - p[:, :, :-1])
    vx *= dvx; vy *= dvy; vz *= dvz
    vz[:, :, 0] = wmask * f32(vel((n + 0.5) * dt))          # baffle wall + piston
    p -= cp * ((vx[1:] - vx[:-1]) + (vy[:, 1:] - vy[:, :-1]) + (vz[:, :, 1:] - vz[:, :, :-1]))
    p *= damp
    # pressure at (0,0,r): cell centre z=(k+0.5)dx; average 4 centre cells (axis lies on a cell corner when nx even)
    rec[n] = float(p[ic - 1:ic + 1, jc - 1:jc + 1, kr].mean())
    if (n + 1) % args.ckpt == 0 or stop["flag"]:
        np.savez(ck, n=n + 1, rec=rec, p=xp.asnumpy(p) if args.gpu else p, vx=xp.asnumpy(vx) if args.gpu else vx,
                 vy=xp.asnumpy(vy) if args.gpu else vy, vz=xp.asnumpy(vz) if args.gpu else vz)
        if stop["flag"]: print(f"paused at step {n+1}/{nt}"); raise SystemExit(0)
if args.gpu: xp.cuda.Stream.null.synchronize()
wall = time.time() - t_start
rz = (kr + 0.5) * dx
t = (np.arange(nt) + 1) * dt
ana = rho * c * (vel(t - rz / c) - vel(t - np.sqrt(rz**2 + a**2) / c))
# compare in frequency domain (ratio to analytic), 100 Hz..fmax
F = np.fft.rfftfreq(nt * 4, dt); S = np.fft.rfft(rec, nt * 4); A_ = np.fft.rfft(ana, nt * 4)
m = (F > 100) & (F < args.fmax)
err = 20 * np.log10(np.abs(S[m]) / np.abs(A_[m]))
bands = {}
for lo, hi in [(100, 500), (500, 2000), (2000, 5000), (5000, args.fmax)]:
    mm = (F[m] >= lo) & (F[m] < hi)
    if mm.any(): bands[f"{lo}-{int(hi)}"] = [float(np.max(np.abs(err[mm]))), float(np.mean(err[mm]))]
res = dict(dx=dx, dt=dt, grid=[nx, ny, nz], cells=nx * ny * nz, steps=nt, gpu=args.gpu, seconds=round(wall, 1),
           Mcell_steps_per_s=round(nx * ny * nz * (nt - n0) / wall / 1e6, 1), r=rz, piston_area_ratio=area / (np.pi * a * a),
           err_dB_max_mean=bands)
json.dump(res, open(out / "result.json", "w"), indent=1)
np.savez(out / "trace.npz", t=t, fdtd=rec, analytic=ana)
if ck.exists(): os.remove(ck)
print(json.dumps(res, indent=1))
