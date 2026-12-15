"""#116 nonlinear load: static Bl(x) and Le(x) of each driver motor from an axisymmetric field solve.

Generalises ../magnet_fd.py (C12N ferrite motor) and ../le_ac.py (eddy-current inductance) to every
motor in motors.json:
  * "ferrite": back plate with centre pole, ferrite ring, top plate ring (C12N, C10R, G12M, V30, G12H).
  * "alnico":  centre alnico slug on a bottom plate, pole piece, top plate ring, return wall at the outer
               radius (axisymmetric stand-in for the U-yoke / pot of P8R, P10Q, P12R, Blue).
Static: flux function psi = r*A_phi on a uniform r-z grid (finite volumes), nonlinear steel (Picard on
nu with the 1010 B-H curve of magnet_fd.py), magnets as linear recoil material B = mu0*mur*H + Br.
Bl(x): winding-averaged radial B at the mean coil radius, coil displaced by x (x > 0 = coil out of the
gap, towards the cone), normalised to x = 0. The coil's own field is not included (static Bl(x), as in
a Klippel LSI "Bl(x)" curve at I = 0).
Le(x): time-harmonic solve at 1 kHz with eddy currents in the steel (sigma 5 MS/m), steel permeability
linearised as the differential permeability of the static operating point, coil displaced by x;
normalised to x = 0 (the absolute Le comes from the spec sheet, as for the linear load).
The rest position puts the winding centre on the top plate centre (design intent; no published offset
for any of the modelled drivers).

python3 -I motor_nl.py <motor name|all> <outdir> [h_mm=0.25] [h_ac_mm=0.2]
"""
import sys, json, pathlib, time
import numpy as np, scipy.sparse as sp, scipy.sparse.linalg as spla

here = pathlib.Path(__file__).parent
mu0 = 4e-7 * np.pi
Hs = np.array([0, 300, 500, 1000, 2000, 5000, 1e4, 2e4, 5e4, 1e5, 1e6])
Bs = np.array([0, 0.8, 1.05, 1.3, 1.45, 1.6, 1.72, 1.85, 2.0, 2.1, 3.2])
SIGMA_STEEL = 5.0e6


def geometry(m, RC, ZC):
    """Boolean masks (steel, magnet) on cell centres [mm] and magnet remanence/permeability; also the
    gap centre height zg and coil radius."""
    rc = m["coil_r"]; rp = m["pole_r"]; rt = m["plate_id_r"]
    if m["type"] == "ferrite":
        bp, mh, tp, od = m["back_plate"], m["magnet_h"], m["top_plate"], m["magnet_od"]
        mid = m.get("magnet_id")
        if mid is None:                       # ring ID from the published magnet mass
            area = m["magnet_mass_g"] / 4.9 * 1e3 / mh
            mid = float(np.sqrt(od**2 - 4 * area / np.pi))
        zb1 = bp; zm1 = bp + mh; zt1 = zm1 + tp; ro = od / 2
        steel = ((ZC > 0) & (ZC < zb1) & (RC < ro)) | ((RC < rp) & (ZC > zb1) & (ZC < zt1)) | \
                ((RC > rt) & (RC < ro) & (ZC > zm1) & (ZC < zt1))
        magnet = (RC > mid / 2) & (RC < ro) & (ZC > zb1) & (ZC < zm1)
        br, mur = m.get("Br", 0.40), 1.05
        zg = zm1 + tp / 2
        extra = dict(magnet_id_mm=mid)
    else:
        bp, sh, sr, tp = m["bottom_plate"], m["slug_h"], m["slug_r"], m["top_plate"]
        ro, wt = m["outer_r"], m["wall_t"]
        zs1 = bp + sh                      # slug top = pole piece bottom
        zt1 = zs1 + m["pole_piece_h"]      # pole and top plate flush at the top
        zt0 = zt1 - tp
        steel = ((ZC > 0) & (ZC < bp) & (RC < ro)) | ((RC < rp) & (ZC > zs1) & (ZC < zt1)) | \
                ((RC > rt) & (RC < ro) & (ZC > zt0) & (ZC < zt1)) | \
                ((RC > ro - wt) & (RC < ro) & (ZC > bp) & (ZC < zt0))
        magnet = (RC < sr) & (ZC > bp) & (ZC < zs1)
        br, mur = m.get("Br", 1.25), 3.0          # cast Alnico 5 recoil line
        zg = zt0 + tp / 2
        extra = {}
    return steel, magnet, br, mur, zg, rc, extra


def grid(m, h):
    R = m.get("domain_r", 110.0); Z0, Z1 = -40.0, m.get("domain_z", 110.0)
    nr = int(round(R / h)); nz = int(round((Z1 - Z0) / h))
    rc = (np.arange(nr) + 0.5) * h; zc = Z0 + (np.arange(nz) + 0.5) * h
    RC, ZC = np.meshgrid(rc, zc, indexing="ij")
    return nr, nz, rc, zc, RC, ZC


