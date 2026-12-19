#pragma once
#include <algorithm>
#include <cmath>
#include <type_traits>
#include <utility>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::circuits {

/**
 * Linear part of the joint Newton solve of the Blackface 1x10 and 2x12 networks: P port
 * currents x[p] = f_p(controls) plus, as unknown P, the anode-to-anode primary voltage.
 * Every port depends on one or two controlling voltages, dc = K dx[0..P-1] + kfb tA dx[P].
 *
 * Grid ports that do not conduct (f = 0, slope 0) have the row dx = F and are folded into
 * the right-hand side. The LU factors of the remaining rows are kept across iterations and
 * samples (chord Newton) until the active set changes or the caller invalidates them.
 *
 * Matrices are stored by columns in whole AVX2 lane groups, entries outside the triangles
 * as zeros: all loads and stores are aligned, so a vector just written can be read back
 * without a store-forwarding stall.
 */
namespace chord_detail {
#if defined(__AVX2__)
/// One AVX2 register of the matrix precision.
template <class Real> struct Lanes;
template <> struct Lanes<double> {
    static constexpr int kCount = 4;
    using V = __m256d; using Mask = long long;
    static V load(const double* p) noexcept { return _mm256_load_pd(p); }
    static void store(double* p, V v) noexcept { _mm256_store_pd(p, v); }
    static V set(double v) noexcept { return _mm256_set1_pd(v); }
    static V mul(V a, V b) noexcept { return _mm256_mul_pd(a, b); }
    static V fma(V a, V b, V c) noexcept { return _mm256_fmadd_pd(a, b, c); }
    static V mask(const Mask* p) noexcept { return _mm256_castsi256_pd(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p))); }
    static V andNot(V m, V v) noexcept { return _mm256_andnot_pd(m, v); }
    static V both(V m, V v) noexcept { return _mm256_and_pd(m, v); }
};
template <> struct Lanes<float> {
    static constexpr int kCount = 8;
    using V = __m256; using Mask = int;
    static V load(const float* p) noexcept { return _mm256_load_ps(p); }
    static void store(float* p, V v) noexcept { _mm256_store_ps(p, v); }
    static V set(float v) noexcept { return _mm256_set1_ps(v); }
    static V mul(V a, V b) noexcept { return _mm256_mul_ps(a, b); }
    static V fma(V a, V b, V c) noexcept { return _mm256_fmadd_ps(a, b, c); }
    static V mask(const Mask* p) noexcept { return _mm256_castsi256_ps(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(p))); }
    static V andNot(V m, V v) noexcept { return _mm256_andnot_ps(m, v); }
    static V both(V m, V v) noexcept { return _mm256_and_ps(m, v); }
};
#else
template <class Real> struct Lanes { static constexpr int kCount = 4; };
#endif
} // namespace chord_detail

/// Real is the precision of the matrix and its factors only: residual and step stay double, so
/// float changes the path of the iteration, not the solution it converges to.
template <int P, class Real = double>
class ChordNewtonMatrix {
    using L = chord_detail::Lanes<Real>;
    static constexpr int M = P + 1, G = L::kCount, W = (M + G - 1) / G * G, NR = W / G;

public:
    /// Row of the primary voltage: dF = diagonal dx[P] + gA dc[ctrlA] - gB dc[ctrlB].
    struct PrimaryRow { double gA = 0, gB = 0, diagonal = 0; };

    /// Network gains, after every rebuild of the network. ctrl[p] = controls of port p (second -1 if none).
    template <int Q>
    void setGains(const double (&K)[Q][P], const double (&kfb)[Q], const int (&ctrl)[P][2], int ctrlA, int ctrlB) noexcept {
        for (int p = 0; p < P; ++p) {
            const int q0 = ctrl[p][0], q1 = ctrl[p][1] >= 0 ? ctrl[p][1] : q0;
            for (int k = 0; k < P; ++k) { k0_[k][p] = Real(K[q0][k]); k1_[k][p] = Real(K[q1][k]); }
            k0_[P][p] = Real(kfb[q0]); k1_[P][p] = Real(kfb[q1]);
        }
        for (int k = 0; k < P; ++k) { kA_[k] = K[ctrlA][k]; kB_[k] = K[ctrlB][k]; }
        kA_[P] = kfb[ctrlA]; kB_[P] = kfb[ctrlB];
        valid_ = false;
    }

