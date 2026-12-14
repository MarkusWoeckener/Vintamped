"""Fused CUDA time loop for the #116 FDTD (written on the RTX 5060 Ti, commit 48f60ff; bit-identical to the
CuPy loop: same update order, FP32, no FMA contraction). Used by fdtd_cab_general.py --fast."""
import numpy as np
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
_mod = None
def run_ring(pre, k, air, pulse, damp, dvx, dvy, dvz, cv, cp, mic_idx, shape, dx):
    global _mod
    if _mod is None: _mod = cp_.RawModule(code=_SRC, options=("--fmad=false",))
    k_v, k_src, k_p, k_rec = (_mod.get_function(n) for n in ("upd_v", "add_src", "upd_p", "rec_mics"))
    nx, ny, nz = shape; f32 = np.float32; i32 = np.int32; nt = len(pulse)
    bmask = [cp_.asarray(p_["both_u8"]) for p_ in pre]
    air_u8 = cp_.asarray(air.astype(np.uint8))
    damp_g = cp_.asarray(damp)
    dv = [cp_.asarray(np.ascontiguousarray(d.ravel())) for d in (dvx, dvy, dvz)]
    mnames = list(mic_idx); mi = cp_.asarray(np.array([np.ravel_multi_index(mic_idx[m], shape) for m in mnames], np.int64))
    N = nx * ny * nz; TB = 256; GB = (N + TB - 1) // TB
    srcs = []; area = 0.0
    for a in range(3):
        wk = np.where(pre[a]["ring"] == k, pre[a]["w"], 0).astype(f32)
        area += float(np.abs(wk).sum()); nzi = np.flatnonzero(wk)
        srcs.append((cp_.asarray(nzi.astype(np.int64)), cp_.asarray(wk.ravel()[nzi]), len(nzi)))
    area *= dx * dx
    p = cp_.zeros(shape, f32); vx = cp_.zeros((nx - 1, ny, nz), f32); vy = cp_.zeros((nx, ny - 1, nz), f32); vz = cp_.zeros((nx, ny, nz - 1), f32)
    recg = cp_.zeros((len(mnames), nt), f32)
    for n in range(nt):
        k_v((GB,), (TB,), (vx, vy, vz, p, bmask[0], bmask[1], bmask[2], dv[0], dv[1], dv[2], f32(cv), i32(nx), i32(ny), i32(nz)))
        s_ = f32(pulse[n])
        for vv, (ix, ww, ns) in zip((vx, vy, vz), srcs):
            if ns: k_src(((ns + 255) // 256,), (256,), (vv, ix, ww, i32(ns), s_))
        k_p((GB,), (TB,), (p, vx, vy, vz, damp_g, air_u8, f32(cp), i32(nx), i32(ny), i32(nz)))
        k_rec((1,), (32,), (p, mi, recg, i32(len(mnames)), i32(nt), i32(n)))
    cp_.cuda.Stream.null.synchronize()
    rh = cp_.asnumpy(recg)
    del p, vx, vy, vz, bmask, air_u8, damp_g; cp_.get_default_memory_pool().free_all_blocks()
    return {m: rh[q] for q, m in enumerate(mnames)}, area
