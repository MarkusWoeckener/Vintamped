"""#116 (fused CUDA kernel variant, see bottom): FDTD ring transfer functions of the C12N in an open-back 1x12 combo cabinet (Blackface 1x12),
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
# ---- fused CUDA time loop (drop-in for the CuPy loop above; same update order, FP32, no FMA contraction) ----
if not args.gpu:
    raise SystemExit("fast variant needs --gpu")
import cupy as cp_
_SRC = r'''
extern "C" {
__global__ void upd_v(float* __restrict__ vx, float* __restrict__ vy, float* __restrict__ vz,
                      const float* __restrict__ p,
                      const unsigned char* __restrict__ bx, const unsigned char* __restrict__ by, const unsigned char* __restrict__ bz,
                      const float* __restrict__ dvx, const float* __restrict__ dvy, const float* __restrict__ dvz,
                      float cv, int nx, int ny, int nz)
{
    long long idx = (long long)blockIdx.x * blockDim.x + threadIdx.x;
    long long N = (long long)nx * ny * nz;
    if (idx >= N) return;
    int k = (int)(idx % nz); long long t = idx / nz; int j = (int)(t % ny); int i = (int)(t / ny);
    float pc = p[idx];
    if (i < nx - 1) {
        float d = p[idx + (long long)ny * nz] - pc;
        float v = vx[idx]; v = __fsub_rn(v, __fmul_rn(cv, d));
        v = bx[idx] ? v : 0.0f * v; v = __fmul_rn(v, dvx[i]); vx[idx] = v;
    }
    if (j < ny - 1) {
        long long iy = ((long long)i * (ny - 1) + j) * nz + k;
        float d = p[idx + nz] - pc;
        float v = vy[iy]; v = __fsub_rn(v, __fmul_rn(cv, d));
        v = by[iy] ? v : 0.0f * v; v = __fmul_rn(v, dvy[j]); vy[iy] = v;
    }
    if (k < nz - 1) {
        long long iz = ((long long)i * ny + j) * (nz - 1) + k;
        float d = p[idx + 1] - pc;
        float v = vz[iz]; v = __fsub_rn(v, __fmul_rn(cv, d));
        v = bz[iz] ? v : 0.0f * v; v = __fmul_rn(v, dvz[k]); vz[iz] = v;
    }
}
__global__ void add_src(float* __restrict__ v, const long long* __restrict__ ix, const float* __restrict__ w, int n, float s)
{
    int t = blockIdx.x * blockDim.x + threadIdx.x;
    if (t < n) v[ix[t]] = __fadd_rn(v[ix[t]], __fmul_rn(w[t], s));
}
__global__ void upd_p(float* __restrict__ p, const float* __restrict__ vx, const float* __restrict__ vy, const float* __restrict__ vz,
                      const float* __restrict__ damp, const unsigned char* __restrict__ air,
                      float cp, int nx, int ny, int nz)
{
    long long idx = (long long)blockIdx.x * blockDim.x + threadIdx.x;
    long long N = (long long)nx * ny * nz;
    if (idx >= N) return;
    int k = (int)(idx % nz); long long t = idx / nz; int j = (int)(t % ny); int i = (int)(t / ny);
    // same accumulation order as the CuPy reference: +vx[i-1], -vx[i], +vy[j-1], -vy[j], +vz[k-1], -vz[k]
    float div = 0.0f;
    if (i >= 1) div = __fadd_rn(div, vx[idx - (long long)ny * nz]);
    if (i < nx - 1) div = __fsub_rn(div, vx[idx]);
    long long iy = ((long long)i * (ny - 1) + j) * nz + k;
    if (j >= 1) div = __fadd_rn(div, vy[iy - nz]);
    if (j < ny - 1) div = __fsub_rn(div, vy[iy]);
    long long iz = ((long long)i * ny + j) * (nz - 1) + k;
    if (k >= 1) div = __fadd_rn(div, vz[iz - 1]);
    if (k < nz - 1) div = __fsub_rn(div, vz[iz]);
    float v = __fadd_rn(p[idx], __fmul_rn(cp, div));
    v = __fmul_rn(v, damp[idx]);
    p[idx] = air[idx] ? v : 0.0f * v;
}
__global__ void rec_mics(const float* __restrict__ p, const long long* __restrict__ mi, float* __restrict__ rec, int nm, int nt, int n)
{
    int t = threadIdx.x;
    if (t < nm) rec[(long long)t * nt + n] = p[mi[t]];
}
}
'''
_mod = cp_.RawModule(code=_SRC, options=("--fmad=false",))
k_v, k_src, k_p, k_rec = (_mod.get_function(n) for n in ("upd_v", "add_src", "upd_p", "rec_mics"))
bmask = [cp_.asarray(cp_.asnumpy(pre[a]["both"]).astype(np.uint8)) for a in range(3)]
for a in range(3): pre[a]["both"] = None
air_u8 = cp_.asarray(air.astype(np.uint8)); del airx
dvx1 = cp_.ascontiguousarray(dvx.ravel()); dvy1 = cp_.ascontiguousarray(dvy.ravel()); dvz1 = cp_.ascontiguousarray(dvz.ravel())
mnames = list(mics); mi = cp_.asarray(np.array([np.ravel_multi_index(mic_idx[m], (nx, ny, nz)) for m in mnames], np.int64))
N = nx * ny * nz; TB = 256; GB = (N + TB - 1) // TB
i32 = np.int32
for k in (range(args.rings) if args.only < 0 else [args.only]):
    fn = out / f"ring_{k:02d}.npz"
    if fn.exists(): continue
    srcs = []
    area = 0.0
    for a in range(3):
        wk = np.where(pre[a]["ring"] == k, pre[a]["w"], 0).astype(f32)
        area += float(np.abs(wk).sum())
        nzi = np.flatnonzero(wk)
        srcs.append((cp_.asarray(nzi.astype(np.int64)), cp_.asarray(wk.ravel()[nzi]), len(nzi)))
    area *= dx * dx
    p = cp_.zeros((nx, ny, nz), f32); vx = cp_.zeros((nx - 1, ny, nz), f32); vy = cp_.zeros((nx, ny - 1, nz), f32); vz = cp_.zeros((nx, ny, nz - 1), f32)
    recg = cp_.zeros((len(mnames), nt), f32); t1 = time.time()
    for n in range(nt):
        k_v((GB,), (TB,), (vx, vy, vz, p, bmask[0], bmask[1], bmask[2], dvx1, dvy1, dvz1, cv, i32(nx), i32(ny), i32(nz)))
        s_ = f32(pulse[n])
        for vv, (ix, ww, ns) in zip((vx, vy, vz), srcs):
            if ns: k_src(((ns + 255) // 256,), (256,), (vv, ix, ww, i32(ns), s_))
        k_p((GB,), (TB,), (p, vx, vy, vz, damp, air_u8, cp, i32(nx), i32(ny), i32(nz)))
        k_rec((1,), (32,), (p, mi, recg, i32(len(mnames)), i32(nt), i32(n)))
    cp_.cuda.Stream.null.synchronize()
    rh = cp_.asnumpy(recg); rec = {m: rh[q] for q, m in enumerate(mnames)}
    np.savez(fn, pulse=pulse, area=area, seconds=time.time() - t1, **rec)
    print(f"ring {k}: area {area*1e4:.1f} cm2 (both sides), {time.time()-t1:.1f} s", flush=True)
    if stop["f"]: print("paused after ring", k); break