    void invalidate() noexcept { valid_ = false; }

    /// Newton step dx for the residual F (ports, primary). f and d are the port currents and
    /// their slopes (d[p][1] = 0 for one-control ports). False if the matrix is singular.
    bool solve(const double (&F)[M], const double (&f)[P], const double (&d)[P][2], const bool (&alwaysActive)[P],
               const PrimaryRow& primary, double tA, double (&dx)[M]) noexcept {
#if defined(__AVX2__)
        if constexpr (sizeof(Real) == sizeof(float))
            return solveLanes(F, f, d, alwaysActive, primary, tA, dx);
#endif
        unsigned active = 1u << P, folded = 0;
        for (int p = 0; p < P; ++p) {
            dx[p] = F[p];
            active |= static_cast<unsigned>(alwaysActive[p] | (d[p][0] != 0.0) | (f[p] != 0.0)) << p;
        }
        for (int p = 0; p < P; ++p) if ((active >> p & 1u) == 0 && F[p] != 0.0) folded |= 1u << p;

        alignas(32) Real d0[W] = {}, d1[W] = {}, row[W] = {};
        for (int p = 0; p < P; ++p) { d0[p] = Real(d[p][0]); d1[p] = Real(d[p][1]); row[p] = Real(F[p]); }
        double rowP = F[P];
        if (folded != 0) {
            alignas(32) Real t0[W] = {}, t1[W] = {};
            for (int k = 0; k < P; ++k) {
                if ((folded >> k & 1u) == 0) continue;
                axpy(t0, k0_[k], Real(F[k]), 0, W);
                axpy(t1, k1_[k], Real(F[k]), 0, W);
                rowP -= (primary.gA * kA_[k] - primary.gB * kB_[k]) * F[k];
            }
            for (int p = 0; p < P; ++p) row[p] += d0[p] * t0[p] + d1[p] * t1[p];
        }
        row[P] = Real(rowP);

        if (!valid_ || active_ != active) {
            valid_ = false;
            int* idx = idx_;
            int m = 0;
            for (int p = 0; p < M; ++p) if (active >> p & 1u) idx[m++] = p;
            alignas(32) Real a[M][W] = {}, col[W];
            for (int c = 0; c < m; ++c) {
                const int k = idx[c];
                const Real s = k < P ? Real(-1) : Real(-tA);
                portColumn(col, k, s, d0, d1);
                for (int i = 0; i < m - 1; ++i) a[c][i] = col[idx[i]];
                a[c][m - 1] = Real(-s * (primary.gA * kA_[k] - primary.gB * kB_[k]));
                a[c][c] += k < P ? Real(1) : Real(primary.diagonal);
            }
            if (!factor(a, m)) return false;
            for (int i = 0; i < m; ++i) sourceRow_[i] = idx[order_[i]];
            m_ = m;
            active_ = active;
            valid_ = true;
        }

        const int m = m_;
        alignas(32) Real b[W] = {};
        for (int i = 0; i < m; ++i) b[i] = row[sourceRow_[i]];
        for (int c = 0; c < m; ++c) axpy(b, l_[c], -b[c], (c + 1) / G * G, m);
        for (int c = m - 1; c >= 0; --c) {
            const Real x = b[c] * inv_[c];
            dx[idx_[c]] = x;
            axpy(b, u_[c], -x, 0, c);
        }
        return true;
    }

private:
#if defined(__AVX2__)
    // Single precision, up to 24 unknowns in NR = 2 or 3 registers: the same operations as the generic path with the
    // vectors kept in registers. Nothing written element by element is read back as a vector.
    struct Lane3 { __m256 v[3]; };

