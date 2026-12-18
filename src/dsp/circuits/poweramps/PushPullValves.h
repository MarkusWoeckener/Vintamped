#pragma once
#include <algorithm>
#include <cmath>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::circuits::poweramps {

/// Beam tetrode with grounded cathode behind its series anode resistance:
/// currents, anode voltage and the slopes dIa/dE (grid) and dIa/dB (supply side).
struct LoadedValve { double ia = 0, ig2 = 0, va = 0, dIaE = 0, dIaB = 0; };

/// Grid, screen and supply-side voltage of one valve, and a start value for its anode current.
struct ValveDrive { double vg = 0, vs = 0, vBase = 0, guess = 0; };

/**
 * Solves Ia = Ik a(vBase - rc Ia) by Newton. Tube is Tube6V6GT or Tube6L6GC. The iteration
 * converges quadratically: after a step below 1e-9 A the error left is of order 1e-15 A.
 */
template <class Tube>
inline LoadedValve solveLoadedValve(const ValveDrive& in, double rc) noexcept {
    LoadedValve r;
    double ik, dik;
    Tube::SpaceTable::instance().eval(in.vg + in.vs / Tube::kMu, ik, dik);
    if (!(ik > 0.0)) { r.va = in.vBase; return r; }
    double ia = std::max(in.guess, 0.0), a = 0.0, da = 0.0, den = 1.0;
    for (int it = 0; it < 30; ++it) {
        Tube::anodeFactor(in.vBase - rc * ia, in.vs, a, da);
        den = 1.0 + rc * ik * da;
        const double step = (ia - ik * a) / den;
        ia = std::max(ia - step, 0.0);
        if (std::abs(step) < 1.0e-9) break;
    }
    r.ia = ia;
    r.va = in.vBase - rc * ia;
    r.ig2 = ik - ia / (1.0 + r.va / (Tube::kKl * in.vs));
    r.dIaE = dik * a / den;
    r.dIaB = ik * da / den;
    return r;
}

/// Both valves of the push-pull pair at once, one per SIMD lane.
template <class Tube>
inline void solveLoadedPair(const ValveDrive& inA, const ValveDrive& inB, double rc, LoadedValve& ra, LoadedValve& rb) noexcept {
#if defined(__AVX2__)
    alignas(16) double ikv[2], dikv[2];
    const auto& table = Tube::SpaceTable::instance();
    table.eval(inA.vg + inA.vs / Tube::kMu, ikv[0], dikv[0]);
    table.eval(inB.vg + inB.vs / Tube::kMu, ikv[1], dikv[1]);
    for (int k = 0; k < 2; ++k) if (!(ikv[k] > 0.0)) ikv[k] = dikv[k] = 0.0;
    auto pair = [](double a, double b) { return _mm_set_pd(b, a); };
    auto set = [](double v) { return _mm_set1_pd(v); };
    auto add = [](__m128d a, __m128d b) { return _mm_add_pd(a, b); };
    auto sub = [](__m128d a, __m128d b) { return _mm_sub_pd(a, b); };
    auto mul = [](__m128d a, __m128d b) { return _mm_mul_pd(a, b); };
    const __m128d ik = _mm_load_pd(ikv), dik = _mm_load_pd(dikv), vs = pair(inA.vs, inB.vs), base = pair(inA.vBase, inB.vBase);
    const __m128d one = set(1.0), half = set(0.5), zero = _mm_setzero_pd(), rcv = set(rc), scale = set(1.0 - Tube::kR0);
    const __m128d kvb = mul(set(Tube::kKv), vs), kvb2 = mul(kvb, kvb), invVl = _mm_div_pd(one, mul(set(Tube::kKl), vs));
    __m128d ia = _mm_max_pd(pair(inA.guess, inB.guess), zero), a = zero, da = zero, invDen = one;
    for (int it = 0; it < 30; ++it) {
        // Tube::anodeFactor()
        const __m128d va = sub(base, mul(rcv, ia));
        const __m128d r = _mm_sqrt_pd(add(mul(va, va), set(0.25)));
        const __m128d vp = mul(half, add(va, r));
        const __m128d q = add(mul(vp, vp), kvb2);
        // dvp = (1 + va / r) / 2 = vp / r; 1 / r and 1 / sqrt(q) from one division.
        const __m128d sq = _mm_sqrt_pd(q);
        const __m128d w = _mm_div_pd(one, mul(r, sq));
        const __m128d invSq = mul(w, r), dvp = mul(vp, mul(w, sq));
        const __m128d kn = mul(vp, invSq), dkn = mul(mul(mul(kvb2, invSq), mul(invSq, invSq)), dvp);
        const __m128d lin = add(one, mul(va, invVl));
        a = mul(scale, mul(kn, lin));
        da = mul(scale, add(mul(dkn, lin), mul(kn, invVl)));
        invDen = _mm_div_pd(one, add(one, mul(mul(rcv, ik), da)));
        const __m128d step = mul(sub(ia, mul(ik, a)), invDen);
        ia = _mm_max_pd(sub(ia, step), zero);
        if (_mm_movemask_pd(_mm_cmpge_pd(_mm_andnot_pd(set(-0.0), step), set(1.0e-9))) == 0) break;
    }
    const __m128d va = sub(base, mul(rcv, ia));
    const __m128d ig2 = sub(ik, _mm_div_pd(ia, add(one, mul(va, invVl))));
    const __m128d dE = mul(mul(dik, a), invDen), dB = mul(mul(ik, da), invDen);
    alignas(16) double t[2];
    _mm_store_pd(t, ia);  ra.ia = t[0];   rb.ia = t[1];
    _mm_store_pd(t, va);  ra.va = t[0];   rb.va = t[1];
    _mm_store_pd(t, ig2); ra.ig2 = t[0];  rb.ig2 = t[1];
    _mm_store_pd(t, dE);  ra.dIaE = t[0]; rb.dIaE = t[1];
    _mm_store_pd(t, dB);  ra.dIaB = t[0]; rb.dIaB = t[1];
#else
    ra = solveLoadedValve<Tube>(inA, rc);
    rb = solveLoadedValve<Tube>(inB, rc);
#endif
}

} // namespace dsp::circuits::poweramps
