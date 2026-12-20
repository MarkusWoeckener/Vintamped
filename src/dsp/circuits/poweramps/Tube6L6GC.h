#pragma once

#if defined(__AVX2__)
#include <immintrin.h>
#endif
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief 6L6GC beam power tube law fitted to the Sylvania 6L6GC table values.
 *
 * Source: Sylvania 6L6GC typical operation (1959 data, tabulated in the TubePad 6L6GC chart).
 * Data, fit script and residuals: docs/reference-data/6l6gc-sylvania/. Same law and method
 * as Tube6V6GT (table values are the reference for power valves): three class A1
 * single-valve rows and six class AB1 push-pull rows (zero- and max-signal currents, gm,
 * rp, powers). The 450/400/-37 V row, the one closest to the Blackface '65 2x12 operating
 * point (460 V anodes, 458 V screens), carries weight 3.
 *
 * Law (voltages relative to cathode, one valve):
 *   E   = Vg1 + Vg2/mu,  Es = s*ln(1+exp(E/s)),  Ik = G*Es^ex
 *   kn  = va'/sqrt(va'^2 + (kv*Vg2)^2),  va' = (va + sqrt(va^2 + 0.25))/2
 *   Ia  = Ik*(1-r0)*kn*(1+va/(kl*Vg2)),  Ig2 = Ik - Ia/(1+va/(kl*Vg2))
 *
 * Fit result (fit_residuals.txt): class A anode currents within 3 %, gm within 7 %,
 * rp within 20 %; AB1 powers within 14 % (3 % on the weighted row); zero-signal pair
 * currents within 24 % (the chart's rows are not consistent with one law there:
 * 330/330/-24 and 450/350/-30 lie on opposite sides); screen currents scatter from
 * -37 % to +62 %.
 *
 * Control-grid current is not on the sheet; the caller keeps the project's generic
 * square law behind the grid stopper.
 */
struct Tube6L6GC {
    static constexpr double kMu = 7.558758260648461;
    static constexpr double kG = 0.0006259427333375259;
    static constexpr double kEx = 1.579766378919927;
    static constexpr double kS = 5.18523857313843;
    static constexpr double kR0 = 0.049232449839554646;
    static constexpr double kKv = 0.10228662889677752;   // knee voltage / screen voltage
    static constexpr double kKl = 7.2586390942152095;   // anode-slope voltage / screen voltage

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
     * AB763 perf notes of Tube6V6GT). Relative error below 1e-7 (gated in ab763_tests).
     */
    class SpaceTable {
    public:
        // Reaches down to E = -40 s: overdriven grids swing far below cutoff.
        static constexpr double kLo = -210.0, kHi = 90.0, kInvStep = 32.0;
        static constexpr int kN = static_cast<int>((kHi - kLo) * kInvStep) + 1;
        static const SpaceTable& instance() noexcept { static const SpaceTable t; return t; }
#if defined(__AVX2__)
        /// eval() at two points, the same operations in the same order: bit-identical.
        void evalPair(__m128d e, __m128d& ik, __m128d& dik) const noexcept {
            if (_mm_movemask_pd(_mm_and_pd(_mm_cmpge_pd(e, _mm_set1_pd(kLo)), _mm_cmplt_pd(e, _mm_set1_pd(kHi)))) != 3) {
                alignas(16) double x[2], a[2], b[2];
                _mm_store_pd(x, e);
                eval(x[0], a[0], b[0]); eval(x[1], a[1], b[1]);
                ik = _mm_load_pd(a); dik = _mm_load_pd(b);
                return;
            }
            auto mul = [](__m128d a, __m128d b) { return _mm_mul_pd(a, b); };
            auto add = [](__m128d a, __m128d b) { return _mm_add_pd(a, b); };
            auto sub = [](__m128d a, __m128d b) { return _mm_sub_pd(a, b); };
            const __m128d u = mul(sub(e, _mm_set1_pd(kLo)), _mm_set1_pd(kInvStep)), h = _mm_set1_pd(1.0 / kInvStep);
            const __m128i i = _mm_min_epi32(_mm_cvttpd_epi32(u), _mm_set1_epi32(kN - 2));
            const int i0 = _mm_cvtsi128_si32(i), i1 = _mm_extract_epi32(i, 1);
            const __m128d t = sub(u, _mm_cvtepi32_pd(i));
            const __m128d va = _mm_loadu_pd(v_ + i0), vb = _mm_loadu_pd(v_ + i1), da = _mm_loadu_pd(d_ + i0), db = _mm_loadu_pd(d_ + i1);
            const __m128d y0 = _mm_unpacklo_pd(va, vb), y1 = _mm_unpackhi_pd(va, vb);
            const __m128d m0 = mul(_mm_unpacklo_pd(da, db), h), m1 = mul(_mm_unpackhi_pd(da, db), h);
            const __m128d c1 = _mm_set1_pd(1.0), c2 = _mm_set1_pd(2.0), c3 = _mm_set1_pd(3.0), c4 = _mm_set1_pd(4.0), c6 = _mm_set1_pd(6.0);
            const __m128d t2 = mul(t, t), t3 = mul(t2, t), a2 = mul(c2, t3), a3 = mul(c3, t2), b6 = mul(c6, t2), s6 = mul(c6, t);
            ik = add(add(add(mul(add(sub(a2, a3), c1), y0), mul(add(sub(t3, mul(c2, t2)), t), m0)), mul(sub(a3, a2), y1)), mul(sub(t3, t2), m1));
            dik = mul(add(add(add(mul(sub(b6, s6), y0), mul(add(sub(a3, mul(c4, t)), c1), m0)), mul(sub(s6, b6), y1)), mul(sub(a3, mul(c2, t)), m1)), _mm_set1_pd(kInvStep));
        }
#endif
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
