"""#116: FDTD ring transfer functions of the real cone geometry (GPU/CuPy or CPU/NumPy, FP32).

Rigid infinite baffle at z=0; the cone cavity (straight cone, neck radius rn at depth -D, rim rc at z=0,
flat surround annulus rc..rs at z=0) opens to the front half-space. The moving surface is split into
rings by radius; for each ring k a run prescribes a Gaussian normal-velocity pulse on that ring's
staircase faces (face velocity = v_n * (n . e_face)), all other boundary faces are rigid.
Recorded: pressure at microphone points. Output per ring: trace + pulse -> H_k(f) = P/V_n.
Pausable: Ctrl+C after a finished ring keeps all finished rings (results saved per ring).

python fdtd_cone_rings.py --out DIR [--gpu] [--dx 0.004] [--rings 23] [--only k]
"""
import argparse, json, pathlib, time, signal
import numpy as np
ap = argparse.ArgumentParser()
ap.add_argument("--out", required=True); ap.add_argument("--gpu", action="store_true")
ap.add_argument("--dx", type=float, default=0.004); ap.add_argument("--rings", type=int, default=23)
ap.add_argument("--only", type=int, default=-1); ap.add_argument("--fmax", type=float, default=10000.0)
ap.add_argument("--rn", type=float, default=0.0195); ap.add_argument("--rc", type=float, default=0.122)
ap.add_argument("--rs", type=float, default=0.138); ap.add_argument("--depth", type=float, default=0.072)
ap.add_argument("--half", type=float, default=0.45); ap.add_argument("--zmax", type=float, default=1.05)
args = ap.parse_args()
xp = __import__("cupy") if args.gpu else np
out = pathlib.Path(args.out); out.mkdir(parents=True, exist_ok=True)
f32 = np.float32; rho, c = 1.204, 343.2
dx = args.dx; dt = 0.95 * dx / (c * np.sqrt(3)); nsp = 40
nx = ny = int(2 * args.half / dx) + 2 * nsp
zmin = -(args.depth + 0.02)
nzb = int(round(-zmin / dx)); nz = nzb + int(args.zmax / dx) + nsp
xc = (np.arange(nx) - nx / 2 + 0.5) * dx; yc = xc.copy(); zc = (np.arange(nz) - nzb + 0.5) * dx
X, Y = np.meshgrid(xc, yc, indexing="ij"); Rxy = np.hypot(X, Y)
rn, rc, rs, D = args.rn, args.rc, args.rs, args.depth
def cone_z(r):  # cone surface depth (negative) as function of radius; neck/dust cap flat at -D
    return np.where(r <= rn, -D, np.where(r <= rc, -D * (rc - r) / (rc - rn), 0.0))
zs = cone_z(Rxy)                                     # (nx, ny)
air = (zc[None, None, :] > zs[:, :, None]) & ((zc[None, None, :] > 0) | (Rxy[:, :, None] < rs))
air_x = air.astype(f32)
# cone normal (outward into air): for the cone part n = (-sin a * r_hat, cos a) with tan a = D/(rc-rn)
L = np.hypot(rc - rn, D); sa, ca = D / L, (rc - rn) / L
def normal(r):
    on_cone = (r > rn) & (r <= rc)
    nr_ = np.where(on_cone, -sa, 0.0); nz_ = np.where(on_cone, ca, 1.0); return nr_, nz_
# face masks: a face is "boundary" if exactly one side is air
def faces(axis):
    a = air
    if axis == 0: A1, A2 = a[:-1], a[1:]
    elif axis == 1: A1, A2 = a[:, :-1], a[:, 1:]
    else: A1, A2 = a[:, :, :-1], a[:, :, 1:]
    both = A1 & A2; bnd = A1 ^ A2
    sgn = np.where(A2 & ~A1, 1.0, np.where(A1 & ~A2, -1.0, 0.0))   # +1: air on the + side => wall moving +dir pushes air
    return both, bnd, sgn
# face centre positions
def face_r(axis):
    if axis == 0: fx = 0.5 * (xc[:-1] + xc[1:]); return np.hypot(fx[:, None], yc[None, :])[:, :, None] * np.ones((1, 1, nz)), fx[:, None, None] / np.maximum(np.hypot(fx[:, None], yc[None, :])[:, :, None], 1e-9)
    if axis == 1: fy = 0.5 * (yc[:-1] + yc[1:]); R_ = np.hypot(xc[:, None], fy[None, :])[:, :, None]; return R_ * np.ones((1, 1, nz)), fy[None, :, None] / np.maximum(R_, 1e-9)
    return (Rxy[:, :, None] * np.ones((1, 1, nz - 1))), None
edges = np.linspace(0, rs, args.rings + 1); edges[0] = -1
info = dict(dx=dx, dt=dt, grid=[nx, ny, nz], edges=edges.tolist(), rn=rn, rc=rc, rs=rs, depth=D)
# precompute per-axis: interior update mask, boundary sign*normal component, ring id
pre = []
for ax in range(3):
    both, bnd, sgn = faces(ax)
    R_, cos_dir = face_r(ax)
    nr_, nz_ = normal(R_)
    if ax == 2: comp = nz_
    else: comp = nr_ * cos_dir          # radial normal projected on x (or y)
    w = (bnd * comp).astype(f32)        # face velocity = v_n * n.e (sign handled by geometry of normal)
    ring = np.digitize(R_, edges) - 1
    # only faces that lie on the moving surface (not the baffle plane outside rs, not deep walls)
    zf = zc if ax != 2 else 0.5 * (zc[:-1] + zc[1:])
    moving = bnd & (R_ < rs) & (np.abs((zf[None, None, :] if True else 0) - cone_z(R_)) < 2.5 * dx)
    pre.append(dict(both=xp.asarray(both.astype(f32)), w=w * moving, ring=np.where(moving, ring, -1)))
