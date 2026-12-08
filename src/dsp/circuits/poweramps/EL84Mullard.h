#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief EL84 output pentode law fitted to the Mullard EL84 Issue 1 data sheets.
 *
 * Source: Mullard "EL84 Output Pentode", Issue 1, sheets 454-1 .. 454-4 (scans
 * published at voxac30.org.uk/vox_ac30_mullard_el84.html). Fit data, pixel
 * calibration and residuals: docs/reference-data/el84-mullard/.
 *
 * Anchors (sheet 454-1/454-2 table values; Markus' rule for power valves:
 * table values are the reference, curve families only shape the knee):
 *   Va=Vg2=250 V, Vg1=-7.3 V : Ia 48 mA, Ig2 5.5 mA, gm 11.3 mA/V, ra 38 k
 *   Va=250, Vg2=210, Vg1=-6.4: Ia 36 mA, Ig2 3.9 mA
 *   Va=Vg2=250, Vg1=-8.4     : Ia 36 mA, Ig2 4.1 mA
 *   push-pull Rk=130 (two valves), 250/250 V: Ia0 2x31, Ig2 2x3.5 mA
 *   push-pull Rk=130, 300/300 V           : Ia0 2x36, Ig2 2x4 mA
 * Knee shape: sheet 454-3 anode family (Vg2=250 V) and 454-4 transfer curves.
 *
 * Law (all voltages relative to cathode):
 *   E   = Vg1 + Vg2/mu,  Es = s*ln(1+exp(E/s))
 *   Ik  = G*Es^ex                               (space current)
 *   kn  = (2/pi)*atan(Va/kvb)                   (anode knee)
 *   Ia  = Ik*(1-r0)*kn*(1+Va/Vl)
 *   Ig2 = Ik*(1-(1-r0)*kn)                      (current not taken by the anode goes to g2)
 * Result: table anchors within 2.2 %, gm 11.32 mA/V, ra 44 k (sheet 38 k),
 * 454-3 readings within 3.5 mA (reading uncertainty 2.5 mA), push-pull
 * quiescent within 1 mA.
 *
 * Control-grid current is not on the sheets. Neither Mullard 454-1..4 nor the
 * Philips EL84 sheets (1955/57) nor Tesla (1959) publish positive-grid curves;
 * the only datasheet figure is the limit -Vg1 (Ig1 = +0.3 uA) max 1.3 V (Philips
 * limiting values), which the law below meets (no current for vgk <= 0). It uses
 * the same generic square law as the other power valves in this project
 * (Ig = vgk^2/1000 A/V^2 per valve for vgk > 0), declared as a model boundary.
 * Issue #44: in the AC30 the grid is fed through 1k5 stoppers from the ECC83
 * phase inverter (tens of kOhm source), so the source, not this law, limits the
 * grid current. Scaling kGridK by 0.25 or 4 changes the output by -37 dB or
 * less (null) and the cathode bias by 0.2 V at most
 * (docs/reference-data/ac30-spice/sensitivity.py).
 */
struct EL84Mullard {
    static constexpr double kMu = 19.847952054913552;
    static constexpr double kG = 0.0038620033773185897;
    static constexpr double kEx = 1.479989279359479;
    static constexpr double kS = 2.580745789845475;
    static constexpr double kR0 = 0.0836253866053511;
    static constexpr double kKvb = 11.221184654678433;
    static constexpr double kVl = 2586.9307191159105;
    static constexpr double kGridK = 1.0e-3; // A/V^2 per valve, generic boundary
    static constexpr double kVaSoft = 0.25;  // V, smoothing of the anode-voltage clamp at 0 V

    struct Result {
        double ia = 0.0, ig2 = 0.0;
        double dIa_dVg = 0.0, dIa_dVs = 0.0, dIa_dVa = 0.0;
        double dIs_dVg = 0.0, dIs_dVs = 0.0, dIs_dVa = 0.0;
    };

    /// vg = Vg1k, vs = Vg2k, va = Vak (single valve).
    [[nodiscard]] static inline Result evaluate(double vg, double vs, double va) noexcept {
        Result r;
        const double e = vg + vs / kMu;
        const double z = e / kS;
        double es, des; // Es and dEs/dE
        if (z > 30.0) { es = e; des = 1.0; }
        else if (z < -30.0) { es = kS * std::exp(z); des = std::exp(z); }
        else { const double ex = std::exp(z); es = kS * std::log1p(ex); des = ex / (1.0 + ex); }
        es = std::max(es, 1.0e-30);
        const double ik = kG * std::exp(kEx * std::log(es));
        const double dik = kEx * ik / es * des; // d Ik / dE
        // Anode voltage enters through a 0.25 V softplus, so the law and its slope stay
        // continuous through Va = 0 (no anode current for Va < 0). Above a few volts the
        // difference to max(Va,0) is below 1e-6 V, i.e. the fit is unchanged.
        double vaPos, dvaPos;
        {
            const double zs = va / kVaSoft;
            if (zs > 30.0) { vaPos = va; dvaPos = 1.0; }
            else if (zs < -30.0) { const double ez = std::exp(zs); vaPos = kVaSoft * ez; dvaPos = ez; }
            else { const double ez = std::exp(zs); vaPos = kVaSoft * std::log1p(ez); dvaPos = ez / (1.0 + ez); }
        }
        const double kn = (2.0 / std::numbers::pi) * std::atan(vaPos / kKvb);
        const double dkn = (2.0 / std::numbers::pi) * kKvb / (kKvb * kKvb + vaPos * vaPos) * dvaPos;
        const double sl = 1.0 + vaPos / kVl;
        const double a = (1.0 - kR0) * kn * sl;
        const double dA = (1.0 - kR0) * (dkn * sl + kn * dvaPos / kVl);
        r.ia = ik * a;
        r.dIa_dVg = dik * a;
        r.dIa_dVs = dik * a / kMu;
        r.dIa_dVa = ik * dA;
        const double b = 1.0 - (1.0 - kR0) * kn;
        r.ig2 = ik * b;
        r.dIs_dVg = dik * b;
        r.dIs_dVs = dik * b / kMu;
        r.dIs_dVa = -ik * (1.0 - kR0) * dkn;
        return r;
    }

    /// Control-grid current of ONE valve fed through its own stopper rs from node u
    /// (u relative to cathode). Exact closed form of u = vg + rs*k*vg^2.
    struct GridResult { double ig = 0.0, dIg_du = 0.0, vgk = 0.0; };
    [[nodiscard]] static inline GridResult gridThroughStopper(double u, double rs) noexcept {
        GridResult g;
        if (u <= 0.0) { g.vgk = u; return g; }
        const double a = rs * kGridK;
        const double root = std::sqrt(1.0 + 4.0 * a * u);
        const double vg = (root - 1.0) / (2.0 * a);
        g.vgk = vg;
        g.ig = kGridK * vg * vg;
        g.dIg_du = 2.0 * kGridK * vg / root; // dvg/du = 1/root
        return g;
    }
};

} // namespace dsp::circuits::poweramps
