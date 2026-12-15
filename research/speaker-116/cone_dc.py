"""#116: cone FEM extension -- explicit dust cap dome + compliant voice-coil former.
Same shell elements as cone_axisym.py. Extra parts (geometry/literature, nothing fitted):
  dust cap: spherical paper dome, radius r_dc, height h_dc, thickness t_dc, glued onto the cone
            at the cone node nearest r_dc (rigid joint, shared ur/uz/beta);
  former:   coil mass m_coil on its own axial dof, joined to the neck by k_former(1+j eta_former);
            Bl*i acts on the coil dof. m_neck then holds only former top + glue.
Radiation: projected ring areas of the visible surface (dome inside r_dc, cone outside r_dc,
surround); air load as in cone_axisym (baffled piston distributed by area)."""
import numpy as np
from scipy.special import j1, struve
from cone_axisym import frustum_matrices, build, rho0, c0

def build_dc(p):
    pts, K, M, mats = build(p)
    nc = len(pts)
    rdc, h, n = p["r_dc"], p["h_dc"], p.get("n_dc", 12)
    j = int(np.argmin(np.abs(pts[:, 0] - rdc)))            # attachment node on the cone
    ra, za = pts[j]
    Rsph = (ra**2 + h**2) / (2 * h); zc = za + h - Rsph       # sphere centre on the axis
    th = np.linspace(0, np.arcsin(ra / Rsph), n + 1)
    dome = np.stack([Rsph * np.sin(th), zc + Rsph * np.cos(th)], 1)   # apex (r=0) -> attachment
    dome[0, 0] = 1e-5
    new = dome[:-1]                                          # last dome node == cone node j
    P = np.vstack([pts, new]); nn = len(P); nd = 3 * nn + 1  # + coil dof (last)
    K2 = np.zeros((nd, nd), complex); M2 = np.zeros((nd, nd))
    K2[:3 * nc, :3 * nc] = K; M2[:3 * nc, :3 * nc] = M
    gid = list(range(nc, nn)) + [j]
    Ed = p["E_dc"] * (1 + 1j * p["eta_dc"])
    for e in range(n):
        a, b = gid[e], gid[e + 1]
        Ke, Me = frustum_matrices(*P[a], *P[b], Ed, p["nu"], p["t_dc"], p["rho_dc"])
        idx = np.r_[3 * a:3 * a + 3, 3 * b:3 * b + 3]
        K2[np.ix_(idx, idx)] += Ke; M2[np.ix_(idx, idx)] += Me
    return P, K2, M2, nc, j

def response_dc(p, f, return_fields=False):
    P, K, M, nc, j = build_dc(p)
    nn = len(P); nd = 3 * nn + 1; ic = nd - 1; iz0 = 1
    K = K.copy(); M = M.copy()
    M[iz0, iz0] += p["m_neck"]; M[ic, ic] += p["m_coil"]
    K[iz0, iz0] += p["k_spider"] * (1 + 1j * p["eta_spider"])
    kf = p["k_former"] * (1 + 1j * p["eta_former"])
    K[np.ix_([iz0, ic], [iz0, ic])] += kf * np.array([[1, -1], [-1, 1]])
    apex = nc                                                # first dome node (axis): ur = 0, beta = 0
    fixed = [0, 3 * (nc - 1), 3 * (nc - 1) + 1, 3 * (nc - 1) + 2, 3 * apex, 3 * apex + 2]
    free = np.setdiff1d(np.arange(nd), fixed)
    # visible projected areas
    A = np.zeros(nn)
    cone_r = P[:nc, 0]
    e = np.concatenate([[cone_r[0]], 0.5 * (cone_r[1:] + cone_r[:-1]), [cone_r[-1]]])
    Ac = np.pi * np.abs(e[1:]**2 - e[:-1]**2); Ac[cone_r < P[j, 0] - 1e-9] = 0   # covered by the cap
    Ac[j] = np.pi * (e[j + 1]**2 - P[j, 0]**2)
    A[:nc] = Ac
    dr = np.concatenate([P[nc:, 0], [P[j, 0]]]); de = np.concatenate([[0], 0.5 * (dr[1:] + dr[:-1]), [dr[-1]]])
    Ad = np.pi * (de[1:]**2 - de[:-1]**2)
    A[nc:] = Ad[:-1]; A[j] += Ad[-1]
    S = A.sum(); a_eff = np.sqrt(p["Sd"] / np.pi)
    if p.get("Vb"):   # closed box: air spring rho c^2 / V on the volume displacement (rank one on the uz dofs)
        uz = np.arange(1, 3 * nn, 3); K[np.ix_(uz, uz)] += rho0 * c0**2 / p["Vb"] * np.outer(A, A)
    Re, Bl, U = p["Re"], p["Bl"], 2.83
    F = np.zeros(nd, complex); F[ic] = 1.0
    out_p, out_Z, vel = [], [], []
    rr, zz = P[:, 0], P[:, 1]
    for fi in f:
        w = 2 * np.pi * fi; k = w / c0; ka = k * a_eff
        Zr = rho0 * c0 * p["Sd"] * ((1 - j1(2 * ka) / ka) + 1j * struve(1, 2 * ka) / ka) * 2
        D = np.zeros(nd, complex); D[1:3 * nn:3] = 1j * w * Zr * A / S
        Aa = K - w**2 * M + np.diag(D)
        x = np.zeros(nd, complex); x[free] = np.linalg.solve(Aa[np.ix_(free, free)], F[free])
        Zm = 1 / (1j * w * x[ic])
        ZL = p['ZL'](fi) if p.get('ZL') else 1j * w * p["Le"]
        Ze = Re + ZL + Bl**2 / Zm; Fd = Bl * U / Ze
        vz = 1j * w * x[1:3 * nn:3] * Fd
        R = np.sqrt((1.0 - zz)**2 + rr**2)
        out_p.append(1j * w * rho0 / (2 * np.pi) * np.sum(vz * A * np.exp(-1j * k * R) / R)); out_Z.append(Ze)
        if return_fields: vel.append(np.stack([1j * w * x[0:3 * nn:3] * Fd, vz], -1))
    spl = 20 * np.log10(np.abs(np.array(out_p)) / 20e-6)
    if return_fields: return spl, np.array(out_Z), dict(P=P, A=A, nc=nc, j=j, vel=np.array(vel))
    return spl, np.abs(np.array(out_Z))
