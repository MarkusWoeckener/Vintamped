#pragma once
#include "TungSol5881.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::wdf {

// Specialized exact evaluator of the documented TungSol5881 device laws.
// Preserves all reference curves, knots, anchors, and analytic derivatives
// using an exact common-knot piecewise-cubic table, O(1) bin indexing, and AVX2.
class TungSol5881Fast {
public:
    using Result = TungSol5881::Result;
    struct Values {
        double ia = 0.0, is = 0.0;
    };

    static void prepare() {
        std::call_once(initialized_, [] {
            using namespace tungsol5881_detail;
            buildPlateCommonKnots();
            buildScreen300CommonKnots();
            for (std::size_t c = 0; c < 5; ++c) buildCurveBins(screenCurves[c], screenBins_[c]);
            buildCurveBins(screenTrace, traceBins_);
            buildFactorBins();
            sqrt250Over300_ = std::sqrt(250.0 / 300.0);
            tailToScreenScale_ = factorFirstCurrent * std::pow((-25.0 - cutoff) / (factorFirstGrid - cutoff), tailExponent);
            for (int k = 0; k <= kTailMaxExp; ++k) {
                tailPow2Neg_[static_cast<std::size_t>(k)] = static_cast<double>(
                    std::pow(2.0L, -static_cast<long double>(k) * static_cast<long double>(tailExponent)));
            }
            for (std::size_t i = 0; i < 64; ++i) {
                const double mid = 1.0 + (double(i) + 0.5) / 64.0;
                tailInvMid_[i] = 1.0 / mid;
                tailMantPow_[i] = static_cast<double>(
                    std::pow(static_cast<long double>(mid), static_cast<long double>(tailExponent)));
            }
            ready_.store(true, std::memory_order_release);
        });
    }

    static bool ready() noexcept { return ready_.load(std::memory_order_acquire); }

    static Result evaluate(double vg, double vp, double vs) noexcept {
        if (!ready()) [[unlikely]] return TungSol5881::evaluate(vg, vp, vs);
        if (!std::isfinite(vg) || !std::isfinite(vp) || !std::isfinite(vs) || vs <= 0.0) return {};
        const double invVs = 1.0 / vs;
        const double invR = 250.0 * invVs;
        const double gn = vg * invR;
        if (gn <= tungsol5881_detail::cutoff) return {};
        const double r = vs * (1.0 / 250.0);
        const double pNonNeg = vp < 0.0 ? 0.0 : vp;
        return evaluatePrecomp(vg, vp, vs, invVs, invR, r, std::sqrt(r), gn, pNonNeg * invR);
    }

    static inline void evaluatePair(
        double vg0, double vp0, double vs0,
        double vg1, double vp1, double vs1,
        Result& out0, Result& out1) noexcept {
        if (!ready() || !(vs0 > 0.0 && vs1 > 0.0 &&
            std::isfinite(vg0) && std::isfinite(vp0) && std::isfinite(vs0) &&
            std::isfinite(vg1) && std::isfinite(vp1) && std::isfinite(vs1))) [[unlikely]] {
            out0 = evaluate(vg0, vp0, vs0);
            out1 = evaluate(vg1, vp1, vs1);
            return;
        }
#if defined(__AVX2__)
        const __m128d vVs = _mm_set_pd(vs1, vs0);
        const __m128d vInvVs = _mm_div_pd(_mm_set1_pd(1.0), vVs);
        const __m128d vR = _mm_mul_pd(vVs, _mm_set1_pd(1.0 / 250.0));
        const __m128d vRSqrt = _mm_sqrt_pd(vR);
        const __m128d vInvR = _mm_mul_pd(_mm_set1_pd(250.0), vInvVs);
        const __m128d vGn = _mm_mul_pd(_mm_set_pd(vg1, vg0), vInvR);
        const __m128d vPn = _mm_mul_pd(_mm_max_pd(_mm_setzero_pd(), _mm_set_pd(vp1, vp0)), vInvR);
        alignas(16) double invVsA[2], invRA[2], rA[2], rSqrtA[2], gnA[2], pnA[2];
        _mm_store_pd(invVsA, vInvVs);
        _mm_store_pd(invRA, vInvR);
        _mm_store_pd(rA, vR);
        _mm_store_pd(rSqrtA, vRSqrt);
        _mm_store_pd(gnA, vGn);
        _mm_store_pd(pnA, vPn);
        out0 = evaluatePrecomp(vg0, vp0, vs0, invVsA[0], invRA[0], rA[0], rSqrtA[0], gnA[0], pnA[0]);
        out1 = evaluatePrecomp(vg1, vp1, vs1, invVsA[1], invRA[1], rA[1], rSqrtA[1], gnA[1], pnA[1]);
#else
        out0 = evaluate(vg0, vp0, vs0);
        out1 = evaluate(vg1, vp1, vs1);
#endif
    }

    static inline Result evaluatePrecomp(double vg, double vp, double vs,
                                         double invVs, double invR, double r, double rSqrt,
                                         double gn, double pn) noexcept {
        using namespace tungsol5881_detail;
        if (gn <= cutoff) return {};

        double sharedTail = -1.0;
        const bool hasTail = (gn < -25.0);
        if (hasTail) {
            sharedTail = tailPower((gn - cutoff) / (-25.0 - cutoff));
        }

        Result out{};
        if (vp > 0.0) {
            D1 cachedZero{};
            bool hasZero = false;
            bool usedDirectRatio = false;
            D2 directRatio{};
            std::size_t kIdx = 0;
            const D2 f = family2D(gn, pn, sharedTail, cachedZero, hasZero, kIdx, directRatio, usedDirectRatio);
            D2 ratio{};
            bool haveRatio = false;
            if (usedDirectRatio) {
                ratio = directRatio;
                haveRatio = (ratio.v > 0.0);
            } else if (f.v > 0.0) {
                D1 c = cachedZero;
                if (!hasZero) {
                    const auto& knot = plateKnots_[kIdx];
                    const double dx = pn - knot.x0;
                    const double v3 = ((knot.a[3] * dx + knot.b[3]) * dx + knot.c[3]) * dx + knot.d[3];
                    c = v3 > 0.0 ? D1{v3, (3.0 * knot.a[3] * dx + 2.0 * knot.b[3]) * dx + knot.c[3]} : D1{};
                }
                if (c.v > 1e-18) {
                    const double invC = 1.0 / c.v;
                    const double rv = f.v * invC;
                    ratio = {rv, f.gx * invC, (f.gy - rv * c.d) * invC};
                    haveRatio = true;
                }
            }
            if (haveRatio) {
                const D2 zg = zeroGrid2D(vs, vp, rSqrt, invVs);
                if (zg.v > 0.0 || zg.gx != 0.0 || zg.gy != 0.0) {
                    out.ia = ratio.v * zg.v;
                    out.dIa_dVg = ratio.gx * zg.v * invR;
                    out.dIa_dVp = ratio.gy * zg.v * invR + ratio.v * zg.gy;
                    out.dIa_dVs = (-ratio.gx * gn - ratio.gy * pn) * zg.v * invVs + ratio.v * zg.gx;
                }
            }
            if (vs < 295.0 && vs > 175.0 && vg > -24.5 && vg < -10.5 && vp > 150.0 && vp < 460.0) [[unlikely]] {
                for (const auto& a : anchors) {
                    const double dg = vg - a.g, dp = vp - a.p, ds = vs - a.s;
                    if (std::abs(dg) >= 2.0 || std::abs(dp) >= 100.0 || std::abs(ds) >= 25.0) continue;
                    const D1 bg = bump1D(dg * 0.5, 2.0);
                    const D1 bp = bump1D(dp * 0.01, 100.0);
                    const D1 bs = bump1D(ds * 0.04, 25.0);
                    const double delta = a.current + a.gm * dg + a.gp * dp;
                    const double w = bg.v * bp.v * bs.v;
                    out.ia += delta * w;
                    out.dIa_dVg += a.gm * w + delta * bg.d * bp.v * bs.v;
                    out.dIa_dVp += a.gp * w + delta * bg.v * bp.d * bs.v;
                    out.dIa_dVs += delta * bg.v * bp.v * bs.d;
                }
            }
            if (out.ia <= 0.0) {
                out.ia = out.dIa_dVg = out.dIa_dVp = out.dIa_dVs = 0.0;
            }
        }

        const D1 ib = screenBase1D(pn);
        const D1 sf = screenFactor1D(gn, hasTail ? sharedTail : -1.0);
        const double scale = r * rSqrt;
        const double isVal = ib.v * sf.v * scale;
        if (isVal > 0.0) {
            out.is = isVal;
            out.dIs_dVg = ib.v * sf.d * rSqrt;
            out.dIs_dVp = (vp >= 0.0) ? (ib.d * sf.v * rSqrt) : 0.0;
            out.dIs_dVs = (1.5 * ib.v * sf.v - ib.d * pn * sf.v - ib.v * sf.d * gn) * scale * invVs;
        }

        out.ia *= 0.001;
        out.is *= 0.001;
        out.dIa_dVg *= 0.001;
        out.dIa_dVp *= 0.001;
        out.dIa_dVs *= 0.001;
        out.dIs_dVg *= 0.001;
        out.dIs_dVp *= 0.001;
        out.dIs_dVs *= 0.001;
        return out;
    }

