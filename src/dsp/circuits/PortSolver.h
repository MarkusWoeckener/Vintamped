#pragma once
#include <cmath>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::circuits {

/**
 * Matrix stored by columns in whole AVX2 registers. The products add the columns in the order
 * of the scalar row sum, without contraction, so the result is the same to the bit.
 */
template <int Rows, int Cols>
struct ColumnMatrix {
    static constexpr int kPadded = (Rows + 3) / 4 * 4;
    alignas(32) double column[Cols][kPadded] = {};

    double& operator()(int r, int c) noexcept { return column[c][r]; }
    double operator()(int r, int c) const noexcept { return column[c][r]; }

    /// y = y0 + M x; y0 and y have kPadded entries and may be the same array.
    void multiplyAdd(const double* y0, const double* x, double* y) const noexcept {
#if defined(__AVX2__)
        constexpr int G = kPadded / 4;
        __m256d acc[G];
        for (int g = 0; g < G; ++g) acc[g] = _mm256_load_pd(y0 + 4 * g);
        for (int c = 0; c < Cols; ++c) {
            const __m256d xv = _mm256_set1_pd(x[c]);
            for (int g = 0; g < G; ++g) acc[g] = _mm256_add_pd(acc[g], _mm256_mul_pd(_mm256_load_pd(column[c] + 4 * g), xv));
        }
        for (int g = 0; g < G; ++g) _mm256_store_pd(y + 4 * g, acc[g]);
#else
        for (int r = 0; r < kPadded; ++r) {
            double s = y0[r];
            for (int c = 0; c < Cols; ++c) s += column[c][r] * x[c];
            y[r] = s;
        }
#endif
    }
};

/**
 * Newton step of P port currents i = f(c0 + K i): (1 - d0 K[m] - d1 K[m+1]) x = F per port,
 * with the port's first control m and its slopes d0, d1. Ports without slope (grids that do
 * not conduct) have x = F; they are moved to the right-hand side and the rest is eliminated
 * with partial pivoting.
 */
template <int P>
struct PortSolver {
    static constexpr int W = (P + 3) / 4 * 4;

    /// K by rows ([control][port], W entries per row), first[p] = first control of port p.
    static void solve(const double (*K)[W], const int (&first)[P], const double (&d)[P][2], const double (&F)[P], double (&x)[P]) noexcept {
        alignas(32) double A[P][W], rhs[W];
        int row[P], m = 0, idle[P], n = 0;
        for (int p = 0; p < P; ++p) {
            x[p] = F[p];
            if (d[p][0] != 0.0 || d[p][1] != 0.0) row[m++] = p; else idle[n++] = p;
        }
        int col[P];
        for (int a = 0; a < m; ++a) {
            const int p = col[a] = row[a];
            const double *k0 = K[first[p]], *k1 = d[p][1] != 0.0 ? K[first[p] + 1] : k0;
            combine(A[p], k0, k1, -d[p][0], -d[p][1]);
            double b = F[p];
            for (int j = 0; j < n; ++j) b -= A[p][idle[j]] * F[idle[j]];
            rhs[p] = b;
            A[p][p] += 1.0;
        }
        for (int c = 0; c < m; ++c) {
            const int q = col[c];
            int best = c;
            for (int r = c + 1; r < m; ++r) if (std::abs(A[row[r]][q]) > std::abs(A[row[best]][q])) best = r;
            const int t = row[c]; row[c] = row[best]; row[best] = t;
            const double *pivot = A[row[c]], inv = 1.0 / pivot[q];
            for (int r = c + 1; r < m; ++r) {
                double* a = A[row[r]];
                const double f = a[q] * inv;
                subtract(a, pivot, f);
                rhs[row[r]] -= f * rhs[row[c]];
            }
        }
        for (int c = m - 1; c >= 0; --c) {
            const double* a = A[row[c]];
            double s = rhs[row[c]];
            for (int k = c + 1; k < m; ++k) s -= a[col[k]] * x[col[k]];
            x[col[c]] = s / a[col[c]];
        }
    }

private:
    static void combine(double* y, const double* a, const double* b, double fa, double fb) noexcept {
#if defined(__AVX2__)
        const __m256d u = _mm256_set1_pd(fa), v = _mm256_set1_pd(fb);
        for (int i = 0; i < W; i += 4)
            _mm256_store_pd(y + i, _mm256_add_pd(_mm256_mul_pd(_mm256_load_pd(a + i), u), _mm256_mul_pd(_mm256_load_pd(b + i), v)));
#else
        for (int i = 0; i < W; ++i) y[i] = a[i] * fa + b[i] * fb;
#endif
    }
    static void subtract(double* y, const double* x, double f) noexcept {
#if defined(__AVX2__)
        const __m256d v = _mm256_set1_pd(f);
        for (int i = 0; i < W; i += 4) _mm256_store_pd(y + i, _mm256_sub_pd(_mm256_load_pd(y + i), _mm256_mul_pd(_mm256_load_pd(x + i), v)));
#else
        for (int i = 0; i < W; ++i) y[i] -= f * x[i];
#endif
    }
};

} // namespace dsp::circuits