def operator(nu, nr, nz, hm):
    idx = lambda i, j: (i - 1) * (nz - 1) + (j - 1)
    N = (nr - 1) * (nz - 1)
    ii, jj = np.meshgrid(np.arange(1, nr), np.arange(1, nz), indexing="ij"); ii = ii.ravel(); jj = jj.ravel()
    k = idx(ii, jj); diag = np.zeros(N); I, J, V = [], [], []
    for di in (1, -1):
        ci = ii if di > 0 else ii - 1
        nuf = 0.5 * (nu[ci, jj - 1] + nu[ci, jj]); c = nuf / ((ii + 0.5 * di) * hm)
        diag += c; inn = (ii + di >= 1) & (ii + di <= nr - 1)
        I += [k[inn]]; J += [idx(ii[inn] + di, jj[inn])]; V += [-c[inn]]
    for dj in (1, -1):
        cj = jj if dj > 0 else jj - 1
        nuf = 0.5 * (nu[ii - 1, cj] + nu[ii, cj]); c = nuf / (ii * hm)
        diag += c; inn = (jj + dj >= 1) & (jj + dj <= nz - 1)
        I += [k[inn]]; J += [idx(ii[inn], jj[inn] + dj)]; V += [-c[inn]]
    I += [k]; J += [k]; V += [diag]
    M = sp.csr_matrix((np.concatenate(V), (np.concatenate(I), np.concatenate(J))), shape=(N, N))
    return M, ii, jj


def source_magnet(nu, brz, nr, nz, hm, ii, jj):
    b = np.zeros(len(ii))
    for di in (1, -1):
        ci = ii if di > 0 else ii - 1
        brf = 0.5 * (nu[ci, jj - 1] * brz[ci, jj - 1] + nu[ci, jj] * brz[ci, jj])
        b += -di * brf * hm
    return b


def static(m, h):
    nr, nz, rc, zc, RC, ZC = grid(m, h)
    steel, magnet, br, mur, zg, rcoil, extra = geometry(m, RC, ZC)
    brz = np.where(magnet, br, 0.0)       # axial magnetisation (both topologies)
    nu = np.full(RC.shape, 1 / mu0); nu[magnet] = 1 / (mu0 * mur); nu[steel] = 1 / (mu0 * 2000)
    hm = h * 1e-3
    ic = int(rcoil / h)
    gapm = (zc > zg - m["top_plate"] / 2) & (zc < zg + m["top_plate"] / 2)
    hist = []
    for it in range(200):
        M, ii, jj = operator(nu, nr, nz, hm)
        b = source_magnet(nu, brz, nr, nz, hm, ii, jj)
        psi = spla.spsolve(M.tocsc(), b)
        P = np.zeros((nr + 1, nz + 1)); P[1:nr, 1:nz] = psi.reshape(nr - 1, nz - 1)
        dpr = 0.5 * ((P[1:, :-1] - P[:-1, :-1]) + (P[1:, 1:] - P[:-1, 1:])) / hm
        dpz = 0.5 * ((P[:-1, 1:] - P[:-1, :-1]) + (P[1:, 1:] - P[1:, :-1])) / hm
        Bcr, Bcz = -dpz / (RC * 1e-3), dpr / (RC * 1e-3)
        Bm = np.hypot(Bcr, Bcz)
        nun = nu.copy(); nun[steel] = np.interp(np.maximum(Bm[steel], 1e-3), Bs, Hs) / np.maximum(Bm[steel], 1e-3)
        nu[steel] = np.exp(0.7 * np.log(nu[steel]) + 0.3 * np.log(nun[steel]))
        bg = float(np.mean(np.abs(Bcr[ic, gapm]))); hist.append(bg)
        if len(hist) > 6 and max(hist[-6:]) - min(hist[-6:]) < 1e-4 * bg:
            break
    return dict(nr=nr, nz=nz, rc=rc, zc=zc, RC=RC, ZC=ZC, steel=steel, magnet=magnet, Br=Bcr, Bz=Bcz,
                Bm=Bm, zg=zg, ic=ic, iterations=it + 1, B_gap=bg, extra=extra, mur=mur)


def bl_curve(m, st, xs):
    line = st["Br"][st["ic"], :]; zc = st["zc"]; hw = m["winding"]
    out = []
    for x in xs:
        sel = (zc > st["zg"] + x - hw / 2) & (zc < st["zg"] + x + hw / 2)
        out.append(float(np.mean(line[sel])))
    out = np.abs(np.array(out))
    return out / out[np.argmin(np.abs(xs))]


