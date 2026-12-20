#pragma once

#include <algorithm>
#include <array>
#include <vector>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief EL84 output pentode law fitted to the Mullard EL84 Issue 1 data sheets
 *        and the Philips EL84 push-pull tables.
 *
 * Sources: Mullard "EL84 Output Pentode", Issue 1, sheets 454-1 .. 454-4 (scans
 * published at voxac30.org.uk/vox_ac30_mullard_el84.html); Philips EL84 sheet 4
 * (3.3.1955), push-pull operating characteristics class AB / class B. Fit data,
 * script and residuals: docs/reference-data/el84-mullard/.
 *
 * Table values are the reference (Markus' rule for power valves); curve families
 * only shape the knee:
 *   Mullard 454-1: Va=Vg2=250 V, Vg1=-7.3 V: Ia 48 mA, Ig2 5.5 mA, gm 11.3 mA/V, ra 38 k;
 *                  Va=250, Vg2=210, Vg1=-6.4: Ia 36, Ig2 3.9; Va=Vg2=250, Vg1=-8.4: Ia 36, Ig2 4.1
 *   Mullard 454-2: push-pull Rk=130 (two valves), 250 V: 2x31 / 2x3.5 mA; 300 V: 2x36 / 2x4 mA
 *   Philips sheet 4: two valves, 8k a-a, class AB (Rk 130) and class B (fixed bias
 *                  -11.6 V / -14.7 V), quiescent and driven (Ia, Ig2, Wo)
 * Knee shape: Mullard 454-3 anode family (Vg2=250 V) and 454-4 transfer curves.
 *
 * Law (all voltages relative to cathode):
 *   E   = Vg1 + Vg2/mu + c,  Es = s*ln(1+exp(E/s))
 *   Ik  = G*Es^ex                               (space current)
 *   kn  = (2/pi)*atan(Va/kvb)                   (anode knee)
 *   Ia  = Ik*(1-r0)*kn*(1+Va/Vl)
 *   Ig2 = Ik*(r0 + kd*(1-r0)*(1-kn))
 * Issue #46 added the offset c and the screen share kd (kd fitted to 1.009, i.e.
 * Ia+Ig2 = Ik within 1 %) and took the Philips tables into the fit: before, the
 * law carried 32-44 % too much current near cutoff (class B quiescent).
 * Result: 454-1 Ia within 1.7 %, Ig2 within 4.8 %, gm 11.75 mA/V, ra 31 k (sheet
 * 38 k), 454-3 readings within 5.3 mA; Philips class AB Ia within 6.4 %, power
 * within 7.1 %; class B Ia within 7.3 %, power 20 % high (Mullard's 454-3 family
 * itself implies about 12.5 W where Philips prints 11 W).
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
struct EL84DataSheet {
    static constexpr double kMu = 20.620027527817157;
    static constexpr double kG = 0.002704188650159398;
    static constexpr double kEx = 1.5601762699807593;
    static constexpr double kS = 1.7330996870982192;
    static constexpr double kR0 = 0.09136926016621562;
    static constexpr double kKvb = 10.114796425400812;
    static constexpr double kVl = 1538.5055539546574;
    static constexpr double kC = 1.3422825242567398;   // V, cutoff offset (issue #46)
    static constexpr double kKd = 1.009026439195584;  // screen share of the knee current (issue #46)
    static constexpr double kGridK = 1.0e-3; // A/V^2 per valve, generic boundary
    static constexpr double kVaSoft = 0.25;  // V, smoothing of the anode-voltage clamp at 0 V

    struct Result {
        double ia = 0.0, ig2 = 0.0;
        double dIa_dVg = 0.0, dIa_dVs = 0.0, dIa_dVa = 0.0;
        double dIs_dVg = 0.0, dIs_dVs = 0.0, dIs_dVa = 0.0;
    };

    /// vg = Vg1k, vs = Vg2k, va = Vak (single valve).
    [[nodiscard]] static inline Result evaluate(double vg, double vs, double va) noexcept {
        double ik, dik, a, dA, kn, dkn;
        cathodeCurrent(vg + vs / kMu + kC, ik, dik);
        anode(va, a, dA, kn, dkn);
        return combine(ik, dik, a, dA, kn, dkn);
    }