    static Values evaluateValues(double vg, double vp, double vs) noexcept {
        if (!ready()) [[unlikely]] {
            const auto r = TungSol5881::evaluate(vg, vp, vs);
            return {r.ia, r.is};
        }
        if (!std::isfinite(vg) || !std::isfinite(vp) || !std::isfinite(vs) || vs <= 0.0) return {};
        const double invVs = 1.0 / vs;
        const double invR = 250.0 * invVs;
        const double gn = vg * invR;
        if (gn <= tungsol5881_detail::cutoff) return {};
        const double r = vs * (1.0 / 250.0);
        const double pNonNeg = vp < 0.0 ? 0.0 : vp;
        return evaluateValuesPrecomp(vg, vp, vs, invVs, r, std::sqrt(r), gn, pNonNeg * invR);
    }

    static inline void evaluateValuesPair(
        double vg0, double vp0, double vs0,
        double vg1, double vp1, double vs1,
        Values& out0, Values& out1) noexcept {
        if (!ready() || !(vs0 > 0.0 && vs1 > 0.0 &&
            std::isfinite(vg0) && std::isfinite(vp0) && std::isfinite(vs0) &&
            std::isfinite(vg1) && std::isfinite(vp1) && std::isfinite(vs1))) [[unlikely]] {
            out0 = evaluateValues(vg0, vp0, vs0);
            out1 = evaluateValues(vg1, vp1, vs1);
            return;
        }
#if defined(__AVX2__)
        const __m128d vVs = _mm_set_pd(vs1, vs0);
        const __m128d vInvVs = _mm_div_pd(_mm_set1_pd(1.0), vVs);
        const __m128d vR = _mm_mul_pd(vVs, _mm_set1_pd(1.0 / 250.0));
        const __m128d vRSqrt = _mm_sqrt_pd(vR);
        const __m128d vInvR = _mm_mul_pd(_mm_set1_pd(250.0), vInvVs);
        const __m128d vGn = _mm_mul_pd(_mm_set_pd(vg1, vg0), vInvR);
        const __m128d vPn = _mm_mul_pd(_mm_max_pd(_mm_setzero_pd(), _mm_set_pd(vp1, vp0)), vInvR);
        alignas(16) double invVsA[2], rA[2], rSqrtA[2], gnA[2], pnA[2];
        _mm_store_pd(invVsA, vInvVs);
        _mm_store_pd(rA, vR);
        _mm_store_pd(rSqrtA, vRSqrt);
        _mm_store_pd(gnA, vGn);
        _mm_store_pd(pnA, vPn);
        out0 = evaluateValuesPrecomp(vg0, vp0, vs0, invVsA[0], rA[0], rSqrtA[0], gnA[0], pnA[0]);
        out1 = evaluateValuesPrecomp(vg1, vp1, vs1, invVsA[1], rA[1], rSqrtA[1], gnA[1], pnA[1]);
#else
        out0 = evaluateValues(vg0, vp0, vs0);
        out1 = evaluateValues(vg1, vp1, vs1);
#endif
    }

    static inline Values evaluateValuesPrecomp(double vg, double vp, double vs,
                                               double invVs, double r, double rSqrt,
                                               double gn, double pn) noexcept {
        using namespace tungsol5881_detail;
        if (gn <= cutoff) return {};

        double sharedTail = -1.0;
        const bool hasTail = (gn < -25.0);
        if (hasTail) {
            sharedTail = tailPower((gn - cutoff) / (-25.0 - cutoff));
        }

        Values out{};
        if (vp > 0.0) {
            double directRatio = 0.0;
            bool usedDirectRatio = false;
            double cachedZero = 0.0;
            bool hasZero = false;
            std::size_t kIdx = 0;
            const double fVal = familyValAndRatio(gn, pn, sharedTail, cachedZero, hasZero, kIdx, directRatio, usedDirectRatio);
            if (usedDirectRatio) {
                if (directRatio > 0.0) {
                    const double zgVal = zeroGridVal(vs, vp, rSqrt, invVs);
                    if (zgVal > 0.0) {
                        out.ia = directRatio * zgVal;
                    }
                }
            } else if (fVal > 0.0) {
                double cVal = cachedZero;
                if (!hasZero) {
                    const auto& knot = plateKnots_[kIdx];
                    const double dx = pn - knot.x0;
                    const double v3 = ((knot.a[3] * dx + knot.b[3]) * dx + knot.c[3]) * dx + knot.d[3];
                    cVal = v3 > 0.0 ? v3 : 0.0;
                }
                if (cVal > 1e-18) {
                    const double zgVal = zeroGridVal(vs, vp, rSqrt, invVs);
                    if (zgVal > 0.0) {
                        const double invC = 1.0 / cVal;
                        out.ia = (fVal * invC) * zgVal;
                    }
                }
            }
            if (vs < 295.0 && vs > 175.0 && vg > -24.5 && vg < -10.5 && vp > 150.0 && vp < 460.0) [[unlikely]] {
                for (const auto& a : anchors) {
                    const double dg = vg - a.g, dp = vp - a.p, ds = vs - a.s;
                    if (std::abs(dg) >= 2.0 || std::abs(dp) >= 100.0 || std::abs(ds) >= 25.0) continue;
                    const double qg = 1.0 - (dg * 0.5) * (dg * 0.5);
                    const double qp = 1.0 - (dp * 0.01) * (dp * 0.01);
                    const double qs = 1.0 - (ds * 0.04) * (ds * 0.04);
                    const double w = (qg * qg * qg) * (qp * qp * qp) * (qs * qs * qs);
                    out.ia += (a.current + a.gm * dg + a.gp * dp) * w;
                }
            }
            if (out.ia <= 0.0) out.ia = 0.0;
        }

        const double ibVal = screenBaseVal(pn);
        const double sfVal = screenFactorVal(gn, hasTail ? sharedTail : -1.0);
        const double scale = r * rSqrt;
        const double isVal = ibVal * sfVal * scale;
        if (isVal > 0.0) out.is = isVal;

        out.ia *= 0.001;
        out.is *= 0.001;
        return out;
    }

private:
    struct D1 {
        double v = 0.0, d = 0.0;
    };
    struct D2 {
        double v = 0.0, gx = 0.0, gy = 0.0;
    };
    struct alignas(32) CommonKnot {
        double x0;
        alignas(32) double a[8];
        alignas(32) double b[8];
        alignas(32) double c[8];
        alignas(32) double d[8];
    };
    struct alignas(32) Screen300Knot {
        double x0;
        alignas(32) double a[4];
        alignas(32) double b[4];
        alignas(32) double c[4];
        alignas(32) double d[4];
    };

    static constexpr std::size_t kPlateBins = 1024;
    static constexpr double kPlateBinMax = 700.0;
    static constexpr std::size_t kCurveBins = 256;
    static constexpr double kCurveBinMax = 650.0;
    static constexpr std::size_t kFactorBins = 64;

    static constexpr std::size_t kMaxPlateKnots = 48;
    static constexpr std::size_t kMaxScreen300Knots = 32;
    static constexpr int kTailMaxExp = 120;

    inline static std::once_flag initialized_;
    inline static std::atomic<bool> ready_{false};
    inline static std::array<CommonKnot, kMaxPlateKnots> plateKnots_;
    inline static std::size_t plateKnotCount_ = 0;
    inline static std::array<Screen300Knot, kMaxScreen300Knots> screen300Knots_;
    inline static std::size_t screen300KnotCount_ = 0;
    inline static std::array<uint8_t, kPlateBins> plateBin_{};
    inline static std::array<uint8_t, kCurveBins> screen300Bin_{};
    inline static std::array<std::array<uint8_t, kCurveBins>, 5> screenBins_{};
    inline static std::array<uint8_t, kCurveBins> traceBins_{};
    inline static std::array<uint8_t, kFactorBins> factorBins_{};
    inline static std::array<double, kTailMaxExp + 1> tailPow2Neg_{};
    inline static std::array<double, 64> tailMantPow_{};
    inline static std::array<double, 64> tailInvMid_{};
    inline static double tailToScreenScale_ = 0.0;
    inline static double sqrt250Over300_ = 0.0;

