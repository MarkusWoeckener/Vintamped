"""#116 Phase 4a: axisymmetric (n=0) shell FEM of the C12N moving system, forced response.

Diaphragm: straight paper cone (neck -> rim) + half-roll paper surround (clamped at outer edge).
Kirchhoff conical-frustum elements (u linear, w cubic Hermite), complex modulus E(1+j*eta).
Neck: voice coil + former + dust cap as lumped axial mass, spider as axial spring, drive force Bl*i.
Air: baffled-piston radiation impedance (both sides) distributed over the projected area (approx.).
Electrical: Re + j w Le (spec sheet); Bl spec sheet (measured driver quantity).
Allowed measured inputs (Markus 2026-12-14): Mms, Cms. Everything else: geometry + literature bands.
Output: on-axis SPL at 1 m on infinite baffle for 2.83 V (Rayleigh integral over the real cone
surface incl. depth delay), electrical impedance.
"""
import numpy as np

rho0, c0 = 1.204, 343.2

def frustum_matrices(r1, z1, r2, z2, E, nu, t, rho, ngp=4):
    L = np.hypot(r2 - r1, z2 - z1); ca = (r2 - r1) / L; sa = (z2 - z1) / L
    g, wg = np.polynomial.legendre.leggauss(ngp)
    K = np.zeros((6, 6), complex); M = np.zeros((6, 6))
    Dm = E * t / (1 - nu**2) * np.array([[1, nu], [nu, 1]])
    Db = E * t**3 / (12 * (1 - nu**2)) * np.array([[1, nu], [nu, 1]])
    for xi, wi in zip(g, wg):
        s = 0.5 * (xi + 1) * L; ds = 0.5 * L * wi; x = s / L
        r = r1 + ca * s
        # local dofs: [u1, w1, b1, u2, w2, b2], b = dw/ds
        Nu = np.array([1 - x, 0, 0, x, 0, 0]); dNu = np.array([-1 / L, 0, 0, 1 / L, 0, 0])
        H = np.array([1 - 3 * x**2 + 2 * x**3, L * (x - 2 * x**2 + x**3), 3 * x**2 - 2 * x**3, L * (-x**2 + x**3)])
        dH = np.array([(-6 * x + 6 * x**2) / L, 1 - 4 * x + 3 * x**2, (6 * x - 6 * x**2) / L, -2 * x + 3 * x**2])
        d2H = np.array([(-6 + 12 * x) / L**2, (-4 + 6 * x) / L, (6 - 12 * x) / L**2, (-2 + 6 * x) / L])
        Nw = np.array([0, H[0], H[1], 0, H[2], H[3]]); dNw = np.array([0, dH[0], dH[1], 0, dH[2], dH[3]])
        d2Nw = np.array([0, d2H[0], d2H[1], 0, d2H[2], d2H[3]])
        Bm = np.vstack([dNu, (Nu * ca - Nw * sa) / r])
        Bb = np.vstack([-d2Nw, -(ca / r) * dNw])
        dA = 2 * np.pi * r * ds
        K += (Bm.T @ Dm @ Bm + Bb.T @ Db @ Bb) * dA
        M += rho * t * (np.outer(Nu, Nu) + np.outer(Nw, Nw)) * dA
    # local -> global (ur, uz, b): u = ur*ca + uz*sa ; w = -ur*sa + uz*ca
    T1 = np.array([[ca, sa, 0], [-sa, ca, 0], [0, 0, 1]]); T = np.zeros((6, 6)); T[:3, :3] = T1; T[3:, 3:] = T1
    return T.T @ K @ T, T.T @ M @ T

def build(p):
    """p: dict of parameters. Returns nodes (r,z), K(complex), M, segment info."""
    # meridian polyline: neck (r_n, z_n) -> rim (r_c, 0) straight cone; surround half-roll centred at (r_c+R_s, 0), up (towards front)
    rn, rc, depth = p["r_neck"], p["r_cone"], p["depth"]
    pts = []; mats = []
    ncone = p.get("ncone", 40)
    hr = p.get("rib_h", 0.0); nrib = p.get("rib_n", 13); r0r = p.get("rib_r0", 0.028); r1r = p.get("rib_r1", rc - 0.004)
    if hr > 0: ncone = max(ncone, 10 * nrib + 20)
    L = np.hypot(rc - rn, depth); ca, sa = (rc - rn) / L, depth / L     # generator direction (r, z)
    for i in range(ncone + 1):
        x = i / ncone; r = rn + (rc - rn) * x; z = -depth * (1 - x)
        if hr > 0 and r0r < r < r1r:                                        # concentric ribs: normal offset
            ph = (r - r0r) / (r1r - r0r) * nrib
            off = 0.5 * hr * (1 - np.cos(2 * np.pi * ph))
            r, z = r - sa * off, z + ca * off
        pts.append((r, z))
    for i in range(ncone): mats.append("cone")
    Rs = p["R_surr"]; nsur = p.get("nsur", 16)
    for i in range(1, nsur + 1):
        th = np.pi * (1 - i / nsur)  # from pi (inner) to 0 (outer)
        pts.append((rc + Rs + Rs * np.cos(th), Rs * np.sin(th))); mats.append("surr")
    pts = np.array(pts); nn = len(pts); ndof = 3 * nn
    K = np.zeros((ndof, ndof), complex); M = np.zeros((ndof, ndof))
    for e in range(nn - 1):
        if mats[e] == "cone": E, t, rho = p["E_cone"] * (1 + 1j * p["eta_cone"]), p["t_cone"], p["rho_cone"]
        else: E, t, rho = p["E_surr"] * (1 + 1j * p["eta_surr"]), p["t_surr"], p["rho_surr"]
        Ke, Me = frustum_matrices(*pts[e], *pts[e + 1], E, p["nu"], t, rho)
        idx = np.r_[3 * e:3 * e + 6]
        K[np.ix_(idx, idx)] += Ke; M[np.ix_(idx, idx)] += Me
    return pts, K, M, mats