    /// Picks entry from[i] of a Lane3 for each i < m, zero beyond.
    struct Pick {
        __m256i index[3];
        __m256 second[3], third[3], used[3];
        void set(const int* from, int m) noexcept {
            alignas(32) int at[W] = {}, s2[W] = {}, s3[W] = {}, on[W] = {};
            for (int i = 0; i < m; ++i) { at[i] = from[i] & 7; s2[i] = -(from[i] >> 3 == 1); s3[i] = -(from[i] >> 3 == 2); on[i] = -1; }
            for (int g = 0; g < NR; ++g) {
                index[g] = _mm256_load_si256(reinterpret_cast<const __m256i*>(at + 8 * g));
                second[g] = L::mask(s2 + 8 * g); third[g] = L::mask(s3 + 8 * g); used[g] = L::mask(on + 8 * g);
            }
        }
        __m256 operator()(const Lane3& x, int g) const noexcept {
            const __m256 a = _mm256_permutevar8x32_ps(x.v[0], index[g]), b = _mm256_permutevar8x32_ps(x.v[1], index[g]);
            if constexpr (NR == 2) return _mm256_and_ps(used[g], _mm256_blendv_ps(a, b, second[g]));
            const __m256 c = _mm256_permutevar8x32_ps(x.v[2], index[g]);
            return _mm256_and_ps(used[g], _mm256_blendv_ps(_mm256_blendv_ps(a, b, second[g]), c, third[g]));
        }
    };

    /// Eight doubles, stride apart, as one float register.
    template <int Stride>
    static __m256 pack(const double* x) noexcept {
        auto four = [](const double* y) {
            const __m128d lo = _mm_loadh_pd(_mm_load_sd(y), y + Stride), hi = _mm_loadh_pd(_mm_load_sd(y + 2 * Stride), y + 3 * Stride);
            return _mm256_cvtpd_ps(_mm256_set_m128d(hi, lo));
        };
        return _mm256_set_m128(four(x + 4 * Stride), four(x));
    }
    template <int Stride>
    static Lane3 packPorts(const double* x) noexcept {
        static_assert(P == 12 || P == 15 || P == 19);
        if constexpr (P == 15) {
            const __m128d a = _mm_loadh_pd(_mm_load_sd(x + 8 * Stride), x + 9 * Stride), b = _mm_loadh_pd(_mm_load_sd(x + 10 * Stride), x + 11 * Stride);
            const __m128d c = _mm_loadh_pd(_mm_load_sd(x + 12 * Stride), x + 13 * Stride), e = _mm_load_sd(x + 14 * Stride);
            return {{pack<Stride>(x), _mm256_set_m128(_mm256_cvtpd_ps(_mm256_set_m128d(e, c)), _mm256_cvtpd_ps(_mm256_set_m128d(b, a))), _mm256_setzero_ps()}};
        } else {
        constexpr int tail = P / 8 * 8;   // the last three or four ports
        const __m128d lo = _mm_loadh_pd(_mm_load_sd(x + tail * Stride), x + (tail + 1) * Stride);
        __m128d hi = _mm_load_sd(x + (tail + 2) * Stride);
        if constexpr (P == 12) hi = _mm_loadh_pd(hi, x + (tail + 3) * Stride);
        const __m256 last = _mm256_zextps128_ps256(_mm256_cvtpd_ps(_mm256_set_m128d(hi, lo)));
        if constexpr (P == 12) return {{pack<Stride>(x), last, _mm256_setzero_ps()}};
        else return {{pack<Stride>(x), pack<Stride>(x + 8 * Stride), last}};
        }
    }
    /// v in lane i % 8, zero elsewhere.
    static __m256 unit(int i, float v) noexcept { return _mm256_and_ps(laneMask(i), _mm256_set1_ps(v)); }
    static __m256 laneMask(int i) noexcept {
        static constexpr int one[16] = {0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0, 0, 0, 0, 0};
        return L::mask(one + 8 - (i & 7));
    }

