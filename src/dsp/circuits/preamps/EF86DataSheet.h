#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::preamps {

/**
 * @brief EF86 small-signal pentode law fitted to the Philips EF86 data sheet
 *        (sheets dated 4.4.1956).
 *
 * Same law as the EL84 (poweramps/EL84DataSheet.h), all voltages relative to the
 * cathode:
 *   E   = Vg1 + Vg2/mu + c,  Es = s*ln(1+exp(E/s))
 *   Ik  = G*Es^ex                               (space current)
 *   kn  = (2/pi)*atan(Va/kvb)                   (anode knee)
 *   Ia  = Ik*(1-r0)*kn*(1+Va/Vl)
 *   Ig2 = Ik*(r0 + kd*(1-r0)*(1-kn))
 * mu is the printed mu g2g1 = 38.
 *
 * Fit targets (docs/reference-data/ef86-philips/, fit.py): the typical
 * characteristics (Va 250 V, Vg2 140 V, Vg1 -2 V: Ia 3.0 mA, Ig2 0.6 mA,
 * S 2 mA/V, Ri 2.5 M), both pentode resistance-coupled tables (cathode current and
 * gain of the printed stage, 200..400 V supply), the three triode-connected RC
 * tables, and readings of the Vg2 = 140 V anode family near the knee.
 * Result: RC-table cathode currents within 6.5 %, gains within 6.6 %; triode
 * tables within 9 % (current) and 5 % (gain); typical Ia +1.2 %, Ig2 -3.8 %,
 * S -7 %, Ri -13 %; anode-family readings within 9.3 %.
 *
 * Control-grid current is not on the sheet. The law below uses the same generic
 * square law as the 12AX7 phase inverters of this project (Ig = vgk^2 / 1000 A/V^2
 * for vgk > 0), declared as a model boundary.
 */
struct EF86DataSheet {
    static constexpr double kMu = 38.0;
    static constexpr double kG = 0.0008540973551655128;
    static constexpr double kEx = 1.539307148675023;
    static constexpr double kS = 0.07130230925950735;
    static constexpr double kR0 = 0.16341084557415259;
    static constexpr double kKvb = 2.2932710283588706;
    static constexpr double kVl = 7531.306525996528;
    static constexpr double kC = 0.8306752521647103;
    static constexpr double kKd = 3.576458361478699e-05;
    static constexpr double kGridK = 1.0e-3; // A/V^2, generic boundary
    static constexpr double kVaSoft = 0.25;  // V, smoothing of the anode-voltage clamp at 0 V

    struct Result {
        double ia = 0.0, ig2 = 0.0;
        double dIa_dVg = 0.0, dIa_dVs = 0.0, dIa_dVa = 0.0;
        double dIs_dVg = 0.0, dIs_dVs = 0.0, dIs_dVa = 0.0;
    };

    /// vg = Vg1k, vs = Vg2k, va = Vak.
    [[nodiscard]] static inline Result evaluate(double vg, double vs, double va) noexcept {
        Result r;
        const double e = vg + vs / kMu + kC;
        const double z = e / kS;
        double es, des;
        if (z > 30.0) { es = e; des = 1.0; }
        else if (z < -30.0) { es = kS * std::exp(z); des = std::exp(z); }
        else { const double ex = std::exp(z); es = kS * std::log1p(ex); des = ex / (1.0 + ex); }
        es = std::max(es, 1.0e-30);
        const double ik = kG * std::exp(kEx * std::log(es));
        const double dik = kEx * ik / es * des;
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
        const double b = kR0 + kKd * (1.0 - kR0) * (1.0 - kn);
        r.ig2 = ik * b;
        r.dIs_dVg = dik * b;
        r.dIs_dVs = dik * b / kMu;
        r.dIs_dVa = -ik * kKd * (1.0 - kR0) * dkn;
        return r;
    }
};

} // namespace dsp::circuits::preamps
