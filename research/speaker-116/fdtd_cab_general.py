"""#116: FDTD ring transfer functions for any factory cabinet (config/cabs.json + config/drivers.json).
Generalisation of fdtd_cab_rings.py (same physics, same update loop): rectangular rigid box, flat baffle
at the front, N identical drivers rear-mounted in cutouts, open back (top/bottom panels) or closed back,
chassis block in the top, per-driver magnet block. All drivers radiate ring k in phase with the same
velocity (identical drivers on one signal; mutual coupling of the cone velocities neglected), so the
ring superposition p = sum_k V_k H_k of make_ir still holds. Cone = thin rigid sheet carrying v_n on
both faces (front and back radiation). Anechoic. Pausable per ring (Ctrl+C), resumable.

python fdtd_cab_general.py --cab Tweed4x10 --out DIR [--gpu | --fast | --cpu] [--dx 0.004] [--rings 12]
"""
import argparse, json, pathlib, time, signal
import numpy as np, sys
sys.path.insert(0, str(pathlib.Path(__file__).parent))
here = pathlib.Path(__file__).parent
ap = argparse.ArgumentParser()
ap.add_argument("--cab", required=True); ap.add_argument("--out", required=True); ap.add_argument("--gpu", action="store_true")
ap.add_argument("--dx", type=float, default=0.004); ap.add_argument("--rings", type=int, default=12)
ap.add_argument("--tlen", type=float, default=0.035); ap.add_argument("--fmax", type=float, default=10000.0)
ap.add_argument("--pad", type=float, default=0.20); ap.add_argument("--front", type=float, default=1.10)
ap.add_argument("--only", type=int, default=-1); ap.add_argument("--geom_only", action="store_true")
ap.add_argument("--fast", action="store_true", help="fused CUDA kernel (fdtd_kernel.py), implies --gpu")
ap.add_argument("--cpu", action="store_true", help="OpenMP loop on the host (fdtd_cpu.py), half domain for symmetric cabinets")
args = ap.parse_args()
use_cpu = args.cpu
if args.cpu: args.fast = True   # same host-side geometry arrays as the fused kernel
if args.fast: args.gpu = False   # geometry/arrays on the host; the kernel module moves them to the GPU
cab = json.load(open(here / "config/cabs.json"))[args.cab]; drv = json.load(open(here / "config/drivers.json"))[cab["driver"]]
xp = __import__("cupy") if args.gpu else np
out = pathlib.Path(args.out); out.mkdir(parents=True, exist_ok=True)
f32 = np.float32; rho, c = 1.204, 343.2; dx = args.dx; dt = 0.95 * dx / (c * np.sqrt(3)); nsp = 40
W, H, Dc, w, bt = cab["W"], cab["H"], cab["D"], cab["wall"], cab["baffle_t"]
x0c, x1c, y0c, y1c, z0c, z1c = -W / 2, W / 2, 0.0, H, -Dc, 0.0
pad = args.pad
xs = np.arange(x0c - pad, x1c + pad, dx); ys = np.arange(y0c - pad, y1c + pad, dx); zs_ = np.arange(z0c - pad, args.front, dx)
ext = lambda a: np.concatenate([a[0] - dx * np.arange(nsp, 0, -1), a, a[-1] + dx * np.arange(1, nsp + 1)])
xc, yc, zc = ext(xs), ext(ys), ext(zs_)
nx, ny, nz = len(xc), len(yc), len(zc)
X, Y = np.meshgrid(xc, yc, indexing="ij"); Z = zc[None, None, :]
inner = (X > x0c + w) & (X < x1c - w) & (Y > y0c + w) & (Y < y1c - w)
outer = (X > x0c) & (X < x1c) & (Y > y0c) & (Y < y1c)
solid = (outer & ~inner)[:, :, None] & (Z > z0c) & (Z < z1c)
spk = np.array(cab["speakers"]); nd = len(spk)
Rd = np.stack([np.hypot(X - sx, Y - sy) for sx, sy in spk])          # distance to each driver axis
Rmin = Rd.min(0); idrv = Rd.argmin(0)
ch = cab.get("chassis")
ytop_baffle = y1c - w - (ch["h"] if ch else 0.0)
baffle = (inner & (Y < ytop_baffle) & (Rmin > cab["cutout_r"]))[:, :, None] & (Z > -bt) & (Z < 0)
if not ch: baffle = (inner & (Rmin > cab["cutout_r"]))[:, :, None] & (Z > -bt) & (Z < 0)
solid |= baffle
if ch: solid |= (inner & (Y > y1c - w - ch["h"]))[:, :, None] & (Z > -ch["d"]) & (Z < 0)
bk = cab["back"]; btk = bk["t"] if isinstance(bk, dict) else cab["back_t"]; zbk = z0c + btk
if bk == "closed":
    solid |= outer[:, :, None] & (Z > z0c) & (Z < zbk)