    friend constexpr D1 operator+(D1 a, D1 b) noexcept { return {a.v + b.v, a.d + b.d}; }
    friend constexpr D1 operator-(D1 a, D1 b) noexcept { return {a.v - b.v, a.d - b.d}; }
    friend constexpr D1 operator*(D1 a, D1 b) noexcept { return {a.v * b.v, a.d * b.v + a.v * b.d}; }
    friend constexpr D1 operator*(double s, D1 a) noexcept { return {s * a.v, s * a.d}; }
    friend constexpr D1 operator*(D1 a, double s) noexcept { return {a.v * s, a.d * s}; }
    friend constexpr D1 operator/(D1 a, double s) noexcept { const double inv = 1.0 / s; return {a.v * inv, a.d * inv}; }
    friend constexpr D1 operator/(D1 a, D1 b) noexcept { const double inv = 1.0 / b.v; return {a.v * inv, (a.d - a.v * inv * b.d) * inv}; }

    friend constexpr D2 operator+(D2 a, D2 b) noexcept { return {a.v + b.v, a.gx + b.gx, a.gy + b.gy}; }
    friend constexpr D2 operator-(D2 a, D2 b) noexcept { return {a.v - b.v, a.gx - b.gx, a.gy - b.gy}; }
    friend constexpr D2 operator*(D2 a, D2 b) noexcept { return {a.v * b.v, a.gx * b.v + a.v * b.gx, a.gy * b.v + a.v * b.gy}; }
    friend constexpr D2 operator*(double s, D2 a) noexcept { return {s * a.v, s * a.gx, s * a.gy}; }
    friend constexpr D2 operator/(D2 a, D2 b) noexcept {
        const double inv = 1.0 / b.v;
        return {a.v * inv, (a.gx - a.v * inv * b.gx) * inv, (a.gy - a.v * inv * b.gy) * inv};
    }

    static void buildPlateCommonKnots() {
        using namespace tungsol5881_detail;
        std::vector<double> xs;
        for (int c = 0; c < 7; ++c) {
            for (std::size_t i = 0; i < plateCurves[c].size; ++i) {
                xs.push_back(plateCurves[c].data[i].x);
            }
        }
        std::sort(xs.begin(), xs.end());
        std::vector<double> uniqueXs;
        for (double x : xs) {
            if (uniqueXs.empty() || std::abs(x - uniqueXs.back()) > 1e-12) uniqueXs.push_back(x);
        }
        assert(uniqueXs.size() <= kMaxPlateKnots);
        plateKnotCount_ = std::min(uniqueXs.size(), kMaxPlateKnots);
        for (std::size_t m = 0; m < plateKnotCount_; ++m) {
            const double xm = uniqueXs[m];
            plateKnots_[m].x0 = xm;
            for (int c = 0; c < 7; ++c) {
                const auto curve = plateCurves[c];
                std::size_t lo = 0, hi = curve.size - 1;
                while (lo + 1 < hi) {
                    const auto mid = (lo + hi) / 2;
                    if (xm < curve.data[mid].x) hi = mid;
                    else lo = mid;
                }
                if (xm >= curve.data[curve.size - 1].x) lo = curve.size - 1;
                const auto& k = curve.data[lo];
                const double dt = xm - k.x;
                plateKnots_[m].a[c] = k.a;
                plateKnots_[m].b[c] = 3.0 * k.a * dt + k.b;
                plateKnots_[m].c[c] = (3.0 * k.a * dt + 2.0 * k.b) * dt + k.c;
                plateKnots_[m].d[c] = ((k.a * dt + k.b) * dt + k.c) * dt + k.d;
            }
        }
        const double step = kPlateBinMax / double(kPlateBins - 1);
        std::size_t kIdx = 0;
        for (std::size_t b = 0; b < kPlateBins; ++b) {
            const double xStart = double(b) * step;
            while (kIdx + 1 < plateKnotCount_ && plateKnots_[kIdx + 1].x0 <= xStart) ++kIdx;
            plateBin_[b] = static_cast<uint8_t>(kIdx);
        }
    }

    static void buildScreen300CommonKnots() {
        using namespace tungsol5881_detail;
        std::vector<double> xs;
        for (int c = 2; c <= 4; ++c) {
            for (std::size_t i = 0; i < screenCurves[c].size; ++i) {
                xs.push_back(screenCurves[c].data[i].x);
            }
        }
        std::sort(xs.begin(), xs.end());
        std::vector<double> uniqueXs;
        for (double x : xs) {
            if (uniqueXs.empty() || std::abs(x - uniqueXs.back()) > 1e-12) uniqueXs.push_back(x);
        }
        assert(uniqueXs.size() <= kMaxScreen300Knots);
        screen300KnotCount_ = std::min(uniqueXs.size(), kMaxScreen300Knots);
        for (std::size_t m = 0; m < screen300KnotCount_; ++m) {
            const double xm = uniqueXs[m];
            screen300Knots_[m].x0 = xm;
            for (int lane = 0; lane < 3; ++lane) {
                const auto curve = screenCurves[2 + lane];
                std::size_t lo = 0, hi = curve.size - 1;
                while (lo + 1 < hi) {
                    const auto mid = (lo + hi) / 2;
                    if (xm < curve.data[mid].x) hi = mid;
                    else lo = mid;
                }
                if (xm >= curve.data[curve.size - 1].x) lo = curve.size - 1;
                const auto& k = curve.data[lo];
                const double dt = xm - k.x;
                screen300Knots_[m].a[lane] = k.a;
                screen300Knots_[m].b[lane] = 3.0 * k.a * dt + k.b;
                screen300Knots_[m].c[lane] = (3.0 * k.a * dt + 2.0 * k.b) * dt + k.c;
                screen300Knots_[m].d[lane] = ((k.a * dt + k.b) * dt + k.c) * dt + k.d;
            }
        }
        const double step = kCurveBinMax / double(kCurveBins - 1);
        std::size_t kIdx = 0;
        for (std::size_t b = 0; b < kCurveBins; ++b) {
            const double xStart = double(b) * step;
            while (kIdx + 1 < screen300KnotCount_ && screen300Knots_[kIdx + 1].x0 <= xStart) ++kIdx;
            screen300Bin_[b] = static_cast<uint8_t>(kIdx);
        }
    }

    static void buildCurveBins(tungsol5881_detail::Curve f, std::array<uint8_t, kCurveBins>& bins) {
        const double step = kCurveBinMax / double(kCurveBins - 1);
        std::size_t kIdx = 0;
        for (std::size_t b = 0; b < kCurveBins; ++b) {
            const double xStart = double(b) * step;
            while (kIdx + 1 < f.size && f.data[kIdx + 1].x <= xStart) ++kIdx;
            bins[b] = static_cast<uint8_t>(kIdx);
        }
    }

    static void buildFactorBins() {
        using namespace tungsol5881_detail;
        const double lo = factorFirstGrid;
        const double span = 0.0 - lo;
        const double step = span / double(kFactorBins - 1);
        std::size_t kIdx = 0;
        for (std::size_t b = 0; b < kFactorBins; ++b) {
            const double xStart = lo + double(b) * step;
            while (kIdx + 1 < screenFactor.size && screenFactor.data[kIdx + 1].x <= xStart) ++kIdx;
            factorBins_[b] = static_cast<uint8_t>(kIdx);
        }
    }

    static inline std::size_t findCommonPlateKnot(double pn) noexcept {
        const int n = static_cast<int>(plateKnotCount_);
        if (pn >= plateKnots_[n - 1].x0) [[unlikely]] return static_cast<std::size_t>(n - 1);
        const int raw = static_cast<int>(pn * (double(kPlateBins - 1) / kPlateBinMax));
        const int bin = raw < 0 ? 0 : (raw < int(kPlateBins) ? raw : int(kPlateBins - 1));
        int idx = plateBin_[static_cast<std::size_t>(bin)];
        while (idx + 1 < n && pn >= plateKnots_[idx + 1].x0) ++idx;
        return static_cast<std::size_t>(idx);
    }

    static inline std::size_t findScreen300Knot(double p) noexcept {
        const int n = static_cast<int>(screen300KnotCount_);
        if (p >= screen300Knots_[n - 1].x0) [[unlikely]] return static_cast<std::size_t>(n - 1);
        const int raw = static_cast<int>(p * (double(kCurveBins - 1) / kCurveBinMax));
        const int bin = raw < 0 ? 0 : (raw < int(kCurveBins) ? raw : int(kCurveBins - 1));
        int idx = screen300Bin_[static_cast<std::size_t>(bin)];
        while (idx + 1 < n && p >= screen300Knots_[idx + 1].x0) ++idx;
        return static_cast<std::size_t>(idx);
    }

    static inline std::size_t findCurveKnot(tungsol5881_detail::Curve f, const std::array<uint8_t, kCurveBins>& bins, double x) noexcept {
        const int n = static_cast<int>(f.size);
        if (x >= f.data[n - 1].x) [[unlikely]] return static_cast<std::size_t>(n - 1);
        const int raw = static_cast<int>(x * (double(kCurveBins - 1) / kCurveBinMax));
        const int bin = raw < 0 ? 0 : (raw < int(kCurveBins) ? raw : int(kCurveBins - 1));
        int idx = bins[static_cast<std::size_t>(bin)];
        while (idx + 1 < n && x >= f.data[idx + 1].x) ++idx;
        return static_cast<std::size_t>(idx);
    }

