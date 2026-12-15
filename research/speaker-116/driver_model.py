"""#116: physical moving-system model of any driver in config/drivers.json (cone FEM with dust cap and
compliant former, cone_dc.py). Measured inputs: Re, Le(1 kHz), Bl, Mms, Cms (Markus 2026-12-14); geometry
from drawings/estimates (params/*.md). Paper E 5.5 GPa / eta 0.03 identified on the C12N (Jensen IEC curve)
and reused for every paper cone (same material class; documented assumption).
Masses: coil copper from Bl, B, Re (wire length Bl/B); former 0.1 mm Kapton, 15 mm long; 0.3 g glue;
cone paper density closes the measured Mms. Le(f): eddy-current model of the C12N motor (le_ac.py) scaled
to the spec-sheet Le at 1 kHz (same shape assumed for every motor)."""
import json, pathlib
import numpy as np
here = pathlib.Path(__file__).parent
import sys; sys.path.insert(0, str(here))
from cone_axisym import build, static_axial_stiffness, rho0
from cone_dc import response_dc, build_dc
RHO_CU, RES_CU = 8960.0, 1.72e-8
def driver(name): return json.load(open(here / "config/drivers.json"))[name]
def le_model(lej, Le_spec):
    d = json.load(open(lej))["results"]; f = np.array([r["f"] for r in d]); Z = np.array([r["R_eddy_ohm"] + 1j * r["X_ohm"] for r in d])
    s = Le_spec / 0.9e-3
    return lambda fq: s * complex(np.interp(np.log(fq), np.log(f), Z.real) + 1j * np.interp(np.log(fq), np.log(f), Z.imag))
def params(name, lej=None, E_cone=5.5e9, eta_cone=0.03, Vb=None, **kw):
    d = driver(name)
    Lw = d["Bl"] / d["B"]; m_cu = RHO_CU * Lw * (RES_CU * Lw / d["Re"])
    m_former = 1420 * 2 * np.pi * d["r_neck"] * 0.015 * 1e-4 + 0.3e-3
    p = dict(r_neck=d["r_neck"], r_cone=d["r_cone"], R_surr=d["R_surr"], depth=d["depth"], nu=0.3,
             E_cone=E_cone, eta_cone=eta_cone, rho_cone=600.0, t_cone=0.0004,
             E_surr=0.5e9, eta_surr=0.08, rho_surr=700.0, t_surr=0.0003, eta_spider=0.1,
             Re=d["Re"], Le=d["Le"], Bl=d["Bl"], Sd=d["Sd"], Mms=d["Mms"], Cms=d["Cms"], surr_frac=0.4, rib_h=0.0,
             r_dc=d["r_dc"], h_dc=d["h_dc"], t_dc=0.0003, E_dc=3e9, eta_dc=0.04, rho_dc=600.0,
             m_coil=m_cu, m_neck=m_former, k_former=2 * np.pi * d["r_neck"] * 1e-4 * 5e9 / 0.015, eta_former=0.05)
    p.update(kw)
    if lej: p["ZL"] = le_model(lej, d["Le"])
    a = np.sqrt(p["Sd"] / np.pi); m_air = 2 * rho0 * np.pi * 0.6133 * a**3
    # dome mass (as built) and surround mass at nominal density; paper density of the cone closes Mms
    P, K, M, nc, j = build_dc(dict(p, rho_cone=0.0, rho_surr=0.0)); m_dc = M[1::3, 1::3][: 3 * len(P), :].sum() if False else None
    _, _, Md, _, _ = build_dc(dict(p, rho_cone=0.0, rho_surr=0.0)); m_dc = Md[1:3 * len(P):3, 1:3 * len(P):3].sum()
    _, _, Mc, _ = build(dict(p, rho_surr=0.0)); m_cone = Mc[1::3, 1::3].sum()
    _, _, Ms, _ = build(dict(p, rho_cone=0.0)); m_surr = Ms[1::3, 1::3].sum()
    rest = p["Mms"] - m_air - m_cu - p["m_neck"] - m_dc - m_surr
    p["rho_cone"] *= rest / m_cone
    ks = static_axial_stiffness(p, "surr"); p["E_surr"] *= p["surr_frac"] / p["Cms"] / ks
    p["k_spider"] = (1 - p["surr_frac"]) / p["Cms"]
    if Vb: p["Vb"] = Vb
    p["_masses_g"] = dict(coil=m_cu * 1e3, former_glue=p["m_neck"] * 1e3, dust_cap=m_dc * 1e3, surround=m_surr * 1e3,
                          cone=rest * 1e3, air_free=m_air * 1e3, cone_density=p["rho_cone"])
    return p
