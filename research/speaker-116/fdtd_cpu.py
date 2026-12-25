"""CPU time loop (fdtd_cpu.c, OpenMP) for fdtd_cab_general.py --cpu. A cabinet that is mirror symmetric
about x = 0 is solved on the half x < 0 only: the plane between the two centre nodes is then a rigid wall
(no flow through a symmetry plane), and microphones at x > 0 are read at their mirror position."""
import ctypes, pathlib, subprocess, tempfile
import numpy as np
here = pathlib.Path(__file__).parent
def lib():
    so, c = pathlib.Path(tempfile.gettempdir()) / "vintamped_fdtd_loop.so", here / "fdtd_cpu.c"
    if not so.exists() or so.stat().st_mtime < c.stat().st_mtime:
        subprocess.check_call(["gcc", "-O3", "-march=native", "-fopenmp", "-shared", "-fPIC", "-o", str(so), str(c)])
    return ctypes.CDLL(str(so))
def half_width(pre, air, xc):
    """Number of x nodes below 0 if the grid and geometry are symmetric about x = 0, else None."""
    h = int(np.searchsorted(xc, 0.0))
    if abs(xc[h] + xc[h - 1]) > 1e-9: return None
    n = min(h, len(xc) - h)
    lo, hi = air[h - n:h], air[h:h + n][::-1]
    if not np.array_equal(lo, hi): return None
    for a in (1, 2):
        w = pre[a]["w"]
        if not np.allclose(w[h - n:h], w[h:h + n][::-1], atol=1e-6): return None
    return h
def run_ring(pre, k, air, pulse, sx, sy, sz, dvx, dvy, dvz, dt, cv, cp, mic_idx, shape, xc):
    nx, ny, nz = shape; h = half_width(pre, air, xc); nh = h or nx
    mask = np.zeros((nh, ny, nz), np.uint8)
    q = min(nh, nx - 1)
    mask[:q] |= pre[0]["both_u8"][:q]
    if h: mask[nh - 1] &= 0xFE                       # symmetry plane = closed face
    mask[:, :-1] |= pre[1]["both_u8"][:nh] << 1; mask[:, :, :-1] |= pre[2]["both_u8"][:nh] << 2
    mask |= air[:nh].astype(np.uint8) << 3
    I = np.int64; six, sw, sf = [], [], []
    for a in range(3):
        w = np.where(pre[a]["ring"][:nh] == k, pre[a]["w"][:nh], 0)
        if a == 0 and h: w[nh - 1:] = 0
        ii, jj, kk = np.nonzero(w); six.append(((ii * ny + jj) * nz + kk).astype(I)); sw.append(w[ii, jj, kk].astype(np.float32))
        sf.append(np.searchsorted(ii, np.arange(nh + 1)).astype(I))
    mics = [((2 * h - 1 - i) if h and i >= h else i, j, l) for i, j, l in mic_idx.values()]
    mi = np.array([(i * ny + j) * nz + l for i, j, l in mics], I)
    nt = len(pulse); rec = np.zeros((len(mi), nt), np.float32); f32 = np.float32
    arr = lambda x: np.ascontiguousarray(x, f32).ravel()
    ptr = lambda x: x.ctypes.data_as(ctypes.c_void_p)
    dv = [np.append(arr(d), f32(1)) for d in (dvx, dvy, dvz)]; ax = [arr(np.exp(-s * dt)) for s in (sx, sy, sz)]
    pa = lambda L: (ctypes.c_void_p * 3)(*[x.ctypes.data for x in L]); ns = np.array([len(x) for x in six], I)
    L = ctypes.c_int64; F = ctypes.c_float; pulse = arr(pulse)
    lib().fdtd_run(L(nh), L(ny), L(nz), L(nt), ptr(mask), *[ptr(d) for d in dv], *[ptr(a) for a in ax], F(cv), F(cp), ptr(pulse),
                   ptr(ns), pa(six), pa(sw), pa(sf), L(len(mi)), ptr(mi), ptr(rec))
    return {m: rec[q] for q, m in enumerate(mic_idx)}