    static inline std::size_t findFactorKnot(double x) noexcept {
        using namespace tungsol5881_detail;
        constexpr double lo = factorFirstGrid;
        constexpr double invSpan = double(kFactorBins - 1) / (0.0 - lo);
        const int n = static_cast<int>(screenFactor.size);
        if (x >= screenFactor.data[n - 1].x) [[unlikely]] return static_cast<std::size_t>(n - 1);
        const int raw = static_cast<int>((x - lo) * invSpan);
        const int bin = raw < 0 ? 0 : (raw < int(kFactorBins) ? raw : int(kFactorBins - 1));
        int idx = factorBins_[static_cast<std::size_t>(bin)];
        while (idx + 1 < n && x >= screenFactor.data[idx + 1].x) ++idx;
        return static_cast<std::size_t>(idx);
    }

    static D1 bump1D(double x, double width) noexcept {
        const double q = 1.0 - x * x;
        return {q * q * q, -6.0 * x * q * q / width};
    }

    static D1 curve1D(tungsol5881_detail::Curve f, std::size_t idx, double x) noexcept {
        const auto& k = f.data[idx];
        const double dx = x - k.x;
        const double v = ((k.a * dx + k.b) * dx + k.c) * dx + k.d;
        if (v <= 0.0) return {};
        return {v, (3.0 * k.a * dx + 2.0 * k.b) * dx + k.c};
    }

    static double curveVal(tungsol5881_detail::Curve f, std::size_t idx, double x) noexcept {
        const auto& k = f.data[idx];
        const double dx = x - k.x;
        const double dx2 = dx * dx;
        const double v = (k.a * dx + k.b) * dx2 + (k.c * dx + k.d);
        return v > 0.0 ? v : 0.0;
    }

    static D1 curveDeriv1D(tungsol5881_detail::Curve f, std::size_t idx, double x) noexcept {
        const auto& k = f.data[idx];
        const double dx = x - k.x;
        return {(3.0 * k.a * dx + 2.0 * k.b) * dx + k.c, 6.0 * k.a * dx + 2.0 * k.b};
    }

    static void eval4Plate(std::size_t kIdx, double pn, int base, D1 out[4]) noexcept {
        const auto& knot = plateKnots_[kIdx];
        const double dxScalar = pn - knot.x0;
#if defined(__AVX2__)
        const __m256d dx = _mm256_set1_pd(dxScalar);
        const __m256d dx2 = _mm256_mul_pd(dx, dx);
        const __m256d va = _mm256_loadu_pd(&knot.a[base]);
        const __m256d vb = _mm256_loadu_pd(&knot.b[base]);
        const __m256d vc = _mm256_loadu_pd(&knot.c[base]);
        const __m256d vd = _mm256_loadu_pd(&knot.d[base]);
        __m256d v = _mm256_fmadd_pd(_mm256_fmadd_pd(va, dx, vb), dx2, _mm256_fmadd_pd(vc, dx, vd));
        const __m256d zero = _mm256_setzero_pd();
        const __m256d mask = _mm256_cmp_pd(v, zero, _CMP_GT_OQ);
        v = _mm256_and_pd(v, mask);
        const __m256d c3 = _mm256_set1_pd(3.0);
        const __m256d c2 = _mm256_set1_pd(2.0);
        __m256d dv = _mm256_fmadd_pd(_mm256_fmadd_pd(_mm256_mul_pd(c3, va), dx, _mm256_mul_pd(c2, vb)), dx, vc);
        dv = _mm256_and_pd(dv, mask);
        alignas(32) double vs[4], dvs[4];
        _mm256_store_pd(vs, v);
        _mm256_store_pd(dvs, dv);
        for (int i = 0; i < 4; ++i) out[i] = {vs[i], dvs[i]};
#else
        for (int i = 0; i < 4; ++i) {
            const int c = base + i;
            const double v = ((knot.a[c] * dxScalar + knot.b[c]) * dxScalar + knot.c[c]) * dxScalar + knot.d[c];
            if (v > 0.0) out[i] = {v, (3.0 * knot.a[c] * dxScalar + 2.0 * knot.b[c]) * dxScalar + knot.c[c]};
            else out[i] = {};
        }
#endif
    }

    static void eval4PlateValues(std::size_t kIdx, double pn, int base, double out[4]) noexcept {
        const auto& knot = plateKnots_[kIdx];
        const double dxScalar = pn - knot.x0;
#if defined(__AVX2__)
        const __m256d dx = _mm256_set1_pd(dxScalar);
        const __m256d dx2 = _mm256_mul_pd(dx, dx);
        const __m256d va = _mm256_loadu_pd(&knot.a[base]);
        const __m256d vb = _mm256_loadu_pd(&knot.b[base]);
        const __m256d vc = _mm256_loadu_pd(&knot.c[base]);
        const __m256d vd = _mm256_loadu_pd(&knot.d[base]);
        __m256d v = _mm256_fmadd_pd(_mm256_fmadd_pd(va, dx, vb), dx2, _mm256_fmadd_pd(vc, dx, vd));
        const __m256d zero = _mm256_setzero_pd();
        v = _mm256_and_pd(v, _mm256_cmp_pd(v, zero, _CMP_GT_OQ));
        _mm256_storeu_pd(out, v);
#else
        for (int i = 0; i < 4; ++i) {
            const int c = base + i;
            const double v = ((knot.a[c] * dxScalar + knot.b[c]) * dxScalar + knot.c[c]) * dxScalar + knot.d[c];
            out[i] = v > 0.0 ? v : 0.0;
        }
#endif
    }

    static void eval4Screen300(std::size_t kIdx, double p, D1 y[3], D1& c4d) noexcept {
        const auto& knot = screen300Knots_[kIdx];
        const double dxScalar = p - knot.x0;
#if defined(__AVX2__)
        const __m256d dx = _mm256_set1_pd(dxScalar);
        const __m256d va = _mm256_load_pd(knot.a);
        const __m256d vb = _mm256_load_pd(knot.b);
        const __m256d vc = _mm256_load_pd(knot.c);
        const __m256d vd = _mm256_load_pd(knot.d);
        __m256d v = _mm256_add_pd(_mm256_mul_pd(va, dx), vb);
        v = _mm256_add_pd(_mm256_mul_pd(v, dx), vc);
        v = _mm256_add_pd(_mm256_mul_pd(v, dx), vd);
        const __m256d c3 = _mm256_set1_pd(3.0);
        const __m256d c2 = _mm256_set1_pd(2.0);
        __m256d dv = _mm256_add_pd(_mm256_mul_pd(_mm256_mul_pd(c3, va), dx), _mm256_mul_pd(c2, vb));
        dv = _mm256_add_pd(_mm256_mul_pd(dv, dx), vc);
        alignas(32) double vs[4], dvs[4];
        _mm256_store_pd(vs, v);
        _mm256_store_pd(dvs, dv);
        for (int i = 0; i < 3; ++i) y[i] = vs[i] > 0.0 ? D1{vs[i], dvs[i]} : D1{};
        c4d = {dvs[2], 6.0 * knot.a[2] * dxScalar + 2.0 * knot.b[2]};
#else
        for (int i = 0; i < 3; ++i) {
            const double v = ((knot.a[i] * dxScalar + knot.b[i]) * dxScalar + knot.c[i]) * dxScalar + knot.d[i];
            const double dv = (3.0 * knot.a[i] * dxScalar + 2.0 * knot.b[i]) * dxScalar + knot.c[i];
            y[i] = v > 0.0 ? D1{v, dv} : D1{};
            if (i == 2) c4d = {dv, 6.0 * knot.a[2] * dxScalar + 2.0 * knot.b[2]};
        }
#endif
    }

    static void eval4Screen300Val(std::size_t kIdx, double p, double y[3], double& c4dVal) noexcept {
        const auto& knot = screen300Knots_[kIdx];
        const double dxScalar = p - knot.x0;
#if defined(__AVX2__)
        const __m256d dx = _mm256_set1_pd(dxScalar);
        const __m256d dx2 = _mm256_mul_pd(dx, dx);
        const __m256d va = _mm256_load_pd(knot.a);
        const __m256d vb = _mm256_load_pd(knot.b);
        const __m256d vc = _mm256_load_pd(knot.c);
        const __m256d vd = _mm256_load_pd(knot.d);
        __m256d v = _mm256_fmadd_pd(_mm256_fmadd_pd(va, dx, vb), dx2, _mm256_fmadd_pd(vc, dx, vd));
        const __m256d zero = _mm256_setzero_pd();
        v = _mm256_and_pd(v, _mm256_cmp_pd(v, zero, _CMP_GT_OQ));
        alignas(32) double vs[4];
        _mm256_store_pd(vs, v);
        for (int i = 0; i < 3; ++i) y[i] = vs[i];
#else
        for (int i = 0; i < 3; ++i) {
            const double v = ((knot.a[i] * dxScalar + knot.b[i]) * dxScalar + knot.c[i]) * dxScalar + knot.d[i];
            y[i] = v > 0.0 ? v : 0.0;
        }
#endif
        c4dVal = (3.0 * knot.a[2] * dxScalar + 2.0 * knot.b[2]) * dxScalar + knot.c[2];
    }