    bool solveLanes(const double (&F)[M], const double (&f)[P], const double (&d)[P][2], const bool (&alwaysActive)[P],
                    const PrimaryRow& primary, double tA, double (&dx)[M]) noexcept {
        unsigned active = 1u << P, folded = 0;
        for (int p = 0; p < P; ++p) {
            dx[p] = F[p];
            active |= static_cast<unsigned>(alwaysActive[p] | (d[p][0] != 0.0) | (f[p] != 0.0)) << p;
            folded |= static_cast<unsigned>(F[p] != 0.0) << p;
        }
        folded &= ~active;
        const Lane3 d0 = packPorts<2>(&d[0][0]), d1 = packPorts<2>(&d[0][1]);
        Lane3 row = packPorts<1>(F);
        double rowP = F[P];
        if (folded != 0) {
            Lane3 t0{}, t1{};
            for (int k = 0; k < P; ++k) {
                if ((folded >> k & 1u) == 0) continue;
                const __m256 x = _mm256_set1_ps(static_cast<float>(F[k]));
                for (int g = 0; g < NR; ++g) {
                    t0.v[g] = L::fma(L::load(k0_[k] + 8 * g), x, t0.v[g]);
                    t1.v[g] = L::fma(L::load(k1_[k] + 8 * g), x, t1.v[g]);
                }
                rowP -= (primary.gA * kA_[k] - primary.gB * kB_[k]) * F[k];
            }
            for (int g = 0; g < NR; ++g)
                row.v[g] = _mm256_add_ps(row.v[g], _mm256_add_ps(L::mul(d0.v[g], t0.v[g]), L::mul(d1.v[g], t1.v[g])));
        }
        row.v[P / 8] = _mm256_or_ps(row.v[P / 8], unit(P, static_cast<float>(rowP)));

        if (!valid_ || active_ != active) {
            valid_ = false;
            if (active_ != active || m_ == 0) {
                int m = 0;
                for (int p = 0; p < M; ++p) if (active >> p & 1u) idx_[m++] = p;
                m_ = m;
                active_ = active;
                columns_.set(idx_, m);
                sourceIsColumns_ = false;
            }
            const bool ok = m_ <= 8 ? assemble<1>(d0, d1, primary, tA) : m_ <= 16 ? assemble<2>(d0, d1, primary, tA) : assemble<NR>(d0, d1, primary, tA);
            if (!ok) return false;
            valid_ = true;
        }
        if (m_ <= 8) substitute<1>(row, dx); else if (m_ <= 16) substitute<2>(row, dx); else substitute<NR>(row, dx);
        return true;
    }

    /// Matrix of the active unknowns in R registers per column, and its factors.
    template <int R>
    bool assemble(const Lane3& d0, const Lane3& d1, const PrimaryRow& primary, double tA) noexcept {
        const int m = m_, last = (m - 1) / 8;
        alignas(32) float a[M][W];
        const __m256 lastRow = laneMask(m - 1);
        for (int c = 0; c < m; ++c) {
            const int k = idx_[c];
            const float s = k < P ? -1.0f : static_cast<float>(-tA);
            const __m256 sv = _mm256_set1_ps(s);
            Lane3 col;
            for (int g = 0; g < NR; ++g)
                col.v[g] = L::mul(sv, L::fma(d0.v[g], L::load(k0_[k] + 8 * g), L::mul(d1.v[g], L::load(k1_[k] + 8 * g))));
            const __m256 prim = _mm256_set1_ps(static_cast<float>(-s * (primary.gA * kA_[k] - primary.gB * kB_[k])));
            const __m256 diagonal = unit(c, k < P ? 1.0f : static_cast<float>(primary.diagonal));
            for (int g = 0; g < R; ++g) {
                __m256 v = columns_(col, g);
                if (g == last) v = _mm256_blendv_ps(v, prim, lastRow);
                if (g == c / 8) v = _mm256_add_ps(v, diagonal);
                L::store(a[c] + 8 * g, v);
            }
        }
        for (int i = 0; i < m; ++i) order_[i] = i;
        bool swapped = false;
        if (!eliminate<R, 0>(a, m, swapped)) return false;
        if (swapped || !sourceIsColumns_) {
            int from[M];
            for (int i = 0; i < m; ++i) from[i] = idx_[order_[i]];
            source_.set(from, m);
            sourceIsColumns_ = !swapped;
        }
        return true;
    }