def le_curve(m, st, xs, h, f=1000.0):
    """Le(x)/Le(0) at frequency f, coil displaced by x (linearised steel, eddy currents)."""
    nr, nz, rc, zc, RC, ZC = grid(m, h)
    steel, magnet, br, mur, zg, rcoil, extra = geometry(m, RC, ZC)
    from scipy.interpolate import RegularGridInterpolator
    ip = RegularGridInterpolator((st["rc"], st["zc"]), st["Bm"], bounds_error=False, fill_value=0.0)
    Bl = ip(np.stack([RC.ravel(), ZC.ravel()], -1)).reshape(RC.shape)
    dBdH = np.diff(Bs) / np.diff(Hs); Bmid = 0.5 * (Bs[1:] + Bs[:-1])
    mud = np.interp(Bl, Bmid, dBdH)
    nu = np.full(RC.shape, 1 / mu0); nu[magnet] = 1 / (mu0 * mur); nu[steel] = 1 / np.maximum(mud[steel], mu0)
    hm = h * 1e-3
    K0, ii, jj = operator(nu, nr, nz, hm)
    sig = np.where(steel, SIGMA_STEEL, 0.0)
    sig_node = 0.25 * (sig[ii - 1, jj - 1] + sig[ii, jj - 1] + sig[ii - 1, jj] + sig[ii, jj])
    A = (K0 + sp.diags(1j * 2 * np.pi * f * sig_node * hm * hm / (ii * hm))).tocsc()
    lu = spla.splu(A)
    t = m.get("coil_t", 0.5)
    res = []
    for x in xs:
        coil = (RC > rcoil - t / 2) & (RC < rcoil + t / 2) & (ZC > zg + x - m["winding"] / 2) & (ZC < zg + x + m["winding"] / 2)
        cn = 0.25 * (coil[ii - 1, jj - 1].astype(float) + coil[ii, jj - 1] + coil[ii - 1, jj] + coil[ii, jj])
        b = cn / max(coil.sum(), 1)            # unit ampere-turn, spread over the winding
        psi = lu.solve(b.astype(complex))
        lam = np.sum(2 * np.pi * psi * cn) / np.sum(cn)   # per turn^2 (scale cancels in the ratio)
        Z = 1j * 2 * np.pi * f * lam
        res.append(Z.imag / (2 * np.pi * f))
    res = np.array(res)
    return res / res[np.argmin(np.abs(xs))]


def run(name, m, out, h, hac):
    t0 = time.time()
    st = static(m, h)
    xs = np.round(np.arange(-10, 10.0001, 0.25), 4)
    bl = bl_curve(m, st, xs)
    xl = np.arange(-8, 8.0001, 1.0)
    le = le_curve(m, st, xl, hac)
    # displacement limits as a Klippel LSI reports them
    def xlim(curve, xg, thr):
        i0 = np.argmin(np.abs(xg)); lo = hi = None
        for k in range(i0, len(xg)):
            if curve[k] < thr: hi = xg[k]; break
        for k in range(i0, -1, -1):
            if curve[k] < thr: lo = xg[k]; break
        return lo, hi
    res = dict(motor=name, h_mm=h, h_ac_mm=hac, iterations=st["iterations"], B_gap_T=st["B_gap"],
               B_gap_spec_T=m.get("B_spec"), seconds=round(time.time() - t0, 1),
               XBl82_mm=xlim(bl, xs, 0.82), Bl_peak_x_mm=float(xs[np.argmax(bl)]), Bl_peak=float(bl.max()),
               x_mm=xs.tolist(), Bl_norm=[round(float(v), 5) for v in bl],
               le_x_mm=xl.tolist(), Le_norm=[round(float(v), 5) for v in le], geometry=m, extra=st["extra"])
    json.dump(res, open(out / f"motor_{name}.json", "w"), indent=1)
    print(name, "B_gap", round(st["B_gap"], 3), "spec", m.get("B_spec"), "XBl82", res["XBl82_mm"],
          "peak", res["Bl_peak_x_mm"], round(res["Bl_peak"], 3), "Le(-4,+4)", round(le[4], 3), round(le[12], 3),
          res["seconds"], "s", flush=True)
    return res


if __name__ == "__main__":
    motors = json.load(open(here / "motors.json"))
    names = [k for k in motors if not k.startswith("_")] if sys.argv[1] == "all" else sys.argv[1].split(",")
    out = pathlib.Path(sys.argv[2]); out.mkdir(parents=True, exist_ok=True)
    h = float(sys.argv[3]) if len(sys.argv) > 3 else 0.25
    hac = float(sys.argv[4]) if len(sys.argv) > 4 else 0.2
    for n in names:
        run(n, motors[n], out, h, hac)
