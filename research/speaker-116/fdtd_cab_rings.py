"""#116: FDTD ring transfer functions of the C12N in an open-back 1x12 combo cabinet (Blackface 1x12),
anechoic surroundings. FP32, GPU (CuPy) or CPU. Cone = thin rigid sheet (staircase, one voxel) whose
faces on BOTH sides carry the ring's normal velocity v_n*(n.e) -> front and back radiation together.
Geometry (metres): see GEOM; cabinet outer dims from a reproduction cabinet (16-7/8 x 24-3/16 x 9-1/2 in),
wall/baffle/back-panel/chassis sizes are documented assumptions. Pausable per ring (Ctrl+C), resumable.

python fdtd_cab_rings.py --out DIR [--gpu] [--dx 0.004] [--rings 12] [--tlen 0.045]
"""
import argparse, json, pathlib, time, signal
import numpy as np
ap = argparse.ArgumentParser()
ap.add_argument("--out", required=True); ap.add_argument("--gpu", action="store_true")
ap.add_argument("--dx", type=float, default=0.004); ap.add_argument("--rings", type=int, default=12)
ap.add_argument("--tlen", type=float, default=0.045); ap.add_argument("--fmax", type=float, default=10000.0)
ap.add_argument("--pad", type=float, default=0.30)
ap.add_argument("--only", type=int, default=-1); ap.add_argument("--noback", action="store_true", help="closed back (test)")
args = ap.parse_args()
xp = __import__("cupy") if args.gpu else np
out = pathlib.Path(args.out); out.mkdir(parents=True, exist_ok=True)
f32 = np.float32; rho, c = 1.204, 343.2; dx = args.dx; dt = 0.95 * dx / (c * np.sqrt(3)); nsp = 40
inch = 0.0254
GEOM = dict(W=24.1875 * inch, H=16.875 * inch, D=9.5 * inch, wall=0.019, baffle_t=0.012, speaker_dx=-1.0 * inch,
            speaker_y_from_bottom=0.17, chassis_h=0.10, chassis_d=0.20, back_top_h=0.12, back_bot_h=0.08, back_t=0.012,
            rn=0.0195, rc=0.122, rs=0.138, depth=0.072, cutout_r=0.1385, magnet_r=0.067, magnet_len=0.030, flange_to_plate=0.091,
            note="speaker at origin (x,y)=0, axis +z; baffle front face z=0; anechoic")
G = GEOM
# speaker centre at x=0,y=0 -> cabinet extents
x0c = -G["W"] / 2 - G["speaker_dx"]; x1c = x0c + G["W"]
y0c = -G["speaker_y_from_bottom"] - G["wall"]; y1c = y0c + G["H"]
z1c = 0.0; z0c = -G["D"]
pad = args.pad
xs = np.arange(x0c - pad, x1c + pad, dx); ys = np.arange(y0c - pad, y1c + pad, dx); zs_ = np.arange(z0c - pad, 1.10, dx)
xc = np.concatenate([xs[0] - dx * np.arange(nsp, 0, -1), xs, xs[-1] + dx * np.arange(1, nsp + 1)])
yc = np.concatenate([ys[0] - dx * np.arange(nsp, 0, -1), ys, ys[-1] + dx * np.arange(1, nsp + 1)])
zc = np.concatenate([zs_[0] - dx * np.arange(nsp, 0, -1), zs_, zs_[-1] + dx * np.arange(1, nsp + 1)])
nx, ny, nz = len(xc), len(yc), len(zc)
X, Y = np.meshgrid(xc, yc, indexing="ij"); R2 = np.hypot(X, Y)
Z = zc[None, None, :]
inside_x = (X > x0c) & (X < x1c); inside_y = (Y > y0c) & (Y < y1c)
solid = np.zeros((nx, ny, nz), bool)
w = G["wall"]
shell = (inside_x & inside_y)[:, :, None] & ((Z > z0c) & (Z < z1c)) & \
        ~(((X > x0c + w) & (X < x1c - w) & (Y > y0c + w) & (Y < y1c - w))[:, :, None])