mics = {"axis_1m": (0.0, 0.0, 1.0), "off30_1m": (0.5, 0.0, 0.866), "axis_0.1m": (0.0, 0.0, 0.1)}
mic_idx = {k: (int(np.argmin(np.abs(xc - v[0]))), int(np.argmin(np.abs(yc - v[1]))), int(np.argmin(np.abs(zc - v[2])))) for k, v in mics.items()}
T = 1.15 / c + 5e-3; nt = int(T / dt)
sig = 1.0 / (2 * np.pi * args.fmax / 2.5); t0 = 5 * sig
pulse = np.exp(-0.5 * (((np.arange(nt) + 0.5) * dt - t0) / sig) ** 2).astype(f32)
# absorbing layers (same as fdtd_piston)
def sig_prof(n, lo, hi):
    smax = 3.0 * c * np.log(1e4) / (2.0 * nsp * dx); i = np.arange(n) + 0.5; d = np.zeros(n)
    if lo: d = np.maximum(d, (nsp - i) / nsp)
    if hi: d = np.maximum(d, (i - (n - nsp)) / nsp)
    return (smax * np.clip(d, 0, 1) ** 3)
sgx = sig_prof(nx, 1, 1); sgz = sig_prof(nz, 0, 1)
fe = lambda s_: np.concatenate([[s_[0]], 0.5 * (s_[1:] + s_[:-1]), [s_[-1]]])
dvx = xp.asarray(np.exp(-fe(sgx) * dt).astype(f32)[1:-1, None, None]); dvy = xp.asarray(np.exp(-fe(sgx) * dt).astype(f32)[None, 1:-1, None])
dvz = xp.asarray(np.exp(-fe(sgz) * dt).astype(f32)[None, None, 1:-1])
damp = xp.asarray(np.exp(-(sgx[:, None, None] + sgx[None, :, None] + sgz[None, None, :]) * dt).astype(f32))
airx = xp.asarray(air_x)
cv = f32(dt / (rho * dx)); cp = f32(rho * c * c * dt / dx)
stop = {"f": False}; signal.signal(signal.SIGINT, lambda *_: stop.update(f=True))
json.dump(dict(info, mics=mics, nt=nt), open(out / "setup.json", "w"), indent=1)
rings = range(args.rings) if args.only < 0 else [args.only]
for k in rings:
    fn = out / f"ring_{k:02d}.npz"
    if fn.exists(): continue
    src = [xp.asarray(np.where(pre[a]["ring"] == k, pre[a]["w"], 0).astype(f32)) for a in range(3)]
    area = float(sum(np.abs(np.where(pre[a]["ring"] == k, pre[a]["w"], 0)).sum() for a in range(3)) * dx * dx)
    p = xp.zeros((nx, ny, nz), f32); vx = xp.zeros((nx - 1, ny, nz), f32); vy = xp.zeros((nx, ny - 1, nz), f32); vz = xp.zeros((nx, ny, nz - 1), f32)
    rec = {m: np.zeros(nt, f32) for m in mics}; recg = {m: xp.zeros(nt, f32) for m in mics}
    t1 = time.time()
    for n in range(nt):
        vx -= cv * (p[1:] - p[:-1]); vy -= cv * (p[:, 1:] - p[:, :-1]); vz -= cv * (p[:, :, 1:] - p[:, :, :-1])
        vx *= pre[0]["both"]; vy *= pre[1]["both"]; vz *= pre[2]["both"]
        vx *= dvx; vy *= dvy; vz *= dvz
        s_ = f32(pulse[n]); vx += src[0] * s_; vy += src[1] * s_; vz += src[2] * s_
        p_new = p.copy()
        p_new[1:-1] -= cp * (vx[1:] - vx[:-1]); p_new[0] -= cp * vx[0]; p_new[-1] += cp * vx[-1]
        p_new[:, 1:-1] -= cp * (vy[:, 1:] - vy[:, :-1]); p_new[:, 0] -= cp * vy[:, 0]; p_new[:, -1] += cp * vy[:, -1]
        p_new[:, :, 1:-1] -= cp * (vz[:, :, 1:] - vz[:, :, :-1]); p_new[:, :, 0] -= cp * vz[:, :, 0]; p_new[:, :, -1] += cp * vz[:, :, -1]
        p = p_new * damp * airx
        for m, (i, j, l) in mic_idx.items(): recg[m][n] = p[i, j, l]
    for m in mics: rec[m] = xp.asnumpy(recg[m]) if args.gpu else recg[m]
    np.savez(fn, pulse=pulse, area=area, seconds=time.time() - t1, **rec)
    print(f"ring {k}: area {area*1e4:.2f} cm2, {time.time()-t1:.1f} s", flush=True)
    if stop["f"]: print("paused after ring", k); break
