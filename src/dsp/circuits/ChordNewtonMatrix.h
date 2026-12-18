#pragma once
#include <cmath>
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
    static constexpr int M = P + 1, G = L::kCount, W = (M + G - 1) / G * G;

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
            for (int i = 0; i < m; ++i) source_[i] = idx[order_[i]];
            m_ = m;
            active_ = active;
            valid_ = true;
        }

        const int m = m_;
        alignas(32) Real b[W] = {};
        for (int i = 0; i < m; ++i) b[i] = row[source_[i]];
        for (int c = 0; c < m; ++c) axpy(b, l_[c], -b[c], (c + 1) / G * G, m);
        for (int c = m - 1; c >= 0; --c) {
            const Real x = b[c] * inv_[c];
            dx[idx_[c]] = x;
            axpy(b, u_[c], -x, 0, c);
        }
        return true;
    }

private:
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
    int order_[M] = {}, source_[M] = {};   // row order of the pivoting: active row, port
    bool valid_ = false;
};

} // namespace dsp::circuits
