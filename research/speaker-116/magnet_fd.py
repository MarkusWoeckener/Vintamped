"""#116 Phase 3a: axisymmetric magnetostatics of the Jensen C12N motor (independent FV solver).

Unknown: flux function psi = r*A_phi on a uniform r-z grid; nonlinear steel (Picard on nu),
linear ferrite magnet (B = mu0*mur*H + Br). psi = 0 on axis and outer boundary.
Geometry from the Jensen C12N spec-sheet drawing (Ø134 magnet assembly, 30 mm assembly height,
8 mm top plate, 38 mm coil, 10 mm winding) + documented assumptions (see ASSUMPTIONS).
Usage: python3 -I magnet_fd.py <outdir> [Br] [h]   (Br in T, grid step h in mm)
"""
import sys, json, pathlib, time
import numpy as np, scipy.sparse as sp, scipy.sparse.linalg as spla

out = pathlib.Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
Br = float(sys.argv[2]) if len(sys.argv) > 2 else 0.40
gap = float(sys.argv[4]) if len(sys.argv) > 4 else 2.0   # radial gap width [mm], centred on r = 19.25 mm
h = float(sys.argv[3]) if len(sys.argv) > 3 else 0.25
mu0 = 4e-7 * np.pi

ASSUMPTIONS = dict(
    back_plate_mm=7.0, magnet_h_mm=15.0, top_plate_mm=8.0,          # 7+15+8 = 30 (drawing proportions)
    magnet_od_mm=134.0, ferrite_density_g_cm3=4.9, magnet_mass_g=810.0,
    pole_d_mm=2 * (19.25 - gap / 2), top_plate_id_mm=2 * (19.25 + gap / 2),                            # 2 mm radial gap around Ø38 coil
    pole_flush_with_top_plate=True, pole_vent=False,
    plate_od_mm=134.0, ferrite_mur=1.05, steel="low-carbon 1010 typical B-H",
    coil_r_mm=19.25, winding_mm=10.0,
)
A = ASSUMPTIONS
mag_area = A["magnet_mass_g"] / A["ferrite_density_g_cm3"] * 1e3 / A["magnet_h_mm"]   # mm^2
mag_id = float(np.sqrt(A["magnet_od_mm"]**2 - 4 * mag_area / np.pi))
A["magnet_id_mm_from_mass"] = mag_id

R, Z0, Z1 = 110.0, -40.0, 80.0
nr = int(round(R / h)); nz = int(round((Z1 - Z0) / h))
rn = np.arange(nr + 1) * h; zn = Z0 + np.arange(nz + 1) * h            # nodes
rc = (np.arange(nr) + 0.5) * h; zc = Z0 + (np.arange(nz) + 0.5) * h    # cell centres
RC, ZC = np.meshgrid(rc, zc, indexing="ij")

zb0, zb1 = 0.0, A["back_plate_mm"]; zm1 = zb1 + A["magnet_h_mm"]; zt1 = zm1 + A["top_plate_mm"]
ro = A["plate_od_mm"] / 2; rp = A["pole_d_mm"] / 2; rt = A["top_plate_id_mm"] / 2
steel = ((ZC > zb0) & (ZC < zb1) & (RC < ro)) | ((RC < rp) & (ZC > zb1) & (ZC < zt1)) | \
        ((RC > rt) & (RC < ro) & (ZC > zm1) & (ZC < zt1))
magnet = (RC > mag_id / 2) & (RC < A["magnet_od_mm"] / 2) & (ZC > zb1) & (ZC < zm1)
brz = np.where(magnet, Br, 0.0)

Hs = np.array([0, 300, 500, 1000, 2000, 5000, 1e4, 2e4, 5e4, 1e5, 1e6])
Bs = np.array([0, 0.8, 1.05, 1.3, 1.45, 1.6, 1.72, 1.85, 2.0, 2.1, 3.2])
def nu_steel(B):
    B = np.maximum(B, 1e-3); return np.interp(B, Bs, Hs) / B

nu = np.full(RC.shape, 1 / mu0); nu[magnet] = 1 / (mu0 * A["ferrite_mur"]); nu[steel] = 1 / (mu0 * 2000)
hm = h * 1e-3
idx = lambda i, j: (i - 1) * (nz - 1) + (j - 1)       # interior nodes i=1..nr-1, j=1..nz-1
N = (nr - 1) * (nz - 1)