else:
    solid |= (outer & (Y > y1c - bk["top_h"]))[:, :, None] & (Z > z0c) & (Z < zbk)
    solid |= (outer & (Y < y0c + bk["bot_h"]))[:, :, None] & (Z > z0c) & (Z < zbk)
zr = -bt
rn, rcn, rs, Dp = drv["r_neck"], drv["r_cone"], drv["rs"], drv["depth"]
def cone_z(r): return np.where(r <= rn, zr - Dp, np.where(r <= rcn, zr - Dp * (rcn - r) / (rcn - rn), zr))
sheet = np.zeros_like(solid)
for d in range(nd):
    R2 = Rd[d]; zsurf = cone_z(R2)
    sh_ = (R2 < rs)[:, :, None] & (np.abs(Z - zsurf[:, :, None]) <= 0.5 * dx + 1e-9)
    for s in [(1, 0), (-1, 0), (0, 1), (0, -1)]:
        zn = np.roll(np.roll(zsurf, s[0], 0), s[1], 1); lo = np.minimum(zsurf, zn); hi = np.maximum(zsurf, zn)
        sh_ |= (R2 < rs)[:, :, None] & (Z >= lo[:, :, None] - 0.5 * dx) & (Z <= hi[:, :, None] + 0.5 * dx) & (np.abs(zsurf - zn) > dx)[:, :, None]
    sheet |= sh_
    zplate = zr - drv["flange_to_plate"]
    solid |= (R2 < drv["magnet_r"])[:, :, None] & (Z < zplate) & (Z > zplate - drv["magnet_len"])
solid |= sheet
air = ~solid
L = np.hypot(rcn - rn, Dp); sa, ca = Dp / L, (rcn - rn) / L
edges = np.linspace(0, rs, args.rings + 1); edges[0] = -1
pre = []
for ax in range(3):
    if ax == 0:
        A1, A2, S1, S2 = air[:-1], air[1:], sheet[:-1], sheet[1:]; FX, FY = np.meshgrid(0.5 * (xc[:-1] + xc[1:]), yc, indexing="ij")
    elif ax == 1:
        A1, A2, S1, S2 = air[:, :-1], air[:, 1:], sheet[:, :-1], sheet[:, 1:]; FX, FY = np.meshgrid(xc, 0.5 * (yc[:-1] + yc[1:]), indexing="ij")
    else:
        A1, A2, S1, S2 = air[:, :, :-1], air[:, :, 1:], sheet[:, :, :-1], sheet[:, :, 1:]; FX, FY = X, Y
    both = A1 & A2; mov = (A1 & S2) | (A2 & S1)
    Rf = np.stack([np.hypot(FX - sx, FY - sy) for sx, sy in spk]); k_ = Rf.argmin(0); Rf1 = Rf.min(0)
    DX = FX - spk[k_, 0]; DY = FY - spk[k_, 1]
    on_cone = (Rf1 > rn) & (Rf1 <= rcn)
    nr_ = np.where(on_cone, -sa, 0.0); nz_ = np.where(on_cone, ca, 1.0)
    comp = nr_ * DX / np.maximum(Rf1, 1e-9) if ax == 0 else (nr_ * DY / np.maximum(Rf1, 1e-9) if ax == 1 else nz_)
    ring = np.digitize(Rf1, edges) - 1
    pre.append(dict(both=None if args.fast else xp.asarray(both.astype(f32)), both_u8=both.astype(np.uint8) if args.fast else None,
                    w=(mov * comp[:, :, None]).astype(f32), ring=np.where(mov, ring[:, :, None], -1).astype(np.int8)))
s0 = spk[0]; ycen = float(spk[:, 1].mean())
mics = {"close_2.5cm_r4cm": (s0[0] + 0.04, s0[1], 0.025), "close_2.5cm_axis": (s0[0], s0[1], 0.025),
        "front_1m": (0.0, ycen, 1.0), "front_1m_30deg": (0.5, ycen, 0.866), "back_0.3m": (0.0, ycen, z0c - 0.25)}
