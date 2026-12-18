#pragma once

#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief 6V6GT beam power tube law fitted to the RCA 6V6GT table values.
 *
 * Source: RCA 6V6GT typical operation (RCA receiving tube manuals; tabulated in
 * the TubePad 6V6GT chart). Data, fit script and residuals:
 * docs/reference-data/6v6gt-rca/. Following Markus' rule for power valves the
 * table values are the reference: the three class A1 single-valve rows
 * (180/180/-8.5, 250/250/-12.5, 315/225/-13: Ia, Ig2, gm, rp, power into the
 * stated load, max-signal currents) and the two class AB1 push-pull rows
 * (250/250/-15 into 10k, 285/285/-19 into 8k: zero-signal and max-signal pair
 * currents, power). No anode curve family was digitised: the knee shape is set
 * by the stated power outputs and max-signal currents.
 *
 * Law (voltages relative to cathode, one valve):
 *   E   = Vg1 + Vg2/mu,  Es = s*ln(1+exp(E/s)),  Ik = G*Es^ex     (space current)
 *   va' = (va + sqrt(va^2 + 0.25))/2                             (smooth clamp at 0 V)
 *   kn  = va' / sqrt(va'^2 + (kv*Vg2)^2)                         (anode knee)
 *   Ia  = Ik*(1-r0)*kn*(1+va/(kl*Vg2))
 * Knee and anode slope scale with the screen voltage (Child-law scaling: with all
 * electrode voltages scaled by k a beam tetrode keeps its curve shapes and the
 * currents scale by k^1.5). The Deluxe Reverb runs its screens at ~410 V, far
 * outside the RCA rows (180-285 V); a fixed knee voltage would overstate the
 * anode swing there.
 *   Ig2 = Ik*(1-(1-r0)*kn)        (space current not taken by the anode goes to g2)
 *
 * Fit result: anode currents within 3 % (zero and max signal), gm within 5 %,
 * rp within 5 %, powers within 4 % except the 180 V row (-8 %). Zero-signal
 * screen currents scatter by up to 35 % (the table's own screen values are not
 * consistent with one law); max-signal screen currents within 7 %.
 *
 * Control-grid current is not on the sheet; the caller keeps the project's
 * generic square law (1 mA at 1 V per valve) behind the grid stopper.
 */
struct Tube6V6GT {
    static constexpr double kMu = 8.940682637967049;
    static constexpr double kG = 0.0008165182030392535;
    static constexpr double kEx = 1.4620853161069904;
    static constexpr double kS = 2.603936144013279;
    static constexpr double kR0 = 0.07175500006079981;
    static constexpr double kKv = 0.12319239284342724;   // knee voltage / screen voltage
    static constexpr double kKl = 10.551938722575573;   // anode-slope voltage / screen voltage

    /// Space current Ik and dIk/dE from E = Vg1 + Vg2/mu (exact, libm).
    static inline void spaceCurrentExact(double e, double& ik, double& dik) noexcept {
        const double z = e / kS;
        const double ea = std::exp(-std::abs(z));
        const double sp = kS * (std::max(z, 0.0) + std::log1p(ea));
        const double sig = z >= 0.0 ? 1.0 / (1.0 + ea) : ea / (1.0 + ea);
        if (!(sp > 0.0)) { ik = 0.0; dik = 0.0; return; }
        const double spe = std::pow(sp, kEx - 1.0);
        ik = kG * spe * sp;
        dik = kG * kEx * spe * sig;
    }

