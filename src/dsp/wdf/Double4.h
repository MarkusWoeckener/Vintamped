#pragma once
#include <bit>
#include <cmath>
#include <cstdint>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::wdf {

/// exp(x) for |x| < 700, relative error below 1e-15, inlined: x = n ln 2 + r, |r| <= ln 2 / 2,
/// and the Taylor series to r^13 (remainder 5e-18).
[[nodiscard]] inline double expInline(double x) noexcept {
    constexpr double kRound = 6755399441055744.0; // 1.5 * 2^52: the sum rounds to an integer
    const double shifted = x * 1.4426950408889634074 + kRound;
    const double n = shifted - kRound;
    // ln 2 in two parts; the first has trailing zeros, so n * part is exact.
    const double r = (x - n * 6.93145751953125e-1) - n * 1.42860682030941723212e-6;
    const double r2 = r * r, r4 = r2 * r2, r8 = r4 * r4;
    const double high = ((1.0 / 24 + 1.0 / 120 * r) + (1.0 / 720 + 1.0 / 5040 * r) * r2) * r4 +
                        (((1.0 / 40320 + 1.0 / 362880 * r) + (1.0 / 3628800 + 1.0 / 39916800 * r) * r2) +
                         (1.0 / 479001600 + 1.0 / 6227020800.0 * r) * r4) * r8;
    const double p = (1.0 + r) + ((0.5 + 1.0 / 6 * r) * r2 + high);
    const std::uint64_t e = (std::bit_cast<std::uint64_t>(shifted) + 1023u) << 52;
    return p * std::bit_cast<double>(e);
}

/// Four doubles: one AVX2 register, or plain arrays without AVX2.
#if defined(__AVX2__)
struct Double4 {
    __m256d v;

    static Double4 load(const double* p) noexcept { return {_mm256_load_pd(p)}; }   // 32-byte aligned
    static Double4 all(double x) noexcept { return {_mm256_set1_pd(x)}; }
    void store(double* p) const noexcept { _mm256_store_pd(p, v); }

    friend Double4 operator+(Double4 a, Double4 b) noexcept { return {_mm256_add_pd(a.v, b.v)}; }
    friend Double4 operator-(Double4 a, Double4 b) noexcept { return {_mm256_sub_pd(a.v, b.v)}; }
    friend Double4 operator*(Double4 a, Double4 b) noexcept { return {_mm256_mul_pd(a.v, b.v)}; }
    friend Double4 min(Double4 a, Double4 b) noexcept { return {_mm256_min_pd(a.v, b.v)}; }
    friend Double4 max(Double4 a, Double4 b) noexcept { return {_mm256_max_pd(a.v, b.v)}; }
    friend Double4 abs(Double4 a) noexcept { return {_mm256_andnot_pd(_mm256_set1_pd(-0.0), a.v)}; }
    /// a where x > limit, else 0.
    friend Double4 whereGreater(Double4 x, Double4 limit, Double4 a) noexcept {
        return {_mm256_and_pd(_mm256_cmp_pd(x.v, limit.v, _CMP_GT_OQ), a.v)};
    }
    /// Bit l set where lane l of a is greater than b.
    friend int greaterMask(Double4 a, Double4 b) noexcept { return _mm256_movemask_pd(_mm256_cmp_pd(a.v, b.v, _CMP_GT_OQ)); }

    /// exp(x) for |x| < 700, relative error below 1e-15: x = n ln 2 + r, |r| <= ln 2 / 2, and
    /// the Taylor series to r^13 (remainder 5e-18).
    friend Double4 exp(Double4 x) noexcept {
        const __m256d n = _mm256_round_pd(_mm256_mul_pd(x.v, _mm256_set1_pd(1.4426950408889634074)),
                                          _MM_FROUND_TO_NEAREST_INT | _MM_FROUND_NO_EXC);
        // ln 2 in two parts; the first has trailing zeros, so n * part is exact.
        const Double4 r{_mm256_sub_pd(_mm256_sub_pd(x.v, _mm256_mul_pd(n, _mm256_set1_pd(6.93145751953125e-1))),
                                      _mm256_mul_pd(n, _mm256_set1_pd(1.42860682030941723212e-6)))};
        auto c = [](double k) { return all(k); };
        // Estrin scheme: short dependency chains.
        const Double4 r2 = r * r, r4 = r2 * r2, r8 = r4 * r4;
        const Double4 p01 = c(1.0) + r, p23 = c(1.0 / 2) + c(1.0 / 6) * r;
        const Double4 p45 = c(1.0 / 24) + c(1.0 / 120) * r, p67 = c(1.0 / 720) + c(1.0 / 5040) * r;
        const Double4 p89 = c(1.0 / 40320) + c(1.0 / 362880) * r, pab = c(1.0 / 3628800) + c(1.0 / 39916800) * r;
        const Double4 pcd = c(1.0 / 479001600) + c(1.0 / 6227020800.0) * r;
        const Double4 high = (p45 + p67 * r2) * r4 + ((p89 + pab * r2) + pcd * r4) * r8;
        const Double4 p = p01 + (p23 * r2 + high);
        const __m256i e = _mm256_slli_epi64(_mm256_add_epi64(_mm256_cvtepi32_epi64(_mm256_cvtpd_epi32(n)), _mm256_set1_epi64x(1023)), 52);
        return {_mm256_mul_pd(p.v, _mm256_castsi256_pd(e))};
    }
};
#else
struct Double4 {
    double v[4];

    template <class F> static Double4 make(F f) noexcept { return {{f(0), f(1), f(2), f(3)}}; }
    static Double4 load(const double* p) noexcept { return make([&](int l) { return p[l]; }); }
    static Double4 all(double x) noexcept { return {{x, x, x, x}}; }
    void store(double* p) const noexcept { for (int l = 0; l < 4; ++l) p[l] = v[l]; }

    friend Double4 operator+(Double4 a, Double4 b) noexcept { return make([&](int l) { return a.v[l] + b.v[l]; }); }
    friend Double4 operator-(Double4 a, Double4 b) noexcept { return make([&](int l) { return a.v[l] - b.v[l]; }); }
    friend Double4 operator*(Double4 a, Double4 b) noexcept { return make([&](int l) { return a.v[l] * b.v[l]; }); }
    friend Double4 min(Double4 a, Double4 b) noexcept { return make([&](int l) { return a.v[l] < b.v[l] ? a.v[l] : b.v[l]; }); }
    friend Double4 max(Double4 a, Double4 b) noexcept { return make([&](int l) { return a.v[l] > b.v[l] ? a.v[l] : b.v[l]; }); }
    friend Double4 abs(Double4 a) noexcept { return make([&](int l) { return std::abs(a.v[l]); }); }
    friend Double4 whereGreater(Double4 x, Double4 limit, Double4 a) noexcept { return make([&](int l) { return x.v[l] > limit.v[l] ? a.v[l] : 0.0; }); }
    friend int greaterMask(Double4 a, Double4 b) noexcept { int m = 0; for (int l = 0; l < 4; ++l) m |= (a.v[l] > b.v[l] ? 1 : 0) << l; return m; }
    friend Double4 exp(Double4 x) noexcept { return make([&](int l) { return std::exp(x.v[l]); }); }
};
#endif

} // namespace dsp::wdf