solid |= shell
zb0 = -G["baffle_t"]
baffle = ((X > x0c + w) & (X < x1c - w) & (Y > y0c + w) & (Y < y1c - w - G["chassis_h"]))[:, :, None] & (Z > zb0) & (Z < 0) & (R2 > G["cutout_r"])[:, :, None]
solid |= baffle
# control panel / chassis block at the top inside (rigid)
chassis = ((X > x0c + w) & (X < x1c - w) & (Y > y1c - w - G["chassis_h"]) & (Y < y1c - w))[:, :, None] & (Z > -G["chassis_d"]) & (Z < 0)
solid |= chassis
# back panels (open middle)
zbk = z0c + G["back_t"]
back_top = ((X > x0c) & (X < x1c) & (Y > y1c - G["back_top_h"]) & (Y < y1c))[:, :, None] & (Z > z0c) & (Z < zbk)
back_bot = ((X > x0c) & (X < x1c) & (Y > y0c) & (Y < y0c + G["back_bot_h"]))[:, :, None] & (Z > z0c) & (Z < zbk)
solid |= back_top | back_bot
if args.noback:
    solid |= ((X > x0c) & (X < x1c) & (Y > y0c) & (Y < y1c))[:, :, None] & (Z > z0c) & (Z < zbk)
# speaker: rim plane at baffle back face
zr = zb0
rn, rc, rs, D = G["rn"], G["rc"], G["rs"], G["depth"]
def cone_z(r): return np.where(r <= rn, zr - D, np.where(r <= rc, zr - D * (rc - r) / (rc - rn), zr))
zsurf = cone_z(R2)
sheet = (R2 < rs)[:, :, None] & (np.abs(Z - zsurf[:, :, None]) <= 0.5 * dx + 1e-9)
# make the sheet watertight in z: fill gaps between neighbouring columns
for sh in [(1, 0), (-1, 0), (0, 1), (0, -1)]:
    zn = np.roll(np.roll(zsurf, sh[0], 0), sh[1], 1)
    lo = np.minimum(zsurf, zn); hi = np.maximum(zsurf, zn)
    sheet |= (R2 < rs)[:, :, None] & (Z >= lo[:, :, None] - 0.5 * dx) & (Z <= hi[:, :, None] + 0.5 * dx) & (np.abs(zsurf - zn) > dx)[:, :, None]
solid |= sheet
zplate = zr - G["flange_to_plate"]
magnet = (R2 < G["magnet_r"])[:, :, None] & (Z < zplate) & (Z > zplate - G["magnet_len"])
solid |= magnet
air = ~solid
# moving faces: boundary faces adjacent to sheet cells
L = np.hypot(rc - rn, D); sa, ca = D / L, (rc - rn) / L
edges = np.linspace(0, rs, args.rings + 1); edges[0] = -1
pre = []
for ax in range(3):
    if ax == 0: A1, A2, S1, S2 = air[:-1], air[1:], sheet[:-1], sheet[1:]; fxp = 0.5 * (xc[:-1] + xc[1:]); FX, FY = np.meshgrid(fxp, yc, indexing="ij")
    elif ax == 1: A1, A2, S1, S2 = air[:, :-1], air[:, 1:], sheet[:, :-1], sheet[:, 1:]; fyp = 0.5 * (yc[:-1] + yc[1:]); FX, FY = np.meshgrid(xc, fyp, indexing="ij")
    else: A1, A2, S1, S2 = air[:, :, :-1], air[:, :, 1:], sheet[:, :, :-1], sheet[:, :, 1:]; FX, FY = X, Y
    both = A1 & A2
    mov = (A1 & S2) | (A2 & S1)
    Rf = np.hypot(FX, FY)
    on_cone = (Rf > rn) & (Rf <= rc)
    nr_ = np.where(on_cone, -sa, 0.0); nz_ = np.where(on_cone, ca, 1.0)
    if ax == 0: comp = nr_ * FX / np.maximum(Rf, 1e-9)
    elif ax == 1: comp = nr_ * FY / np.maximum(Rf, 1e-9)
    else: comp = nz_
    ring = np.digitize(Rf, edges) - 1
    wgt = (mov * comp[:, :, None]).astype(f32)
    pre.append(dict(both=xp.asarray(both.astype(f32)), w=wgt, ring=np.where(mov, ring[:, :, None], -1)))
