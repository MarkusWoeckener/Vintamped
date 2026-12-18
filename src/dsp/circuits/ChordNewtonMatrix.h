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
template <int P>
class ChordNewtonMatrix {
    static constexpr int M = P + 1, W = (M + 3) / 4 * 4;

public:
    /// Row of the primary voltage: dF = diagonal dx[P] + gA dc[ctrlA] - gB dc[ctrlB].
    struct PrimaryRow { double gA = 0, gB = 0, diagonal = 0; };

    /// Network gains, after every rebuild of the network. ctrl[p] = controls of port p (second -1 if none).
    template <int Q>
    void setGains(const double (&K)[Q][P], const double (&kfb)[Q], const int (&ctrl)[P][2], int ctrlA, int ctrlB) noexcept {
        for (int p = 0; p < P; ++p) {
            const int q0 = ctrl[p][0], q1 = ctrl[p][1] >= 0 ? ctrl[p][1] : q0;
            for (int k = 0; k < P; ++k) { k0_[k][p] = K[q0][k]; k1_[k][p] = K[q1][k]; }
            k0_[P][p] = kfb[q0]; k1_[P][p] = kfb[q1];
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

        alignas(32) double d0[W] = {}, d1[W] = {}, row[W] = {};
        for (int p = 0; p < P; ++p) { d0[p] = d[p][0]; d1[p] = d[p][1]; row[p] = F[p]; }
        double rowP = F[P];
        if (folded != 0) {
            alignas(32) double t0[W] = {}, t1[W] = {};
            for (int k = 0; k < P; ++k) {
                if ((folded >> k & 1u) == 0) continue;
                axpy(t0, k0_[k], F[k], 0, W);
                axpy(t1, k1_[k], F[k], 0, W);
                rowP -= (primary.gA * kA_[k] - primary.gB * kB_[k]) * F[k];
            }
            for (int p = 0; p < P; ++p) row[p] += d0[p] * t0[p] + d1[p] * t1[p];
        }
        row[P] = rowP;

        if (!valid_ || active_ != active) {
            valid_ = false;
            int* idx = idx_;
            int m = 0;
            for (int p = 0; p < M; ++p) if (active >> p & 1u) idx[m++] = p;
            alignas(32) double a[M][W] = {}, col[W];
            for (int c = 0; c < m; ++c) {
                const int k = idx[c];
                const double s = k < P ? -1.0 : -tA;
                portColumn(col, k, s, d0, d1);
                for (int i = 0; i < m - 1; ++i) a[c][i] = col[idx[i]];
                a[c][m - 1] = -s * (primary.gA * kA_[k] - primary.gB * kB_[k]);
                a[c][c] += k < P ? 1.0 : primary.diagonal;
            }
            if (!factor(a, m)) return false;
            for (int i = 0; i < m; ++i) source_[i] = idx[order_[i]];
            m_ = m;
            active_ = active;
            valid_ = true;
        }

        const int m = m_;
        alignas(32) double b[W] = {};
        for (int i = 0; i < m; ++i) b[i] = row[source_[i]];
        for (int c = 0; c < m; ++c) axpy(b, l_[c], -b[c], (c + 1) & ~3, m);
        for (int c = m - 1; c >= 0; --c) {
            const double x = b[c] * inv_[c];
            dx[idx_[c]] = x;
            axpy(b, u_[c], -x, 0, c);
        }
        return true;
    }

private:
    /// y += s x over the lane groups that cover [from, to); from is a multiple of 4.
    static void axpy(double* y, const double* x, double s, int from, int to) noexcept {
#if defined(__AVX2__)
        const __m256d sv = _mm256_set1_pd(s);
        for (int i = from; i < to; i += 4)
            _mm256_store_pd(y + i, _mm256_add_pd(_mm256_load_pd(y + i), _mm256_mul_pd(_mm256_load_pd(x + i), sv)));
#else
        for (int i = from; i < (to + 3) / 4 * 4; ++i) y[i] += x[i] * s;
#endif
    }

    /// col = s (d0 K0[k] + d1 K1[k]) for all ports.
    void portColumn(double* col, int k, double s, const double* d0, const double* d1) const noexcept {
#if defined(__AVX2__)
        const __m256d sv = _mm256_set1_pd(s);
        for (int i = 0; i < W; i += 4)
            _mm256_store_pd(col + i, _mm256_mul_pd(sv, _mm256_add_pd(_mm256_mul_pd(_mm256_load_pd(d0 + i), _mm256_load_pd(k0_[k] + i)),
                                                                     _mm256_mul_pd(_mm256_load_pd(d1 + i), _mm256_load_pd(k1_[k] + i)))));
#else
        for (int i = 0; i < W; ++i) col[i] = s * (d0[i] * k0_[k][i] + d1[i] * k1_[k][i]);
#endif
    }

    /// Splits column ac at the diagonal c: u = entries above it, l = inv * entries below it.
    static void splitColumn(const double* ac, int c, double inv, double* l, double* u) noexcept {
#if defined(__AVX2__)
        // A window into W zeros followed by W ones masks the rows above / from a given row.
        struct Masks { alignas(32) long long v[2 * W] = {}; constexpr Masks() noexcept { for (int i = W; i < 2 * W; ++i) v[i] = -1; } };
        static constexpr Masks masks;
        const __m256d iv = _mm256_set1_pd(inv);
        for (int i = 0; i < W; i += 4) {
            const __m256d v = _mm256_load_pd(ac + i);
            auto from = [&](int r) { return _mm256_castsi256_pd(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(masks.v + W - r + i))); };
            _mm256_store_pd(u + i, _mm256_andnot_pd(from(c), v));
            _mm256_store_pd(l + i, _mm256_and_pd(from(c + 1), _mm256_mul_pd(v, iv)));
        }
#else
        for (int r = 0; r < W; ++r) { u[r] = r < c ? ac[r] : 0.0; l[r] = r > c ? ac[r] * inv : 0.0; }
#endif
    }