def response(p, f, return_fields=False):
    pts, K, M, mats = build(p)
    nn = len(pts); ndof = 3 * nn
    # neck: lumped axial mass + spider spring + spider damping
    iz0 = 1  # uz of node 0
    M = M.copy(); K = K.copy()
    M[iz0, iz0] += p["m_neck"]
    K[iz0, iz0] += p["k_spider"] * (1 + 1j * p["eta_spider"])
    # neck is rigidly round: radial displacement of node 0 = 0 (voice-coil former), rotation free
    fixed = [0, 3 * (nn - 1), 3 * (nn - 1) + 1, 3 * (nn - 1) + 2]
    free = np.setdiff1d(np.arange(ndof), fixed)
    # projected area per node for air load and radiation
    rr = pts[:, 0]; ra = np.empty(nn); ra[0] = rr[0]**2 * 0  # neck area belongs to dust cap -> add to node 0
    edges = np.concatenate([[rr[0]], 0.5 * (rr[1:] + rr[:-1]), [rr[-1]]])
    Aproj = np.pi * np.abs(edges[1:]**2 - edges[:-1]**2); Aproj[0] += np.pi * rr[0]**2   # dust cap area on the neck node
    Sd_model = Aproj.sum()
    a_eff = np.sqrt(p["Sd"] / np.pi)
    Re, Le, Bl, U = p["Re"], p["Le"], p["Bl"], 2.83
    out_p, out_Z, vel_store = [], [], []
    F = np.zeros(ndof, complex); F[iz0] = 1.0
    for fi in f:
        w = 2 * np.pi * fi; k = w / c0; ka = k * a_eff
        # baffled piston radiation impedance (one side), both sides -> x2, distributed by area share
        from scipy.special import j1, struve
        Zr = rho0 * c0 * p["Sd"] * ((1 - j1(2 * ka) / ka) + 1j * struve(1, 2 * ka) / ka) * 2
        Dz = np.zeros(ndof, complex); Dz[1::3] = 1j * w * Zr * Aproj / Sd_model  # force = -Zr*v, v = jw*uz
        A = K - w**2 * M + np.diag(Dz)
        Af = A[np.ix_(free, free)]
        x = np.zeros(ndof, complex); x[free] = np.linalg.solve(Af, F[free])
        # mechanical admittance at the neck per unit force
        v_neck = 1j * w * x[iz0]
        Zm = 1 / v_neck                                 # incl. everything mechanical + air
        ZL = p['ZL'](fi) if p.get('ZL') else 1j * w * Le
        Ze = Re + ZL + Bl**2 / Zm
        I = U / Ze; Fdrv = Bl * I
        vz = 1j * w * x[1::3] * Fdrv                    # axial velocity per node
        # Rayleigh on axis at 1 m from the baffle plane (z=0 = surround plane); source depth delay
        R = np.sqrt(1.0**2 + 0 * rr) + (-pts[:, 1])   # path to axis point ~ (1 - z); z<0 behind baffle plane
        R = np.sqrt((1.0 - pts[:, 1])**2 + rr**2)
        pres = 1j * w * rho0 / (2 * np.pi) * np.sum(vz * Aproj * np.exp(-1j * k * R) / R)
        out_p.append(pres); out_Z.append(Ze)
        if return_fields: vel_store.append(np.stack([1j * w * x[0::3] * Fdrv, vz], -1))
    out_p = np.array(out_p); out_Z = np.array(out_Z)
    spl = 20 * np.log10(np.abs(out_p) / 20e-6)
    return (spl, np.abs(out_Z), (pts, np.array(vel_store))) if return_fields else (spl, np.abs(out_Z))

def static_axial_stiffness(p, part):
    """Axial stiffness of the surround alone (cone made rigid) -> used to split Cms."""
    pts, K, M, mats = build(dict(p, E_cone=p["E_cone"] * 1e4))
    nn = len(pts); ndof = 3 * nn
    fixed = [0, 3 * (nn - 1), 3 * (nn - 1) + 1, 3 * (nn - 1) + 2]
    free = np.setdiff1d(np.arange(ndof), fixed)
    F = np.zeros(ndof); F[1] = 1.0
    x = np.zeros(ndof, complex); x[free] = np.linalg.solve(K.real[np.ix_(free, free)], F[free])
    return 1.0 / x[1].real