    static D1 interiorSlope1D(double h0, double h1, D1 d0, D1 d1) noexcept {
        if (d0.v * d1.v <= 0.0) return {};
        const double w0 = 2.0 * h1 + h0, w1 = h1 + 2.0 * h0;
        return ((w0 + w1) * (d0 * d1)) / (w0 * d1 + w1 * d0);
    }

    static double interiorSlopeVal(double h0, double h1, double d0, double d1) noexcept {
        if (d0 * d1 <= 0.0) return 0.0;
        const double w0 = 2.0 * h1 + h0, w1 = h1 + 2.0 * h0;
        return ((w0 + w1) * d0 * d1) / (w0 * d1 + w1 * d0);
    }

    static D1 endSlope1D(double h0, double h1, D1 d0, D1 d1) noexcept {
        const D1 m = ((2.0 * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
        if (m.v * d0.v <= 0.0) return {};
        if (d0.v * d1.v < 0.0 && std::abs(m.v) > 3.0 * std::abs(d0.v)) return 3.0 * d0;
        return m;
    }

    static double endSlopeVal(double h0, double h1, double d0, double d1) noexcept {
        const double m = ((2.0 * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
        if (m * d0 <= 0.0) return 0.0;
        if (d0 * d1 < 0.0 && std::abs(m) > 3.0 * std::abs(d0)) return 3.0 * d0;
        return m;
    }

    static inline double tailPower(double u) noexcept {
        if (u <= 0.0) [[unlikely]] return 0.0;
        const uint64_t bits = std::bit_cast<uint64_t>(u);
        const int exp = int((bits >> 52) & 0x7FFu) - 1023;
        if (exp < -kTailMaxExp || exp > 0) [[unlikely]] {
            return std::exp(tungsol5881_detail::tailExponent * std::log(u));
        }
        const double m = std::bit_cast<double>((bits & 0x000FFFFFFFFFFFFFULL) | 0x3FF0000000000000ULL);
        const std::size_t idx = static_cast<std::size_t>((bits >> 46) & 63u);
        const double mid = 1.0 + (double(idx) + 0.5) / 64.0;
        const double t = (m - mid) * tailInvMid_[idx];
        constexpr double c1 = tungsol5881_detail::tailExponent;
        constexpr double c2 = c1 * (c1 - 1.0) * (1.0 / 2.0);
        constexpr double c3 = c2 * (c1 - 2.0) * (1.0 / 3.0);
        constexpr double c4 = c3 * (c1 - 3.0) * (1.0 / 4.0);
        constexpr double c5 = c4 * (c1 - 4.0) * (1.0 / 5.0);
        constexpr double c6 = c5 * (c1 - 5.0) * (1.0 / 6.0);
        const double t2 = t * t, t4 = t2 * t2;
        const double poly = ((1.0 + c1 * t) + t2 * (c2 + c3 * t)) + t4 * ((c4 + c5 * t) + t2 * c6);
        return tailPow2Neg_[static_cast<std::size_t>(-exp)] * tailMantPow_[idx] * poly;
    }

    static D2 hermiteBlend(double t, double x0, double x1, D1 y0, D1 s0, D1 y1, D1 s1) noexcept {
        const double h = x1 - x0;
        const double invH = 1.0 / h;
        const double u = (t - x0) * invH;
        const double u2 = u * u, u3 = u2 * u;
        const double c0 = 2.0 * u3 - 3.0 * u2 + 1.0;
        const double c1 = (u3 - 2.0 * u2 + u) * h;
        const double c2 = -2.0 * u3 + 3.0 * u2;
        const double c3 = (u3 - u2) * h;
        const D1 val = c0 * y0 + c1 * s0 + c2 * y1 + c3 * s1;
        if (val.v <= 0.0) return {};
        const double dc0 = (6.0 * u2 - 6.0 * u) * invH;
        const double dc1 = 3.0 * u2 - 4.0 * u + 1.0;
        const double dc2 = (-6.0 * u2 + 6.0 * u) * invH;
        const double dc3 = 3.0 * u2 - 2.0 * u;
        const double d_t = dc0 * y0.v + dc1 * s0.v + dc2 * y1.v + dc3 * s1.v;
        return {val.v, d_t, val.d};
    }

    static double hermiteBlendVal(double t, double x0, double x1, double y0, double s0, double y1, double s1) noexcept {
        const double h = x1 - x0;
        const double invH = 1.0 / h;
        const double u = (t - x0) * invH;
        const double u2 = u * u, u3 = u2 * u;
        const double val = (2.0 * u3 - 3.0 * u2 + 1.0) * y0 + ((u3 - 2.0 * u2 + u) * h) * s0 +
                           (-2.0 * u3 + 3.0 * u2) * y1 + ((u3 - u2) * h) * s1;
        return val > 0.0 ? val : 0.0;
    }

    static inline D2 hermiteTwoInterior1D(double t, double x0, double invH, double h,
                                          D1 yA, D1 yB,
                                          double w0a, double w1a, D1 d0, D1 d1,
                                          double w0b, double w1b, D1 d2,
                                          D1 cZero, D2& outRatio) noexcept {
        const bool okA = (d0.v * d1.v > 0.0);
        const bool okB = (d1.v * d2.v > 0.0);
        const D1 denA = okA ? (w0a * d1 + w1a * d0) : D1{1.0, 0.0};
        const D1 denB = okB ? (w0b * d2 + w1b * d1) : D1{1.0, 0.0};
        const double cSafe = (cZero.v > 1e-18) ? cZero.v : 1.0;
        const double ab = denA.v * denB.v;
        const double invAll = 1.0 / (ab * cSafe);
        D1 s0{}, s1{};
        if (okA) {
            const double invDenA = (denB.v * cSafe) * invAll;
            const D1 numA = (w0a + w1a) * (d0 * d1);
            const double q = numA.v * invDenA;
            s0 = {q, (numA.d - q * denA.d) * invDenA};
        }
        if (okB) {
            const double invDenB = (denA.v * cSafe) * invAll;
            const D1 numB = (w0b + w1b) * (d1 * d2);
            const double q = numB.v * invDenB;
            s1 = {q, (numB.d - q * denB.d) * invDenB};
        }
        const double u = (t - x0) * invH;
        const double u2 = u * u, u3 = u2 * u;
        const double c0 = 2.0 * u3 - 3.0 * u2 + 1.0;
        const double c1 = (u3 - 2.0 * u2 + u) * h;
        const double c2 = -2.0 * u3 + 3.0 * u2;
        const double c3 = (u3 - u2) * h;
        const D1 val = c0 * yA + c1 * s0 + c2 * yB + c3 * s1;
        if (val.v <= 0.0) {
            outRatio = {};
            return {};
        }
        const double dc0 = (6.0 * u2 - 6.0 * u) * invH;
        const double dc1 = 3.0 * u2 - 4.0 * u + 1.0;
        const double dc2 = (-6.0 * u2 + 6.0 * u) * invH;
        const double dc3 = 3.0 * u2 - 2.0 * u;
        const double d_t = dc0 * yA.v + dc1 * s0.v + dc2 * yB.v + dc3 * s1.v;
        if (cZero.v > 1e-18) {
            const double invC = ab * invAll;
            const double ratio = val.v * invC;
            outRatio = {ratio, d_t * invC, (val.d - ratio * cZero.d) * invC};
        } else {
            outRatio = {};
        }
        return {val.v, d_t, val.d};
    }

    static inline D2 family2D(double gn, double pn, double sharedTail, D1& outZero, bool& hasZero,
                              std::size_t& outKnotIdx, D2& outRatio, bool& usedDirectRatio) noexcept {
        using namespace tungsol5881_detail;
        hasZero = false;
        usedDirectRatio = false;
        if (gn <= cutoff) return {};
        const std::size_t kIdx = findCommonPlateKnot(pn);
        outKnotIdx = kIdx;
        if (gn < -25.0) {
            const auto& knot = plateKnots_[kIdx];
            const double dx = pn - knot.x0;
            const double v0 = ((knot.a[0] * dx + knot.b[0]) * dx + knot.c[0]) * dx + knot.d[0];
            if (v0 <= 0.0) return {};
            const double dv0 = (3.0 * knot.a[0] * dx + 2.0 * knot.b[0]) * dx + knot.c[0];
            const double tDg = tailExponent * sharedTail / (gn - cutoff);
            return {v0 * sharedTail, v0 * tDg, dv0 * sharedTail};
        }
        if (gn > 15.0) {
            D1 y[4];
            eval4Plate(kIdx, pn, 4, y); // y[0]=c4, y[1]=c5, y[2]=c6
            const D1 s6 = endSlope1D(5.0, 5.0, (y[2] - y[1]) / 5.0, (y[1] - y[0]) / 5.0);
            const D1 val = y[2] + s6 * (gn - 15.0);
            if (val.v <= 0.0) return {};
            return {val.v, s6.v, val.d};
        }
        if (gn < -20.0) {
            D1 y[4];
            eval4Plate(kIdx, pn, 0, y); // y[0..2] = c0..c2
            const D1 d0 = (y[1] - y[0]) / 5.0, d1 = (y[2] - y[1]) / 10.0;
            return hermiteBlend(gn, -25.0, -20.0, y[0], endSlope1D(5.0, 10.0, d0, d1), y[1], interiorSlope1D(5.0, 10.0, d0, d1));
        }
        usedDirectRatio = true;
        if (gn < -10.0) {
            D1 y[4];
            eval4Plate(kIdx, pn, 0, y); // y[0..3] = c0..c3
            outZero = y[3];
            hasZero = true;
            const D1 d0 = (y[1] - y[0]) / 5.0, d1 = (y[2] - y[1]) / 10.0, d2 = (y[3] - y[2]) / 10.0;
            return hermiteTwoInterior1D(gn, -20.0, 0.1, 10.0, y[1], y[2],
                                        25.0, 20.0, d0, d1, 30.0, 30.0, d2, y[3], outRatio);
        }
        if (gn < 0.0) {
            D1 y[4];
            eval4Plate(kIdx, pn, 1, y); // y[0..3] = c1..c4
            outZero = y[2];
            hasZero = true;
            const D1 d1 = (y[1] - y[0]) / 10.0, d2 = (y[2] - y[1]) / 10.0, d3 = (y[3] - y[2]) / 5.0;
            return hermiteTwoInterior1D(gn, -10.0, 0.1, 10.0, y[1], y[2],
                                        30.0, 30.0, d1, d2, 20.0, 25.0, d3, y[2], outRatio);
        }
        if (gn < 5.0) {
            D1 y[4];
            eval4Plate(kIdx, pn, 2, y); // y[0..3] = c2..c5
            outZero = y[1];
            hasZero = true;
            const D1 d2 = (y[1] - y[0]) / 10.0, d3 = (y[2] - y[1]) / 5.0, d4 = (y[3] - y[2]) / 5.0;
            return hermiteTwoInterior1D(gn, 0.0, 0.2, 5.0, y[1], y[2],
                                        20.0, 25.0, d2, d3, 15.0, 15.0, d4, y[1], outRatio);
        }
        if (gn < 10.0) {
            D1 y[4];
            eval4Plate(kIdx, pn, 3, y); // y[0..3] = c3..c6
            outZero = y[0];
            hasZero = true;
            const D1 d3 = (y[1] - y[0]) / 5.0, d4 = (y[2] - y[1]) / 5.0, d5 = (y[3] - y[2]) / 5.0;
            return hermiteTwoInterior1D(gn, 5.0, 0.2, 5.0, y[1], y[2],
                                        15.0, 15.0, d3, d4, 15.0, 15.0, d5, y[0], outRatio);
        }
        usedDirectRatio = false;
        D1 y[4];
        eval4Plate(kIdx, pn, 4, y); // y[0..2] = c4..c6
        const D1 d4 = (y[1] - y[0]) / 5.0, d5 = (y[2] - y[1]) / 5.0;
        return hermiteBlend(gn, 10.0, 15.0, y[1], interiorSlope1D(5.0, 5.0, d4, d5), y[2], endSlope1D(5.0, 5.0, d5, d4));
    }

    static inline double hermiteTwoInteriorVal(double t, double x0, double invH, double h,
                                               double yA, double yB,
                                               double w0a, double w1a, double d0, double d1,
                                               double w0b, double w1b, double d2,
                                               double cZero, double& outRatio) noexcept {
        const bool okA = (d0 * d1 > 0.0);
        const bool okB = (d1 * d2 > 0.0);
        const double denA = okA ? (w0a * d1 + w1a * d0) : 1.0;
        const double denB = okB ? (w0b * d2 + w1b * d1) : 1.0;
        const double cSafe = (cZero > 1e-18) ? cZero : 1.0;
        const double ab = denA * denB;
        const double invAll = 1.0 / (ab * cSafe);
        const double s0 = okA ? ((w0a + w1a) * d0 * d1 * (denB * cSafe) * invAll) : 0.0;
        const double s1 = okB ? ((w0b + w1b) * d1 * d2 * (denA * cSafe) * invAll) : 0.0;
        const double u = (t - x0) * invH;
        const double u2 = u * u, u3 = u2 * u;
        const double fVal = (2.0 * u3 - 3.0 * u2 + 1.0) * yA + ((u3 - 2.0 * u2 + u) * h) * s0 +
                            (-2.0 * u3 + 3.0 * u2) * yB + ((u3 - u2) * h) * s1;
        outRatio = (fVal > 0.0 && cZero > 1e-18) ? (fVal * (ab * invAll)) : 0.0;
        return fVal > 0.0 ? fVal : 0.0;
    }

    static inline double familyValAndRatio(double gn, double pn, double sharedTail,
                                           double& outZero, bool& hasZero, std::size_t& outKnotIdx,
                                           double& outRatio, bool& usedDirectRatio) noexcept {
        using namespace tungsol5881_detail;
        hasZero = false;
        usedDirectRatio = false;
        if (gn <= cutoff) return 0.0;
        const std::size_t kIdx = findCommonPlateKnot(pn);
        outKnotIdx = kIdx;
        if (gn < -25.0) {
            const auto& knot = plateKnots_[kIdx];
            const double dx = pn - knot.x0;
            const double v0 = ((knot.a[0] * dx + knot.b[0]) * dx + knot.c[0]) * dx + knot.d[0];
            return v0 > 0.0 ? (v0 * sharedTail) : 0.0;
        }
        if (gn > 15.0) {
            double y[4];
            eval4PlateValues(kIdx, pn, 4, y);
            const double s6 = endSlopeVal(5.0, 5.0, (y[2] - y[1]) * 0.2, (y[1] - y[0]) * 0.2);
            const double val = y[2] + s6 * (gn - 15.0);
            return val > 0.0 ? val : 0.0;
        }
        if (gn < -20.0) {
            double y[4];
            eval4PlateValues(kIdx, pn, 0, y);
            const double d0 = (y[1] - y[0]) * 0.2, d1 = (y[2] - y[1]) * 0.1;
            return hermiteBlendVal(gn, -25.0, -20.0, y[0], endSlopeVal(5.0, 10.0, d0, d1), y[1], interiorSlopeVal(5.0, 10.0, d0, d1));
        }
        usedDirectRatio = true;
        if (gn < -10.0) {
            double y[4];
            eval4PlateValues(kIdx, pn, 0, y); // y[0..3] = c0..c3
            outZero = y[3];
            hasZero = true;
            const double d0 = (y[1] - y[0]) * 0.2, d1 = (y[2] - y[1]) * 0.1, d2 = (y[3] - y[2]) * 0.1;
            return hermiteTwoInteriorVal(gn, -20.0, 0.1, 10.0, y[1], y[2],
                                         25.0, 20.0, d0, d1, 30.0, 30.0, d2, y[3], outRatio);
        }
        if (gn < 0.0) {
            double y[4];
            eval4PlateValues(kIdx, pn, 1, y); // y[0..3] = c1..c4
            outZero = y[2];
            hasZero = true;
            const double d1 = (y[1] - y[0]) * 0.1, d2 = (y[2] - y[1]) * 0.1, d3 = (y[3] - y[2]) * 0.2;
            return hermiteTwoInteriorVal(gn, -10.0, 0.1, 10.0, y[1], y[2],
                                         30.0, 30.0, d1, d2, 20.0, 25.0, d3, y[2], outRatio);
        }
        if (gn < 5.0) {
            double y[4];
            eval4PlateValues(kIdx, pn, 2, y); // y[0..3] = c2..c5
            outZero = y[1];
            hasZero = true;
            const double d2 = (y[1] - y[0]) * 0.1, d3 = (y[2] - y[1]) * 0.2, d4 = (y[3] - y[2]) * 0.2;
            return hermiteTwoInteriorVal(gn, 0.0, 0.2, 5.0, y[1], y[2],
                                         20.0, 25.0, d2, d3, 15.0, 15.0, d4, y[1], outRatio);
        }
        if (gn < 10.0) {
            double y[4];
            eval4PlateValues(kIdx, pn, 3, y); // y[0..3] = c3..c6
            outZero = y[0];
            hasZero = true;
            const double d3 = (y[1] - y[0]) * 0.2, d4 = (y[2] - y[1]) * 0.2, d5 = (y[3] - y[2]) * 0.2;
            return hermiteTwoInteriorVal(gn, 5.0, 0.2, 5.0, y[1], y[2],
                                         15.0, 15.0, d3, d4, 15.0, 15.0, d5, y[0], outRatio);
        }
        usedDirectRatio = false;
        double y[4];
        eval4PlateValues(kIdx, pn, 4, y);
        const double d4 = (y[1] - y[0]) * 0.2, d5 = (y[2] - y[1]) * 0.2;
        return hermiteBlendVal(gn, 10.0, 15.0, y[1], interiorSlopeVal(5.0, 5.0, d4, d5), y[2], endSlopeVal(5.0, 5.0, d5, d4));
    }

    static D1 sc1D(int idx, double p) noexcept {
        const auto f = tungsol5881_detail::screenCurves[idx];
        return curve1D(f, findCurveKnot(f, screenBins_[idx], p), p);
    }

    static double scVal(int idx, double p) noexcept {
        const auto f = tungsol5881_detail::screenCurves[idx];
        return curveVal(f, findCurveKnot(f, screenBins_[idx], p), p);
    }

    static inline D2 zeroGrid2D(double s, double p, double rSqrt, double invVs) noexcept {
        using namespace tungsol5881_detail;
        if (s > 300.0) {
            const double ratio = s * (1.0 / 300.0);
            const double s3Sqrt = rSqrt * sqrt250Over300_;
            const double r15 = ratio * s3Sqrt;
            const double dr15_ds = 1.5 * s3Sqrt * (1.0 / 300.0);
            const D1 c4 = sc1D(4, p * (300.0 * invVs));
            double outV = c4.v * r15;
            double outDs = (-c4.d * p * (300.0 * invVs) * invVs) * r15 + c4.v * dr15_ds;
            double outDp = c4.d * s3Sqrt;
            if (s < 400.0) {
                D1 y[3];
                D1 c4d;
                eval4Screen300(findScreen300Knot(p), p, y, c4d);
                const D1 wanted = endSlope1D(50.0, 100.0, (y[2] - y[1]) * (1.0 / 50.0), (y[1] - y[0]) * 0.01);
                const D1 pVar{p, 1.0};
                const D1 homogeneous = (1.5 * y[2] - pVar * c4d) * (1.0 / 300.0);
                const D1 diff = wanted - homogeneous;
                const double fade = 1.0 - (s - 300.0) * 0.01;
                const double fade2 = fade * fade;
                const double fade3 = fade2 * fade;
                const double w = (s - 300.0) * fade3;
                const double dwDs = fade3 - 0.03 * (s - 300.0) * fade2;
                outV += w * diff.v;
                outDs += dwDs * diff.v;
                outDp += w * diff.d;
            }
            return outV > 0.0 ? D2{outV, outDs, outDp} : D2{};
        }
        if (s < 50.0) {
            const double ratio = s / 50.0;
            const double rSqrt = std::sqrt(ratio);
            const double r15 = ratio * rSqrt;
            const double dr15_ds = 1.5 * rSqrt / 50.0;
            const D1 c0 = sc1D(0, p / ratio);
            const D1 y0 = sc1D(0, p), y1 = sc1D(1, p), y2 = sc1D(2, p);
            const D1 wanted = endSlope1D(50.0, 50.0, (y1 - y0) / 50.0, (y2 - y1) / 50.0);
            const D1 c0d = curveDeriv1D(screenCurves[0], findCurveKnot(screenCurves[0], screenBins_[0], p), p);
            const D1 pVar{p, 1.0};
            const D1 homogeneous = (1.5 * y0 - pVar * c0d) / 50.0;
            const D1 diff = wanted - homogeneous;
            const double r2 = ratio * ratio, r3 = r2 * ratio;
            const double w = (s - 50.0) * r3;
            const double dwDs = r3 + (s - 50.0) * (3.0 * r2 / 50.0);
            const double outV = c0.v * r15 + w * diff.v;
            const double outDs = (-c0.d * p / (ratio * s)) * r15 + c0.v * dr15_ds + dwDs * diff.v;
            const double outDp = c0.d * rSqrt + w * diff.d;
            return outV > 0.0 ? D2{outV, outDs, outDp} : D2{};
        }

        double s0 = 0.0, s1 = 0.0;
        D1 yk{}, sk{}, yk1{}, sk1{}, lo{}, hi{};
        if (s < 100.0) {
            s0 = 50.0; s1 = 100.0;
            const D1 y0 = sc1D(0, p), y1 = sc1D(1, p), y2 = sc1D(2, p);
            const D1 d0 = (y1 - y0) / 50.0, d1 = (y2 - y1) / 50.0;
            yk = y0; sk = endSlope1D(50.0, 50.0, d0, d1); yk1 = y1; sk1 = interiorSlope1D(50.0, 50.0, d0, d1);
            lo = y0; hi = y1;
        } else if (s < 150.0) {
            s0 = 100.0; s1 = 150.0;
            const D1 y0 = sc1D(0, p), y1 = sc1D(1, p), y2 = sc1D(2, p), y3 = sc1D(3, p);
            const D1 d0 = (y1 - y0) / 50.0, d1 = (y2 - y1) / 50.0, d2 = (y3 - y2) / 100.0;
            yk = y1; sk = interiorSlope1D(50.0, 50.0, d0, d1); yk1 = y2; sk1 = interiorSlope1D(50.0, 100.0, d1, d2);
            lo = y1; hi = y2;
        } else if (s < 250.0) {
            s0 = 150.0; s1 = 250.0;
            const D1 y1 = sc1D(1, p), y2 = sc1D(2, p), y3 = sc1D(3, p), y4 = sc1D(4, p);
            const D1 d1 = (y2 - y1) / 50.0, d2 = (y3 - y2) / 100.0, d3 = (y4 - y3) / 50.0;
            yk = y2; sk = interiorSlope1D(50.0, 100.0, d1, d2); yk1 = y3; sk1 = interiorSlope1D(100.0, 50.0, d2, d3);
            lo = y2; hi = y3;
        } else {
            s0 = 250.0; s1 = 300.0;
            const D1 y2 = sc1D(2, p), y3 = sc1D(3, p), y4 = sc1D(4, p);
            const D1 d2 = (y3 - y2) / 100.0, d3 = (y4 - y3) / 50.0;
            yk = y3; sk = interiorSlope1D(100.0, 50.0, d2, d3); yk1 = y4; sk1 = endSlope1D(50.0, 100.0, d3, d2);
            lo = y3; hi = y4;
        }

        const D2 base = hermiteBlend(s, s0, s1, yk, sk, yk1, sk1);
        if (lo.v <= 0.0 || hi.v <= lo.v) return base;

        const double h = s1 - s0;
        const double invH = 1.0 / h;
        const double u = (s - s0) * invH;
        const double eased = u * u * (3.0 - 2.0 * u);
        const double deasedDs = 6.0 * u * (1.0 - u) * invH;
        const double q = (s0 + h * eased) / s0;
        const double dqDs = (h * deasedDs) / s0;
        const double qSqrt = std::sqrt(q);
        const double q15 = q * qSqrt;
        const double dq15Ds = 1.5 * qSqrt * dqDs;
        const D2 raw{lo.v * q15, lo.v * dq15Ds, lo.d * q15};
        const double endRatio = s1 / s0;
        const double endFactor = endRatio * std::sqrt(endRatio);
        const D2 end{lo.v * endFactor, 0.0, lo.d * endFactor};

        auto cap = [&](D2 x) noexcept -> D2 {
            const double dv = x.v - hi.v;
            const double dgx = x.gx;
            const double dgy = x.gy - hi.d;
            const double rad = std::sqrt(dv * dv + 1.0);
            const double invRad = 1.0 / rad;
            return {
                0.5 * (x.v + hi.v - rad),
                0.5 * (x.gx - (dv * dgx) * invRad),
                0.5 * (x.gy + hi.d - (dv * dgy) * invRad)
            };
        };

        const D2 a = cap({lo.v, 0.0, lo.d});
        const D2 b = cap(end);
        if (b.v - a.v <= 1e-12) return base;
        const D2 capRaw = cap(raw);
        const D2 collection = D2{lo.v, 0.0, lo.d} + (D2{hi.v, 0.0, hi.d} - D2{lo.v, 0.0, lo.d}) * (capRaw - a) / (b - a);
        const double oneMinusU = 1.0 - u;
        const double weightV = 16.0 * u * u * oneMinusU * oneMinusU;
        const double weightDs = 32.0 * u * oneMinusU * (1.0 - 2.0 * u) * invH;
        const D2 out = base + D2{weightV, weightDs, 0.0} * (collection - base);
        return out.v > 0.0 ? out : D2{};
    }

    static inline double zeroGridVal(double s, double p, double rSqrt, double invVs) noexcept {
        using namespace tungsol5881_detail;
        if (s > 300.0) {
            const double ratio = s * (1.0 / 300.0);
            const double r15 = ratio * (rSqrt * sqrt250Over300_);
            double outV = scVal(4, p * (300.0 * invVs)) * r15;
            if (s < 400.0) {
                double y[3];
                double c4d = 0.0;
                eval4Screen300Val(findScreen300Knot(p), p, y, c4d);
                const double wanted = endSlopeVal(50.0, 100.0, (y[2] - y[1]) * (1.0 / 50.0), (y[1] - y[0]) * 0.01);
                const double homogeneous = (1.5 * y[2] - p * c4d) * (1.0 / 300.0);
                const double fade = 1.0 - (s - 300.0) * 0.01;
                outV += (s - 300.0) * (wanted - homogeneous) * fade * fade * fade;
            }
            return outV > 0.0 ? outV : 0.0;
        }
        if (s < 50.0) {
            const double ratio = s / 50.0;
            const double r15 = ratio * std::sqrt(ratio);
            const double c0 = scVal(0, p / ratio);
            const double y0 = scVal(0, p), y1 = scVal(1, p), y2 = scVal(2, p);
            const double wanted = endSlopeVal(50.0, 50.0, (y1 - y0) / 50.0, (y2 - y1) / 50.0);
            const double c0d = curveDeriv1D(screenCurves[0], findCurveKnot(screenCurves[0], screenBins_[0], p), p).v;
            const double homogeneous = (1.5 * y0 - p * c0d) / 50.0;
            const double outV = c0 * r15 + (s - 50.0) * (wanted - homogeneous) * ratio * ratio * ratio;
            return outV > 0.0 ? outV : 0.0;
        }

        double s0 = 0.0, s1 = 0.0, yk = 0.0, sk = 0.0, yk1 = 0.0, sk1 = 0.0, lo = 0.0, hi = 0.0;
        if (s < 100.0) {
            s0 = 50.0; s1 = 100.0;
            const double y0 = scVal(0, p), y1 = scVal(1, p), y2 = scVal(2, p);
            const double d0 = (y1 - y0) / 50.0, d1 = (y2 - y1) / 50.0;
            yk = y0; sk = endSlopeVal(50.0, 50.0, d0, d1); yk1 = y1; sk1 = interiorSlopeVal(50.0, 50.0, d0, d1);
            lo = y0; hi = y1;
        } else if (s < 150.0) {
            s0 = 100.0; s1 = 150.0;
            const double y0 = scVal(0, p), y1 = scVal(1, p), y2 = scVal(2, p), y3 = scVal(3, p);
            const double d0 = (y1 - y0) / 50.0, d1 = (y2 - y1) / 50.0, d2 = (y3 - y2) / 100.0;
            yk = y1; sk = interiorSlopeVal(50.0, 50.0, d0, d1); yk1 = y2; sk1 = interiorSlopeVal(50.0, 100.0, d1, d2);
            lo = y1; hi = y2;
        } else if (s < 250.0) {
            s0 = 150.0; s1 = 250.0;
            const double y1 = scVal(1, p), y2 = scVal(2, p), y3 = scVal(3, p), y4 = scVal(4, p);
            const double d1 = (y2 - y1) / 50.0, d2 = (y3 - y2) / 100.0, d3 = (y4 - y3) / 50.0;
            yk = y2; sk = interiorSlopeVal(50.0, 100.0, d1, d2); yk1 = y3; sk1 = interiorSlopeVal(100.0, 50.0, d2, d3);
            lo = y2; hi = y3;
        } else {
            s0 = 250.0; s1 = 300.0;
            const double y2 = scVal(2, p), y3 = scVal(3, p), y4 = scVal(4, p);
            const double d2 = (y3 - y2) / 100.0, d3 = (y4 - y3) / 50.0;
            yk = y3; sk = interiorSlopeVal(100.0, 50.0, d2, d3); yk1 = y4; sk1 = endSlopeVal(50.0, 100.0, d3, d2);
            lo = y3; hi = y4;
        }

        const double base = hermiteBlendVal(s, s0, s1, yk, sk, yk1, sk1);
        if (lo <= 0.0 || hi <= lo) return base;

        const double h = s1 - s0;
        const double invH = 1.0 / h;
        const double u = (s - s0) * invH;
        const double eased = u * u * (3.0 - 2.0 * u);
        const double q = (s0 + h * eased) / s0;
        const double raw = lo * q * std::sqrt(q);
        const double endRatio = s1 / s0;
        const double end = lo * endRatio * std::sqrt(endRatio);
        auto capVal = [&](double x) noexcept -> double {
            const double dv = x - hi;
            return 0.5 * (x + hi - std::sqrt(dv * dv + 1.0));
        };
        const double a = capVal(lo), b = capVal(end);
        if (b - a <= 1e-12) return base;
        const double collection = lo + (hi - lo) * (capVal(raw) - a) / (b - a);
        const double weight = 16.0 * u * u * (1.0 - u) * (1.0 - u);
        const double out = base + weight * (collection - base);
        return out > 0.0 ? out : 0.0;
    }

    static inline double fastExpNeg(double x) noexcept {
        if (!(x <= 0.0 && x >= -708.0)) [[unlikely]] return std::exp(x);
        constexpr double kInvLn2 = 1.44269504088896340736;
        constexpr double kLn2Hi = 6.93147180369123816490e-01;
        constexpr double kLn2Lo = 1.90821492927058770002e-10;
        const int k = static_cast<int>(x * kInvLn2 - 0.5);
        const double kd = static_cast<double>(k);
        const double r = (x - kd * kLn2Hi) - kd * kLn2Lo;
        const double r2 = r * r, r4 = r2 * r2, r8 = r4 * r4;
        const double p01 = 1.0 + r;
        const double p23 = 5.0e-1 + 1.66666666666666657e-01 * r;
        const double p45 = 4.16666666666666644e-02 + 8.33333333333333322e-03 * r;
        const double p67 = 1.38888888888888894e-03 + 1.98412698412698413e-04 * r;
        const double p89 = 2.48015873015873016e-05 + 2.75573192239858925e-06 * r;
        const double p1011 = 2.75573192239858883e-07 + 2.50521083854417202e-08 * r;
        const double p1213 = 2.08767569878681002e-09 + 1.60590438368216133e-10 * r;
        const double q0 = p01 + r2 * p23;
        const double q1 = p45 + r2 * p67;
        const double q2 = p89 + r2 * p1011;
        const double poly = (q0 + r4 * q1) + r8 * (q2 + r4 * p1213);
        const double scale = std::bit_cast<double>(static_cast<uint64_t>(k + 1023) << 52);
        return scale * poly;
    }

    static inline D1 screenBase1D(double p) noexcept {
        using namespace tungsol5881_detail;
        const auto& last = screenTrace.data[screenTrace.size - 1];
        if (p > last.x) [[unlikely]] {
            const double slope = last.c / last.d;
            const double f = last.d * fastExpNeg(slope * (p - last.x));
            return {f, f * slope};
        }
        return curve1D(screenTrace, findCurveKnot(screenTrace, traceBins_, p), p);
    }

    static inline double screenBaseVal(double p) noexcept {
        using namespace tungsol5881_detail;
        const auto& last = screenTrace.data[screenTrace.size - 1];
        if (p > last.x) [[unlikely]] {
            return last.d * fastExpNeg((last.c / last.d) * (p - last.x));
        }
        return curveVal(screenTrace, findCurveKnot(screenTrace, traceBins_, p), p);
    }

    static inline D1 screenFactor1D(double gn, double sharedTail) noexcept {
        using namespace tungsol5881_detail;
        if (gn <= cutoff) return {};
        if (gn < factorFirstGrid) {
            const double dm = gn - cutoff;
            const double tv = (sharedTail >= 0.0)
                ? (sharedTail * tailToScreenScale_)
                : (factorFirstCurrent * tailPower(dm / (factorFirstGrid - cutoff)));
            return {tv, tailExponent * tv / dm};
        }
        if (gn >= 0.0) return {1.0, 0.0};
        return curve1D(screenFactor, findFactorKnot(gn), gn);
    }

    static inline double screenFactorVal(double gn, double sharedTail) noexcept {
        using namespace tungsol5881_detail;
        if (gn <= cutoff) return 0.0;
        if (gn < factorFirstGrid) {
            return (sharedTail >= 0.0)
                ? (sharedTail * tailToScreenScale_)
                : (factorFirstCurrent * tailPower((gn - cutoff) / (factorFirstGrid - cutoff)));
        }
        if (gn >= 0.0) return 1.0;
        return curveVal(screenFactor, findFactorKnot(gn), gn);
    }
};

} // namespace dsp::wdf