    /// LU with partial pivoting; a[c][r] is row r of column c (zero beyond row m). Fills l_,
    /// u_, inv_ and the row order.
    bool factor(double (&a)[M][W], int m) noexcept {
        for (int i = 0; i < m; ++i) order_[i] = i;
        for (int c = 0; c < m; ++c) {
            double* ac = a[c];
            int p = c;
            double best = std::abs(ac[c]);
            for (int r = c + 1; r < m; ++r) { const double v = std::abs(ac[r]); if (v > best) { best = v; p = r; } }
            if (!(best > 1.0e-300)) return false;
            if (p != c) {
                std::swap(order_[c], order_[p]);
                for (int k = 0; k < c; ++k) std::swap(l_[k][c], l_[k][p]);
                for (int k = c; k < m; ++k) std::swap(a[k][c], a[k][p]);
            }
            const double inv = 1.0 / ac[c];
            inv_[c] = inv;
            splitColumn(ac, c, inv, l_[c], u_[c]);
            for (int k = c + 1; k < m; ++k)
                if (a[k][c] != 0.0) axpy(a[k], l_[c], -a[k][c], (c + 1) & ~3, m);
        }
        return true;
    }

    alignas(32) double k0_[M][W] = {};   // [column][port]: gain of the port's first control
    alignas(32) double k1_[M][W] = {};   // second control
    alignas(32) double l_[M][W] = {};
    alignas(32) double u_[M][W] = {};
    double kA_[M] = {}, kB_[M] = {}, inv_[M] = {};
    int idx_[M] = {}, m_ = 0;   // active unknowns
    unsigned active_ = 0;       // the same as bits
    int order_[M] = {}, source_[M] = {};   // row order of the pivoting: active row, port
    bool valid_ = false;
};

} // namespace dsp::circuits