    /// Columns 8 B to 8 B + 7 of the elimination, then the rest. Rows above 8 B are finished.
    template <int R, int B>
    bool eliminate(float (&a)[M][W], int m, bool& swapped) noexcept {
        for (int c = 8 * B; c < std::min(m, 8 * B + 8); ++c) {
            float* ac = a[c];
            int p = c;
            float best = std::abs(ac[c]);
            if (!(best > 0.05f))
                for (int r = c + 1; r < m; ++r) { const float v = std::abs(ac[r]); if (v > best) { best = v; p = r; } }
            if (!(best > 1.0e-30f)) return false;
            if (p != c) {
                swapped = true;
                std::swap(order_[c], order_[p]);
                for (int k = 0; k < c; ++k) std::swap(l_[k][c], l_[k][p]);
                for (int k = c; k < m; ++k) std::swap(a[k][c], a[k][p]);
            }
            const float inv = 1.0f / ac[c];
            inv_[c] = inv;
            splitColumn(ac, c, inv, l_[c], u_[c]);
            __m256 l0 = L::load(l_[c] + 8 * B), l1 = l0, l2 = l0;
            if constexpr (B + 1 < R) l1 = L::load(l_[c] + 8 * (B + 1));
            if constexpr (B + 2 < R) l2 = L::load(l_[c] + 8 * (B + 2));
            for (int k = c + 1; k < m; ++k) {
                float* ak = a[k];
                const __m256 x = _mm256_set1_ps(-ak[c]);
                L::store(ak + 8 * B, L::fma(l0, x, L::load(ak + 8 * B)));
                if constexpr (B + 1 < R) L::store(ak + 8 * (B + 1), L::fma(l1, x, L::load(ak + 8 * (B + 1))));
                if constexpr (B + 2 < R) L::store(ak + 8 * (B + 2), L::fma(l2, x, L::load(ak + 8 * (B + 2))));
            }
        }
        if constexpr (B + 1 < R) return eliminate<R, B + 1>(a, m, swapped);
        else return true;
    }

    static __m256 broadcastLane(__m256 v, int i) noexcept { return _mm256_permutevar8x32_ps(v, _mm256_set1_epi32(i & 7)); }

    template <int R>
    void substitute(const Lane3& row, double (&dx)[M]) const noexcept {
        const int m = m_;
        const __m256 sign = _mm256_set1_ps(-0.0f);
        __m256 b0 = source_(row, 0), b1 = b0, b2 = b0;
        if constexpr (R > 1) b1 = source_(row, 1);
        if constexpr (R > 2) b2 = source_(row, 2);
        int c = 0;
        for (; c < std::min(m, 8); ++c) {
            const __m256 x = _mm256_xor_ps(sign, broadcastLane(b0, c));
            b0 = L::fma(L::load(l_[c]), x, b0);
            if constexpr (R > 1) b1 = L::fma(L::load(l_[c] + 8), x, b1);
            if constexpr (R > 2) b2 = L::fma(L::load(l_[c] + 16), x, b2);
        }
        if constexpr (R > 1)
            for (; c < std::min(m, 16); ++c) {
                const __m256 x = _mm256_xor_ps(sign, broadcastLane(b1, c));
                b1 = L::fma(L::load(l_[c] + 8), x, b1);
                if constexpr (R > 2) b2 = L::fma(L::load(l_[c] + 16), x, b2);
            }
        if constexpr (R > 2)
            for (; c < m; ++c) b2 = L::fma(L::load(l_[c] + 16), _mm256_xor_ps(sign, broadcastLane(b2, c)), b2);
        // Entry c of b stays as it is after column c: the solution is b * inv.
        --c;
        auto minusX = [&](__m256 b) { return _mm256_xor_ps(sign, L::mul(broadcastLane(b, c), _mm256_set1_ps(inv_[c]))); };
        if constexpr (R > 2)
            for (; c >= 16; --c) {
                const __m256 x = minusX(b2);
                b0 = L::fma(L::load(u_[c]), x, b0);
                b1 = L::fma(L::load(u_[c] + 8), x, b1);
                b2 = L::fma(L::load(u_[c] + 16), x, b2);
            }
        if constexpr (R > 1)
            for (; c >= 8; --c) {
                const __m256 x = minusX(b1);
                b0 = L::fma(L::load(u_[c]), x, b0);
                b1 = L::fma(L::load(u_[c] + 8), x, b1);
            }
        for (; c > 0; --c) b0 = L::fma(L::load(u_[c]), minusX(b0), b0);
        alignas(32) float b[W];
        L::store(b, b0);
        if constexpr (R > 1) L::store(b + 8, b1);
        if constexpr (R > 2) L::store(b + 16, b2);
        for (int i = 0; i < m; ++i) dx[idx_[i]] = b[i] * inv_[i];
    }
#endif