    /**
     * Space current from a C1 cubic Hermite table over E (step 1/32 V). The
     * MSVC /fp:strict exp/log1p/pow are too slow inside the PI Newton (see the
     * AB763 perf notes). Relative error below 1e-7 (gated in ab763_tests).
     */
    class SpaceTable {
    public:
        // Reaches down to E = -40 s: overdriven grids swing far below cutoff.
        static constexpr double kLo = -110.0, kHi = 70.0, kInvStep = 32.0;
        static constexpr int kN = static_cast<int>((kHi - kLo) * kInvStep) + 1;
        static const SpaceTable& instance() noexcept { static const SpaceTable t; return t; }
        void eval(double e, double& ik, double& dik) const noexcept {
            if (e >= kHi || e < kLo) { spaceCurrentExact(e, ik, dik); return; }
            const double u = (e - kLo) * kInvStep;
            int i = static_cast<int>(u);
            if (i > kN - 2) i = kN - 2;
            const double t = u - i, h = 1.0 / kInvStep;
            const double y0 = v_[i], y1 = v_[i + 1], m0 = d_[i] * h, m1 = d_[i + 1] * h;
            const double t2 = t * t, t3 = t2 * t;
            ik = (2 * t3 - 3 * t2 + 1) * y0 + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * y1 + (t3 - t2) * m1;
            dik = ((6 * t2 - 6 * t) * y0 + (3 * t2 - 4 * t + 1) * m0 + (-6 * t2 + 6 * t) * y1 + (3 * t2 - 2 * t) * m1) * kInvStep;
        }
    private:
        SpaceTable() noexcept { for (int i = 0; i < kN; ++i) spaceCurrentExact(kLo + i / kInvStep, v_[i], d_[i]); }
        double v_[kN]{}, d_[kN]{};
    };

    /// Anode factor a(va) = (1-r0)*kn(va)*(1+va/Vl) and its slope (kvb, Vl from the screen voltage).
    static inline void anodeFactor(double va, double vs, double& a, double& da) noexcept {
        const double kvb = kKv * vs, kVl = kKl * vs;
        const double r = std::sqrt(va * va + 0.25);
        const double vp = 0.5 * (va + r);
        const double dvp = 0.5 * (1.0 + va / r);
        const double q = vp * vp + kvb * kvb;
        const double sq = std::sqrt(q);
        const double kn = vp / sq;
        const double dkn = kvb * kvb / (q * sq) * dvp;
        const double lin = 1.0 + va / kVl;
        a = (1.0 - kR0) * kn * lin;
        da = (1.0 - kR0) * (dkn * lin + kn / kVl);
    }

    struct Result { double ia = 0, ig2 = 0, gm = 0, ga = 0, gs = 0; };   // gm = dIa/dVg1, ga = dIa/dVa, gs = dIa/dVg2

    /// Plain evaluation (exact space current).
    static inline Result evaluate(double vg, double vs, double va) noexcept {
        Result r;
        double ik, dik, a, da;
        spaceCurrentExact(vg + vs / kMu, ik, dik);
        anodeFactor(va, vs, a, da);
        r.ia = ik * a; r.ig2 = ik - r.ia / (1.0 + va / (kKl * vs));
        r.gm = dik * a; r.gs = r.gm / kMu; r.ga = ik * da;
        return r;
    }

    /**
     * Valve in series with its half of the OT primary copper: va = vBase - rCopper*ia.
     * Solves ia = Ik*a(vBase - rCopper*ia) by Newton (monotone, 2-4 steps) and
     * returns ia, ig2 and the total slopes dia/dVg1 and dia/dvBase.
     */
    struct Loaded { double ia = 0, ig2 = 0, va = 0, dIdVg = 0, dIdBase = 0; };
    static inline Loaded solveLoaded(double vg, double vs, double vBase, double rCopper, double guess,
                                     bool tabulated = true) noexcept {
        Loaded out;
        double ik, dik;
        if (tabulated) SpaceTable::instance().eval(vg + vs / kMu, ik, dik);
        else spaceCurrentExact(vg + vs / kMu, ik, dik);
        if (!(ik > 0.0)) { out.va = vBase; return out; }
        double ia = guess >= 0.0 ? guess : 0.0, a = 0.0, da = 0.0, den = 1.0;
        for (int it = 0; it < 30; ++it) {
            anodeFactor(vBase - rCopper * ia, vs, a, da);
            den = 1.0 + rCopper * ik * da;
            const double step = (ia - ik * a) / den;
            ia -= step;
            // Quadratic convergence: after a step below 1e-9 A the remaining error is of
            // order 1e-15 A, so stop without a confirming pass. The slopes from this last
            // evaluation differ from those at the final ia by O(Rcu * step), i.e. < 1e-6 relative.
            if (std::abs(step) < 1.0e-9) break;
        }
        out.ia = ia;
        out.va = vBase - rCopper * ia;
        out.ig2 = ik - ia / (1.0 + out.va / (kKl * vs));
        out.dIdVg = dik * a / den;
        out.dIdBase = ik * da / den;
        return out;
    }
};

} // namespace dsp::circuits::poweramps