    /// Current of the cathode Ik(E) and its slope.
    static void cathodeCurrent(double e, double& ik, double& dik) noexcept {
        const double z = e / kS;
        double es, des; // Es and dEs/dE
        if (z > 30.0) { es = e; des = 1.0; }
        else if (z < -30.0) { es = kS * std::exp(z); des = std::exp(z); }
        else { const double ex = std::exp(z); es = kS * std::log1p(ex); des = ex / (1.0 + ex); }
        es = std::max(es, 1.0e-30);
        ik = kG * std::exp(kEx * std::log(es));
        dik = kEx * ik / es * des; // d Ik / dE
    }

    /// Anode share a(va) of the cathode current and the knee kn(va), with slopes.
    static void anode(double va, double& a, double& dA, double& kn, double& dkn) noexcept {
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
        kn = (2.0 / std::numbers::pi) * std::atan(vaPos / kKvb);
        dkn = (2.0 / std::numbers::pi) * kKvb / (kKvb * kKvb + vaPos * vaPos) * dvaPos;
        const double sl = 1.0 + vaPos / kVl;
        a = (1.0 - kR0) * kn * sl;
        dA = (1.0 - kR0) * (dkn * sl + kn * dvaPos / kVl);
    }

    static Result combine(double ik, double dik, double a, double dA, double kn, double dkn) noexcept {
        Result r;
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

    /// The same law from tables for the sample loop: cathode current over the control voltage e,
    /// anode factor and knee over the anode voltage, cubic between nodes with exact values and
    /// slopes. Relative error below 1e-6 (test_class_a30_output); outside the tables the law itself.
    class Table {
    public:
        static const Table& shared() { static const Table t; return t; }

        Result evaluate(double vg, double vs, double va) const noexcept {
            const double e = vg + vs / kMu + kC;
            if (!(e >= kELo && e < kEHi && va >= kFineLo && va < kCoarseHi)) return EL84DataSheet::evaluate(vg, vs, va);
            double ik, dik, a, dA, kn, dkn;
            hermite(&cathode_[0][0], 2, (e - kELo) * kEInv, kEInv, ik, dik);
            const bool fine = va < kCoarseLo;
            const double* t = fine ? &fine_[0][0] : &coarse_[0][0];
            const double u = fine ? (va - kFineLo) * kFineInv : (va - kCoarseLo) * kCoarseInv, inv = fine ? kFineInv : kCoarseInv;
            hermite(t, 4, u, inv, a, dA);
            hermite(t + 2, 4, u, inv, kn, dkn);
            return combine(ik, dik, a, dA, kn, dkn);
        }

    private:
        static constexpr double kELo = -40.0, kEHi = 72.0, kEInv = 16.0;
        static constexpr double kFineLo = -7.0, kCoarseLo = 25.0, kCoarseHi = 1025.0, kFineInv = 32.0, kCoarseInv = 1.0;
        static constexpr int kE = 1793, kFine = 1025, kCoarse = 1001;

        Table() : cathode_(kE), fine_(kFine), coarse_(kCoarse) {
            for (int i = 0; i < kE; ++i) cathodeCurrent(kELo + i / kEInv, cathode_[i][0], cathode_[i][1]);
            for (int i = 0; i < kFine; ++i) anode(kFineLo + i / kFineInv, fine_[i][0], fine_[i][1], fine_[i][2], fine_[i][3]);
            for (int i = 0; i < kCoarse; ++i) anode(kCoarseLo + i / kCoarseInv, coarse_[i][0], coarse_[i][1], coarse_[i][2], coarse_[i][3]);
        }

        /// Value and slope at cell position u; nodes of `stride` entries, value first, slope second.
        static void hermite(const double* nodes, int stride, double u, double inv, double& y, double& dy) noexcept {
            const int i = static_cast<int>(u);
            const double *p = nodes + stride * i, *q = p + stride, t = u - i, h = 1.0 / inv;
            const double m0 = p[1] * h, m1 = q[1] * h, d = q[0] - p[0], c2 = 3.0 * d - 2.0 * m0 - m1, c3 = m0 + m1 - 2.0 * d;
            y = (p[0] + t * m0) + t * t * (c2 + t * c3);
            dy = (m0 + t * (2.0 * c2 + 3.0 * t * c3)) * inv;
        }
        std::vector<std::array<double, 2>> cathode_;
        std::vector<std::array<double, 4>> fine_, coarse_;
    };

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