    /// y += s x over the lane groups that cover [from, to); from is a multiple of the lane count.
    static void axpy(Real* y, const Real* x, Real s, int from, int to) noexcept {
#if defined(__AVX2__)
        const auto sv = L::set(s);
        for (int i = from; i < to; i += G) L::store(y + i, L::fma(L::load(x + i), sv, L::load(y + i)));
#else
        for (int i = from; i < (to + G - 1) / G * G; ++i) y[i] += x[i] * s;
#endif
    }

    /// col = s (d0 K0[k] + d1 K1[k]) for all ports.
    void portColumn(Real* col, int k, Real s, const Real* d0, const Real* d1) const noexcept {
#if defined(__AVX2__)
        const auto sv = L::set(s);
        for (int i = 0; i < W; i += G)
            L::store(col + i, L::mul(sv, L::fma(L::load(d0 + i), L::load(k0_[k] + i), L::mul(L::load(d1 + i), L::load(k1_[k] + i)))));
#else
        for (int i = 0; i < W; ++i) col[i] = s * (d0[i] * k0_[k][i] + d1[i] * k1_[k][i]);
#endif
    }

    /// Splits column ac at the diagonal c: u = entries above it, l = inv * entries below it.
    static void splitColumn(const Real* ac, int c, Real inv, Real* l, Real* u) noexcept {
#if defined(__AVX2__)
        // A window into W zeros followed by W ones masks the rows above / from a given row.
        struct Masks { alignas(32) typename L::Mask v[2 * W] = {}; constexpr Masks() noexcept { for (int i = W; i < 2 * W; ++i) v[i] = -1; } };
        static constexpr Masks masks;
        const auto iv = L::set(inv);
        for (int i = 0; i < W; i += G) {
            const auto v = L::load(ac + i);
            auto from = [&](int r) { return L::mask(masks.v + W - r + i); };
            L::store(u + i, L::andNot(from(c), v));
            L::store(l + i, L::both(from(c + 1), L::mul(v, iv)));
        }
#else
        for (int r = 0; r < W; ++r) { u[r] = r < c ? ac[r] : Real(0); l[r] = r > c ? ac[r] * inv : Real(0); }
#endif
    }

    /// LU with partial pivoting; a[c][r] is row r of column c (zero beyond row m). Fills l_,
    /// u_, inv_ and the row order.
    bool factor(Real (&a)[M][W], int m) noexcept {
        for (int i = 0; i < m; ++i) order_[i] = i;
        for (int c = 0; c < m; ++c) {
            Real* ac = a[c];
            int p = c;
            Real best = std::abs(ac[c]);
            // The rows are 1 + (slope x gain): the float factors (a Newton direction only) keep a
            // diagonal that is not small and save the search.
            if (sizeof(Real) == sizeof(double) || !(best > Real(0.05)))
                for (int r = c + 1; r < m; ++r) { const Real v = std::abs(ac[r]); if (v > best) { best = v; p = r; } }
            if (!(best > Real(1.0e-30))) return false;
            if (p != c) {
                std::swap(order_[c], order_[p]);
                for (int k = 0; k < c; ++k) std::swap(l_[k][c], l_[k][p]);
                for (int k = c; k < m; ++k) std::swap(a[k][c], a[k][p]);
            }
            const Real inv = Real(1) / ac[c];
            inv_[c] = inv;
            splitColumn(ac, c, inv, l_[c], u_[c]);
            for (int k = c + 1; k < m; ++k)
                if (a[k][c] != 0.0) axpy(a[k], l_[c], -a[k][c], (c + 1) / G * G, m);
        }
        return true;
    }

    alignas(32) Real k0_[M][W] = {};   // [column][port]: gain of the port's first control
    alignas(32) Real k1_[M][W] = {};   // second control
    alignas(32) Real l_[M][W] = {};
    alignas(32) Real u_[M][W] = {};
    double kA_[M] = {}, kB_[M] = {};
    Real inv_[M] = {};
    int idx_[M] = {}, m_ = 0;   // active unknowns
    unsigned active_ = 0;       // the same as bits
    int order_[M] = {};         // row order of the pivoting
    int sourceRow_[M] = {};     // the same as ports
#if defined(__AVX2__)
    std::conditional_t<sizeof(Real) == sizeof(float), Pick, char> columns_{}, source_{};   // idx_ and sourceRow_ as lane permutations
    bool sourceIsColumns_ = false;
#endif
    bool valid_ = false;
};

} // namespace dsp::circuits
