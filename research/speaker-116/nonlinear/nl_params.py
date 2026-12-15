"""#116 nonlinear load: per-driver Kms(x), thermal network and tables for the plugin.

python3 -I nl_params.py <motor json dir> <out json>

Bl(x), Le(x): motor_nl.py field solves (normalised; absolute Bl, Le from the spec sheets).
Kms(x): no driver in the plugin has a published Kms(x). The shape is the Klippel LSI measurement of the
  Celestion G12H(55) (Voice Coil, Feb 2015; g12h_klippel_reference.json), the only published Kms(x) of a
  paper-cone guitar driver with an integral paper roll edge and cloth spider found. It is applied to the
  suspension part of every driver's Kms (the closed-box air spring stays linear), with the excursion axis
  scaled by the driver's edge (surround) width relative to the G12H's (same Celestion 12" frame, 7.5 mm):
  a narrower edge stiffens at a smaller excursion. A 4th-order polynomial through the 11 read-off points
  (residual listed) extrapolates beyond +-5 mm (scaled).
Thermal (two nodes, voice coil and motor):
  Cv = copper (wire length Bl/B, cross section from Re) + Kapton former (0.1 mm x 15 mm) + 0.3 g adhesive.
  Rtm = 1 / (h A_motor), natural convection + radiation h = 10 W/m^2K over the motor's outer cylinder and
        back face; Cm = 0.7 x motor envelope volume x 7000 kg/m^3 x 500 J/kgK.
  Rtv0 = static conduction from the winding through the air clearances to pole and top plate.
  Rtm0 = 1 / (h A_motor), natural convection + radiation h = 10 W/m^2K over the motor's outer cylinder
         and back face.
  Both static values miss the forced convection of the moving coil and cone and the conduction into the
  frame; with them the coil would pass 500 K at its rated power. The published continuous power rating P
  (Jensen "rated", Celestion "power handling") is the power the coil survives, taken as dT = 180 K at the
  coil (Kapton/Nomex former, class-H adhesive limit ~200 C, 20 C ambient). So the total resistance is
  180 / P, split between coil and motor in the ratio of the static values: Rtv = Rtv0 * s, Rtm = Rtm0 * s,
  s = 180 / (P (Rtv0 + Rtm0)). Heat capacities stay the physical ones:
  Cm = 0.7 x motor envelope volume x 7000 kg/m^3 x 500 J/kgK.
"""
import sys, json, pathlib
import numpy as np
here = pathlib.Path(__file__).parent
drv = json.load(open(here.parent / "config/drivers.json"))
mot = json.load(open(here / "motors.json"))
ref = json.load(open(here / "g12h_klippel_reference.json"))
RHO_CU, RES_CU, CP_CU = 8960.0, 1.72e-8, 385.0
P_RATED = {"C12N": 50, "P10Q": 40, "P8R": 25, "P12R": 25, "C10R": 25, "G12M": 25, "V30": 60, "Blue": 15}
DT_MAX = 180.0
G12H_EDGE_MM = 7.5
K_AIR = 0.026

xr = np.array(ref["x_mm"], float); kr = np.array(ref["Kms_Nmm"]) / ref["Kms_Nmm"][5]
kpoly = np.polyfit(xr, kr, 4); kpoly = kpoly / np.polyval(kpoly, 0.0)   # Kms(0) = 1 exactly
kres = float(np.max(np.abs(np.polyval(kpoly, xr) - kr)))

X = np.round(np.arange(-10, 10.0001, 0.25), 4)          # table grid, mm (81 points)
mdir = pathlib.Path(sys.argv[1]); out = {}
for name, d in drv.items():
    if name.startswith("_"): continue
    m = json.load(open(mdir / f"motor_{name}.json"))
    bl = np.interp(X, m["x_mm"], m["Bl_norm"])
    le = np.interp(X, m["le_x_mm"], m["Le_norm"])
    s = d["R_surr"] * 1e3 / G12H_EDGE_MM
    kms = np.polyval(kpoly, X / s)
    # thermal
    Lw = d["Bl"] / d["B"]; m_cu = RHO_CU * Lw * (RES_CU * Lw / d["Re"])
    m_former = 1420 * 2 * np.pi * d["r_neck"] * 0.015 * 1e-4
    Cv = m_cu * CP_CU + m_former * 1090 + 0.3e-3 * 1500
    Rm, Lm = d["magnet_r"], d["magnet_len"]
    Rtm0 = 1 / (10.0 * (2 * np.pi * Rm * Lm + np.pi * Rm**2))
    Cm = 0.7 * np.pi * Rm**2 * Lm * 7000 * 500
    g = mot[name]; t_c = 0.5
    clr_in = (g["coil_r"] - t_c / 2 - g["pole_r"]) * 1e-3; clr_out = (g["plate_id_r"] - g["coil_r"] - t_c / 2) * 1e-3
    A = 2 * np.pi * g["coil_r"] * 1e-3 * min(g["winding"], g["top_plate"]) * 1e-3
    Rgap = 1 / (K_AIR * A / clr_in + K_AIR * A / clr_out)
    sc = DT_MAX / (P_RATED[name] * (Rgap + Rtm0)); Rtv = Rgap * sc; Rtm = Rtm0 * sc
    i0 = int(np.argmin(np.abs(X))); soft = 1 / kms < 0.75
    lo = next((float(X[k]) for k in range(i0, -1, -1) if soft[k]), None); hi = next((float(X[k]) for k in range(i0, len(X)) if soft[k]), None)
    xc = [lo, hi]
    out[name] = dict(x_mm=X.tolist(), Bl=[round(float(v), 5) for v in bl], Kms=[round(float(v), 5) for v in kms],
                     Le=[round(float(v), 5) for v in le], edge_scale=round(s, 4),
                     Cv_JK=Cv, Rtv_KW=Rtv, tau_v_s=Rtv * Cv, Rtm_KW=Rtm, Cm_JK=Cm, tau_m_s=Rtm * Cm,
                     Rtv_gap_conduction_KW=Rgap, Rtm_natural_convection_KW=Rtm0, cooling_factor=sc, coil_copper_g=m_cu * 1e3, P_rated_W=P_RATED[name],
                     XBl82_mm=m["XBl82_mm"], XC75_mm=xc, Xmax_published_mm=d.get("Xmax"),
                     B_gap_sim_T=m["B_gap_T"], B_gap_spec_T=d["B"])
    o = out[name]
    print(f"{name:5s} XBl82 {o['XBl82_mm']} XC75 {xc} Rtv {Rtv:.2f} (gap cond. {Rgap:.1f}) tau_v {o['tau_v_s']:.1f}s "
          f"Rtm {Rtm:.2f} (nat. {Rtm0:.2f}) s {sc:.3f} tau_m {o['tau_m_s']/60:.0f}min Cu {m_cu*1e3:.2f}g")
out["_kms_fit"] = dict(poly=kpoly.tolist(), max_residual=kres)
json.dump(out, open(sys.argv[2], "w"), indent=1)
print("Kms poly residual", round(kres, 4))
