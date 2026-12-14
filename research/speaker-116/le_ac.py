"""#116: voice-coil inductance Le(f) incl. eddy currents in the steel (axisymmetric, time-harmonic,
linearised around the magnet operating point: differential permeability from the static solution).
(M + j w sigma h^2 / r) psi = J h^2 ; flux linkage lambda = N * mean(2*pi*psi) over the coil section.
python3 -I le_ac.py <static field npz (h=0.25)> <outdir> [h_mm] [sigma_S_per_m]"""
import sys, json, pathlib, time
import numpy as np, scipy.sparse as sp, scipy.sparse.linalg as spla
from scipy.interpolate import RegularGridInterpolator
fld = np.load(sys.argv[1]); out = pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
h = float(sys.argv[3]) if len(sys.argv) > 3 else 0.1
sigma_st = float(sys.argv[4]) if len(sys.argv) > 4 else 5.0e6
mu0 = 4e-7 * np.pi
# geometry identical to magnet_fd.py defaults
bp, mh, tp = 7.0, 15.0, 8.0; od = 134.0
rp = float(sys.argv[5]) if len(sys.argv) > 5 else 18.5; rt = float(sys.argv[6]) if len(sys.argv) > 6 else 20.5
blt = float(sys.argv[7]) if len(sys.argv) > 7 else 0.1117
mag_id = np.sqrt(od**2 - 4 * (810 / 4.9 * 1e3 / mh) / np.pi)
zb1 = bp; zm1 = bp + mh; zt1 = zm1 + tp; ro = od / 2
coil_r0, coil_r1 = 19.0, 19.5   # winding inside the gap
zg = zm1 + tp / 2; coil_z0, coil_z1 = zg - 5.0, zg + 5.0
N_turns = 10.46 / blt
R, Z0, Z1 = 90.0, -20.0, 70.0
nr = int(round(R / h)); nz = int(round((Z1 - Z0) / h))
rc = (np.arange(nr) + 0.5) * h; zc = Z0 + (np.arange(nz) + 0.5) * h
RC, ZC = np.meshgrid(rc, zc, indexing="ij")
steel = ((ZC > 0) & (ZC < zb1) & (RC < ro)) | ((RC < rp) & (ZC > zb1) & (ZC < zt1)) | ((RC > rt) & (RC < ro) & (ZC > zm1) & (ZC < zt1))
magnet = (RC > mag_id / 2) & (RC < ro) & (ZC > zb1) & (ZC < zm1)
coil = (RC > coil_r0) & (RC < coil_r1) & (ZC > coil_z0) & (ZC < coil_z1)
# differential permeability of steel from static |B|
Bmag = np.hypot(fld["Br"], fld["Bz"])
ip = RegularGridInterpolator((fld["rc"], fld["zc"]), Bmag, bounds_error=False, fill_value=0.0)
Bl = ip(np.stack([RC.ravel(), ZC.ravel()], -1)).reshape(RC.shape)
Hs = np.array([0, 300, 500, 1000, 2000, 5000, 1e4, 2e4, 5e4, 1e5, 1e6]); Bs = np.array([0, 0.8, 1.05, 1.3, 1.45, 1.6, 1.72, 1.85, 2.0, 2.1, 3.2])
dBdH = np.diff(Bs) / np.diff(Hs); Bmid = 0.5 * (Bs[1:] + Bs[:-1])
mud = np.interp(Bl, Bmid, dBdH)            # differential permeability
nu = np.full(RC.shape, 1 / mu0); nu[magnet] = 1 / (mu0 * 1.05); nu[steel] = 1 / np.maximum(mud[steel], mu0)
sig = np.where(steel, sigma_st, 0.0)
hm = h * 1e-3; idx = lambda i, j: (i - 1) * (nz - 1) + (j - 1); N = (nr - 1) * (nz - 1)
ii, jj = np.meshgrid(np.arange(1, nr), np.arange(1, nz), indexing="ij"); ii = ii.ravel(); jj = jj.ravel(); k = idx(ii, jj)
I_, J_, V_ = [], [], []; diag = np.zeros(N)
for di in (1, -1):
    ci = ii if di > 0 else ii - 1; nuf = 0.5 * (nu[ci, jj - 1] + nu[ci, jj]); c = nuf / ((ii + 0.5 * di) * hm)
    diag += c; inn = (ii + di >= 1) & (ii + di <= nr - 1); I_ += [k[inn]]; J_ += [idx(ii[inn] + di, jj[inn])]; V_ += [-c[inn]]
for dj in (1, -1):
    cj = jj if dj > 0 else jj - 1; nuf = 0.5 * (nu[ii - 1, cj] + nu[ii, cj]); c = nuf / (ii * hm)
    diag += c; inn = (jj + dj >= 1) & (jj + dj <= nz - 1); I_ += [k[inn]]; J_ += [idx(ii[inn], jj[inn] + dj)]; V_ += [-c[inn]]
I_ += [k]; J_ += [k]; V_ += [diag]
K0 = sp.csr_matrix((np.concatenate(V_), (np.concatenate(I_), np.concatenate(J_))), shape=(N, N))
sig_node = 0.25 * (sig[ii - 1, jj - 1] + sig[ii, jj - 1] + sig[ii - 1, jj] + sig[ii, jj])
Sdiag = sig_node * hm * hm / (ii * hm)
coil_node = 0.25 * (coil[ii - 1, jj - 1].astype(float) + coil[ii, jj - 1] + coil[ii - 1, jj] + coil[ii, jj])
Acoil = coil.sum() * hm * hm
b = coil_node * (N_turns * 1.0 / Acoil) * hm * hm          # 1 A
freqs = np.array([20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000], float)
res = []; t0 = time.time()
for f in freqs:
    w = 2 * np.pi * f
    A = (K0 + sp.diags(1j * w * Sdiag)).tocsc()
    psi = spla.spsolve(A, b.astype(complex))
    lam = N_turns * np.sum(2 * np.pi * psi * coil_node) / np.sum(coil_node)
    L = lam / 1.0
    Z = 1j * w * L
    res.append(dict(f=f, L_mH=float(L.real * 1e3), R_eddy_ohm=float(Z.real), X_ohm=float(Z.imag)))
    print(res[-1], round(time.time() - t0, 1), "s", flush=True)
json.dump(dict(h_mm=h, sigma=sigma_st, N_turns=N_turns, coil_mm=[coil_r0, coil_r1, coil_z0, coil_z1], results=res), open(out / f"le_ac_h{h}_s{sigma_st:.0e}_rp{rp}_rt{rt}.json", "w"), indent=1)