mic_idx = {k: (int(np.argmin(np.abs(xc - v[0]))), int(np.argmin(np.abs(yc - v[1]))), int(np.argmin(np.abs(zc - v[2])))) for k, v in mics.items()}
nt = int(args.tlen / dt)
setup = dict(cab=args.cab, cabinet=cab, driver_name=cab["driver"], driver=drv, rc=rcn, rs=rs, dx=dx, dt=dt, grid=[nx, ny, nz], nt=nt,
             edges=edges.tolist(), mics=mics, n_drivers=nd)
json.dump(setup, open(out / "setup.json", "w"), indent=1)
print(f"{args.cab}: grid {nx}x{ny}x{nz} = {nx*ny*nz/1e6:.1f} M cells, {nt} steps, {nd} driver(s)", flush=True)
if args.geom_only:
    import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
    fig, axs = plt.subplots(1, 3, figsize=(15, 5))
    j0 = mic_idx["close_2.5cm_axis"][1]; i0 = mic_idx["close_2.5cm_axis"][0]; l0 = int(np.argmin(np.abs(zc + bt / 2)))
    axs[0].imshow(solid[:, j0, :].T, origin="lower", extent=[xc[0], xc[-1], zc[0], zc[-1]]); axs[0].set_title("xz through driver 0")
    axs[1].imshow(solid[i0, :, :].T, origin="lower", extent=[yc[0], yc[-1], zc[0], zc[-1]]); axs[1].set_title("yz through driver 0")
    axs[2].imshow(solid[:, :, l0].T, origin="lower", extent=[xc[0], xc[-1], yc[0], yc[-1]]); axs[2].set_title("xy baffle plane")
    fig.savefig(out / "geom.png", dpi=80); raise SystemExit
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
airx = None if args.fast else xp.asarray(air.astype(f32))
cv = f32(dt / (rho * dx)); cp = f32(rho * c * c * dt / dx)
stop = {"f": False}; signal.signal(signal.SIGINT, lambda *_: stop.update(f=True))
def run_ring(src):
    """Same update loop as fdtd_cab_rings.py (drop-in point for a fused kernel)."""
    p = xp.zeros((nx, ny, nz), f32); vx = xp.zeros((nx - 1, ny, nz), f32); vy = xp.zeros((nx, ny - 1, nz), f32); vz = xp.zeros((nx, ny, nz - 1), f32)
    recg = {m: xp.zeros(nt, f32) for m in mics}
    for n in range(nt):
        vx -= cv * (p[1:] - p[:-1]); vy -= cv * (p[:, 1:] - p[:, :-1]); vz -= cv * (p[:, :, 1:] - p[:, :, :-1])
        vx *= pre[0]["both"]; vy *= pre[1]["both"]; vz *= pre[2]["both"]
        vx *= dvx; vy *= dvy; vz *= dvz
        s_ = f32(pulse[n]); vx += src[0] * s_; vy += src[1] * s_; vz += src[2] * s_
        div = xp.zeros_like(p)
        div[1:] += vx; div[:-1] -= vx; div[:, 1:] += vy; div[:, :-1] -= vy; div[:, :, 1:] += vz; div[:, :, :-1] -= vz
        p = (p + cp * div) * damp * airx
        for m, (i, j, l) in mic_idx.items(): recg[m][n] = p[i, j, l]
    return {m: (xp.asnumpy(v) if args.gpu else v) for m, v in recg.items()}
for k in (range(args.rings) if args.only < 0 else [args.only]):
    fn = out / f"ring_{k:02d}.npz"
    if fn.exists(): continue
    src = None if args.fast else [xp.asarray(np.where(pre[a]["ring"] == k, pre[a]["w"], 0).astype(f32)) for a in range(3)]
    area = float(sum(np.abs(np.where(pre[a]["ring"] == k, pre[a]["w"], 0)).sum() for a in range(3)) * dx * dx)
    t1 = time.time()
    if use_cpu:
        import fdtd_cpu
        rec = fdtd_cpu.run_ring(pre, k, air, pulse, sx, sy, sz, dvx, dvy, dvz, dt, cv, cp, mic_idx, (nx, ny, nz), xc)
    elif args.fast:
        import fdtd_kernel
        rec, _ = fdtd_kernel.run_ring(pre, k, air, pulse, damp, dvx, dvy, dvz, cv, cp, mic_idx, (nx, ny, nz), dx)
    else: rec = run_ring(src)
    np.savez(fn, pulse=pulse, area=area, seconds=time.time() - t1, **rec)
    print(f"ring {k}: area {area*1e4:.1f} cm2 (both sides, all drivers), {time.time()-t1:.1f} s", flush=True)
    if stop["f"]: print("paused after ring", k); break
