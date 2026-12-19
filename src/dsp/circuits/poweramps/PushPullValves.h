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
 * converges quadratically: after a step below 1 uA the error left is below 1 nA.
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
        if (std::abs(step) < 1.0e-6) break;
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
        if (_mm_movemask_pd(_mm_cmpge_pd(_mm_andnot_pd(set(-0.0), step), set(1.0e-6))) == 0) break;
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

/// Valve with its screen resistor solved along: vs is the voltage at the screen itself,
/// dVsE and dVsB its slopes.
struct ScreenLoadedValve : LoadedValve { double vs = 0, dVsE = 0, dVsB = 0; };

/**
 * Both valves of the pair, each behind its anode resistance rc AND its screen resistor rs
 * (drive.vs = supply side of the screen resistor, vsGuess = start value at the screen):
 *   ia = Ik(vg + vs / mu) a(vBase - rc ia, vs),   vs = supply - rs ig2,   ig2 = Ik (1 - (1 - r0) kn)
 * Two-by-two Newton per valve, quadratic: after a step below 1 uA and 1 mV the error left is
 * below 1 nA and 1 uV.
 * The slopes dIaE and dIaB include the screen's reaction.
 */
template <class Tube>
inline void solveScreenLoadedPair(const ValveDrive (&in)[2], const double (&vsGuess)[2], double rc, double rs,
                                  ScreenLoadedValve (&out)[2]) noexcept {
    const auto& table = Tube::SpaceTable::instance();
    constexpr double kA = 1.0 - Tube::kR0, kv2 = Tube::kKv * Tube::kKv, invMu = 1.0 / Tube::kMu, invKl = 1.0 / Tube::kKl;
#if defined(__AVX2__)
    auto set = [](double v) { return _mm_set1_pd(v); };
    auto add = [](__m128d a, __m128d b) { return _mm_add_pd(a, b); };
    auto sub = [](__m128d a, __m128d b) { return _mm_sub_pd(a, b); };
    auto mul = [](__m128d a, __m128d b) { return _mm_mul_pd(a, b); };
    const __m128d one = set(1.0), zero = _mm_setzero_pd(), rcv = set(rc), rsv = set(rs), sc = set(kA);
    const __m128d vg = _mm_set_pd(in[1].vg, in[0].vg), supply = _mm_set_pd(in[1].vs, in[0].vs), base = _mm_set_pd(in[1].vBase, in[0].vBase);
    __m128d ia = _mm_max_pd(_mm_set_pd(in[1].guess, in[0].guess), zero), vs = _mm_set_pd(vsGuess[1], vsGuess[0]);
    __m128d dE = zero, dB = zero, dVsE = zero, dVsB = zero, ig2 = zero;
    for (int it = 0; it < 30; ++it) {
        __m128d ik, dik;
        table.evalPair(add(vg, mul(vs, set(invMu))), ik, dik);
        const __m128d on = _mm_cmpgt_pd(ik, zero);
        ik = _mm_and_pd(on, ik); dik = _mm_and_pd(on, dik);
        const __m128d va = sub(base, mul(rcv, ia));
        const __m128d r = _mm_sqrt_pd(add(mul(va, va), set(0.25)));
        const __m128d vp = mul(set(0.5), add(va, r));
        const __m128d k2 = mul(set(kv2), vs), kvb2 = mul(k2, vs);
        const __m128d sq = _mm_sqrt_pd(add(mul(vp, vp), kvb2));
        // 1 / r, 1 / sq and 1 / vs from one division.
        const __m128d rsq = mul(r, sq), w = _mm_div_pd(one, mul(rsq, vs));
        const __m128d invVs = mul(w, rsq), wv = mul(w, vs), invSq = mul(wv, r), dvp = mul(vp, mul(wv, sq));
        const __m128d kn = mul(sc, mul(vp, invSq)), cube = mul(sc, mul(invSq, mul(invSq, invSq)));
        const __m128d knA = mul(mul(kvb2, cube), dvp), knS = sub(zero, mul(mul(vp, k2), cube));   // d kn / d va, d vs
        const __m128d invVl = mul(set(invKl), invVs), lin = add(one, mul(va, invVl));
        const __m128d a = mul(kn, lin), aA = add(mul(knA, lin), mul(kn, invVl));
        const __m128d aS = sub(mul(knS, lin), mul(kn, mul(mul(va, invVl), invVs)));
        const __m128d rest = sub(one, kn), dikS = mul(dik, set(invMu));
        ig2 = mul(ik, rest);
        const __m128d F1 = sub(ia, mul(ik, a)), F2 = add(sub(vs, supply), mul(rsv, ig2));
        const __m128d j11 = add(one, mul(rcv, mul(ik, aA))), j12 = sub(zero, add(mul(dikS, a), mul(ik, aS)));
        const __m128d rsIkA = mul(rsv, mul(ik, knA));
        const __m128d j21 = mul(rsIkA, rcv), j22 = add(one, mul(rsv, sub(mul(dikS, rest), mul(ik, knS))));
        const __m128d inv = _mm_div_pd(one, sub(mul(j11, j22), mul(j12, j21)));
        const __m128d sIa = mul(inv, sub(mul(j22, F1), mul(j12, F2))), sVs = mul(inv, sub(mul(j11, F2), mul(j21, F1)));
        ia = _mm_max_pd(sub(ia, sIa), zero);
        // The screen stays between 10 V and its supply.
        vs = _mm_min_pd(_mm_max_pd(sub(vs, sVs), set(10.0)), supply);
        dE = mul(inv, add(mul(j22, mul(dik, a)), mul(j12, mul(rsv, mul(dik, rest)))));
        dB = mul(inv, sub(mul(j22, mul(ik, aA)), mul(j12, rsIkA)));
        dVsE = sub(zero, mul(inv, add(mul(j21, mul(dik, a)), mul(j11, mul(rsv, mul(dik, rest))))));
        dVsB = mul(inv, sub(mul(j11, rsIkA), mul(j21, mul(ik, aA))));
        const __m128d size = _mm_max_pd(_mm_andnot_pd(set(-0.0), sIa), mul(set(1.0e-3), _mm_andnot_pd(set(-0.0), sVs)));
        if (_mm_movemask_pd(_mm_cmpge_pd(size, set(1.0e-6))) == 0) break;
    }
    ig2 = mul(sub(supply, vs), set(1.0 / rs));   // at the final screen voltage, not at the last evaluation
    alignas(16) double t[2];
    auto put = [&](__m128d v, double& x, double& y) { _mm_store_pd(t, v); x = t[0]; y = t[1]; };
    put(ia, out[0].ia, out[1].ia); put(vs, out[0].vs, out[1].vs); put(ig2, out[0].ig2, out[1].ig2);
    put(sub(base, mul(rcv, ia)), out[0].va, out[1].va); put(dE, out[0].dIaE, out[1].dIaE); put(dB, out[0].dIaB, out[1].dIaB);
    put(dVsE, out[0].dVsE, out[1].dVsE); put(dVsB, out[0].dVsB, out[1].dVsB);
#else
    for (int k = 0; k < 2; ++k) {
        double ia = std::max(in[k].guess, 0.0), vs = vsGuess[k];
        for (int it = 0; it < 30; ++it) {
            double ik, dik;
            table.eval(in[k].vg + vs * invMu, ik, dik);
            if (!(ik > 0.0)) ik = dik = 0.0;
            const double va = in[k].vBase - rc * ia, r = std::sqrt(va * va + 0.25), vp = 0.5 * (va + r);
            const double k2 = kv2 * vs, sq = std::sqrt(vp * vp + k2 * vs), cube = kA / (sq * sq * sq);
            const double kn = kA * vp / sq, knA = k2 * vs * cube * (vp / r), knS = -vp * k2 * cube;
            const double invVl = invKl / vs, lin = 1.0 + va * invVl;
            const double a = kn * lin, aA = knA * lin + kn * invVl, aS = knS * lin - kn * va * invVl / vs;
            const double rest = 1.0 - kn, ig2 = ik * rest, F1 = ia - ik * a, F2 = vs - in[k].vs + rs * ig2;
            const double j11 = 1.0 + rc * ik * aA, j12 = -(dik * invMu * a + ik * aS);
            const double j21 = rs * ik * knA * rc, j22 = 1.0 + rs * (dik * invMu * rest - ik * knS);
            const double inv = 1.0 / (j11 * j22 - j12 * j21);
            const double sIa = inv * (j22 * F1 - j12 * F2), sVs = inv * (j11 * F2 - j21 * F1);
            ia = std::max(ia - sIa, 0.0);
            vs = std::min(std::max(vs - sVs, 10.0), in[k].vs);
            out[k].dIaE = inv * (j22 * dik * a + j12 * rs * dik * rest);
            out[k].dIaB = inv * (j22 * ik * aA - j12 * rs * ik * knA);
            out[k].dVsE = -inv * (j21 * dik * a + j11 * rs * dik * rest);
            out[k].dVsB = inv * (j11 * rs * ik * knA - j21 * ik * aA);
            if (std::max(std::abs(sIa), 1.0e-3 * std::abs(sVs)) < 1.0e-6) break;
        }
        out[k].ig2 = (in[k].vs - vs) / rs;
        out[k].ia = ia; out[k].vs = vs; out[k].va = in[k].vBase - rc * ia;
    }
#endif
}

} // namespace dsp::circuits::poweramps