def assemble(nu):
    I, J, V = [], [], []; b = np.zeros(N)
    ii, jj = np.meshgrid(np.arange(1, nr), np.arange(1, nz), indexing="ij"); ii = ii.ravel(); jj = jj.ravel()
    k = idx(ii, jj); diag = np.zeros(N)
    for di in (+1, -1):               # radial faces
        ci = ii if di > 0 else ii - 1                   # cell column index across the face
        nuf = 0.5 * (nu[ci, jj - 1] + nu[ci, jj]); brf = 0.5 * (nu[ci, jj - 1] * brz[ci, jj - 1] + nu[ci, jj] * brz[ci, jj])
        rf = (ii + 0.5 * di) * hm
        c = nuf / rf * hm / hm                           # (nu/r) * dz/dr, dz=dr
        diag += c; inn = (ii + di >= 1) & (ii + di <= nr - 1)
        I += [k[inn]]; J += [idx(ii[inn] + di, jj[inn])]; V += [-c[inn]]
        b += -di * brf * hm                              # source: d(nu*Brz)/dr integrated
    for dj in (+1, -1):               # axial faces
        cj = jj if dj > 0 else jj - 1
        nuf = 0.5 * (nu[ii - 1, cj] + nu[ii, cj]); c = nuf / (ii * hm)
        diag += c; inn = (jj + dj >= 1) & (jj + dj <= nz - 1)
        I += [k[inn]]; J += [idx(ii[inn], jj[inn] + dj)]; V += [-c[inn]]
    I += [k]; J += [k]; V += [diag]
    M = sp.csr_matrix((np.concatenate(V), (np.concatenate(I), np.concatenate(J))), shape=(N, N))
    return M, b

def fields(psi_int):
    P = np.zeros((nr + 1, nz + 1)); P[1:nr, 1:nz] = psi_int.reshape(nr - 1, nz - 1)
    # cell-centred B from node psi
    dpsi_dr = 0.5 * ((P[1:, :-1] - P[:-1, :-1]) + (P[1:, 1:] - P[:-1, 1:])) / hm
    dpsi_dz = 0.5 * ((P[:-1, 1:] - P[:-1, :-1]) + (P[1:, 1:] - P[1:, :-1])) / hm
    r = RC * 1e-3
    return P, -dpsi_dz / r, dpsi_dr / r      # Br, Bz

t0 = time.time(); hist = []; bgh = []
for it in range(200):
    M, b = assemble(nu)
    psi = spla.spsolve(M.tocsc(), b)
    P, Bcr, Bcz = fields(psi); Bm = np.hypot(Bcr, Bcz)
    nu_new = nu.copy(); nu_new[steel] = nu_steel(Bm[steel])
    rel = np.abs(nu_new[steel] - nu[steel]) / nu[steel]
    ch = float(np.percentile(rel, 99.5)); hist.append(ch)
    if it % 10 == 0:
        k = np.argmax(np.where(steel, np.abs(nu_new - nu) / nu, 0)); ki = np.unravel_index(k, nu.shape)
        print(it, round(ch, 4), 'worst cell r,z', round(rc[ki[0]], 2), round(zc[ki[1]], 2), 'B', round(float(Bm[ki]), 3),
              'Bgap', round(float(np.mean(np.abs(Bcr[int(A['coil_r_mm']/h), (zc > zm1) & (zc < zt1)]))), 4), flush=True)
    nu[steel] = np.exp(0.7 * np.log(nu[steel]) + 0.3 * np.log(nu_new[steel]))
    bg = float(np.mean(np.abs(Bcr[int(A['coil_r_mm']/h), (zc > zm1) & (zc < zt1)]))); bgh.append(bg)
    if len(bgh) > 6 and max(bgh[-6:]) - min(bgh[-6:]) < 1e-4 * bg: break

# gap field and Bl shape: radial B at coil radius over the winding, coil moved by x
rcoil = A["coil_r_mm"]; ic = int(rcoil / h)
Br_line = Bcr[ic, :]
zg = zm1 + A["top_plate_mm"] / 2
def bl_per_turn(x):
    m = (zc > zg + x - A["winding_mm"] / 2) & (zc < zg + x + A["winding_mm"] / 2)
    return float(np.mean(Br_line[m]) * 2 * np.pi * rcoil * 1e-3)   # T*m per turn (winding-averaged)
xs = np.linspace(-8, 8, 33); blt = np.array([bl_per_turn(x) for x in xs])
gapm = (zc > zm1) & (zc < zt1)
B_gap_mid = float(np.mean(np.abs(Br_line[gapm])))
N_turns_implied = 10.46 / abs(bl_per_turn(0.0))
res = dict(note='convergence judged on gap field (6 iterations within 1e-4); a few corner cells at the pole root keep oscillating (local saturation)', Br_T=Br, h_mm=h, iterations=len(hist), picard_last=hist[-1], seconds=round(time.time() - t0, 1),
           B_gap_avg_at_coil_radius_T=B_gap_mid, spec_B_gap_T=1.15,
           Bl_per_turn_x0_Tm=bl_per_turn(0.0), N_turns_implied_by_spec_Bl=N_turns_implied,
           Bl_norm=dict(zip([float(round(x, 1)) for x in xs], [float(v / blt[16]) for v in blt])),
           max_B_steel_T=float(Bm[steel].max()), assumptions=A)
json.dump(res, open(out / f"magnet_Br{Br:.2f}_h{h:.2f}_g{gap:.1f}.json", "w"), indent=1)
print(json.dumps({k: v for k, v in res.items() if k not in ("Bl_norm", "assumptions")}, indent=1))
print("Bl(x)/Bl(0):", {k: round(v, 3) for k, v in list(res["Bl_norm"].items())[::4]})
np.savez_compressed(out / f"field_Br{Br:.2f}_h{h:.2f}_g{gap:.1f}.npz", Br=Bcr.astype(np.float32), Bz=Bcz.astype(np.float32), rc=rc, zc=zc)