mics = {"close_2.5cm_r4cm": (0.04, 0.0, 0.025), "close_2.5cm_axis": (0.0, 0.0, 0.025), "front_1m": (0.0, 0.0, 1.0),
        "front_1m_30deg": (0.5, 0.0, 0.866), "back_0.3m": (0.0, 0.0, z0c - 0.25)}
mic_idx = {k: (int(np.argmin(np.abs(xc - v[0]))), int(np.argmin(np.abs(yc - v[1]))), int(np.argmin(np.abs(zc - v[2])))) for k, v in mics.items()}
nt = int(args.tlen / dt)
sig = 1.0 / (2 * np.pi * args.fmax / 2.5); t0 = 5 * sig
pulse = np.exp(-0.5 * (((np.arange(nt) + 0.5) * dt - t0) / sig) ** 2).astype(f32)
def sig_prof(n):
    smax = 3.0 * c * np.log(1e4) / (2.0 * nsp * dx); i = np.arange(n) + 0.5
    d = np.maximum((nsp - i) / nsp, (i - (n - nsp)) / nsp); return smax * np.clip(d, 0, 1) ** 3
sx, sy, sz = sig_prof(nx), sig_prof(ny), sig_prof(nz)
fe = lambda s_: 0.5 * (s_[1:] + s_[:-1])
dvx = xp.asarray(np.exp(-fe(sx) * dt).astype(f32)[:, None, None]); dvy = xp.asarray(np.exp(-fe(sy) * dt).astype(f32)[None, :, None])
dvz = xp.asarray(np.exp(-fe(sz) * dt).astype(f32)[None, None, :])
damp = xp.asarray(np.exp(-(sx[:, None, None] + sy[None, :, None] + sz[None, None, :]) * dt).astype(f32))
airx = xp.asarray(air.astype(f32))
cv = f32(dt / (rho * dx)); cp = f32(rho * c * c * dt / dx)
stop = {"f": False}; signal.signal(signal.SIGINT, lambda *_: stop.update(f=True))
json.dump(dict(GEOM, dx=dx, dt=dt, grid=[nx, ny, nz], nt=nt, edges=edges.tolist(), mics=mics, noback=args.noback), open(out / "setup.json", "w"), indent=1)
print(f"grid {nx}x{ny}x{nz} = {nx*ny*nz/1e6:.1f} M cells, {nt} steps", flush=True)
for k in (range(args.rings) if args.only < 0 else [args.only]):
    fn = out / f"ring_{k:02d}.npz"
    if fn.exists(): continue
    src = [xp.asarray(np.where(pre[a]["ring"] == k, pre[a]["w"], 0).astype(f32)) for a in range(3)]
    area = float(sum(np.abs(np.where(pre[a]["ring"] == k, pre[a]["w"], 0)).sum() for a in range(3)) * dx * dx)
    p = xp.zeros((nx, ny, nz), f32); vx = xp.zeros((nx - 1, ny, nz), f32); vy = xp.zeros((nx, ny - 1, nz), f32); vz = xp.zeros((nx, ny, nz - 1), f32)
    recg = {m: xp.zeros(nt, f32) for m in mics}; t1 = time.time()
    for n in range(nt):
        vx -= cv * (p[1:] - p[:-1]); vy -= cv * (p[:, 1:] - p[:, :-1]); vz -= cv * (p[:, :, 1:] - p[:, :, :-1])
        vx *= pre[0]["both"]; vy *= pre[1]["both"]; vz *= pre[2]["both"]
        vx *= dvx; vy *= dvy; vz *= dvz
        s_ = f32(pulse[n]); vx += src[0] * s_; vy += src[1] * s_; vz += src[2] * s_
        div = xp.zeros_like(p)
        div[1:] += vx; div[:-1] -= vx; div[:, 1:] += vy; div[:, :-1] -= vy; div[:, :, 1:] += vz; div[:, :, :-1] -= vz
        p = (p + cp * div) * damp * airx
        for m, (i, j, l) in mic_idx.items(): recg[m][n] = p[i, j, l]
    rec = {m: (xp.asnumpy(v) if args.gpu else v) for m, v in recg.items()}
    np.savez(fn, pulse=pulse, area=area, seconds=time.time() - t1, **rec)
    print(f"ring {k}: area {area*1e4:.1f} cm2 (both sides), {time.time()-t1:.1f} s", flush=True)
    if stop["f"]: print("paused after ring", k); break
