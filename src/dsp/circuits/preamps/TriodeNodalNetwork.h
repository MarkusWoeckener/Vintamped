#pragma once

#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Linear nodal network with T triodes as nonlinear ports (discrete-K method).
 *
 * The linear part (resistors, trapezoidal capacitors, Norton sources) is inverted once per
 * control change; each sample solves only the 2T port currents (anode and grid current of
 * every triode) with Newton. Same scheme as ClassA30PhaseInverter, written for any size.
 *
 * Node index -1 is ground. Ports: 2t = anode current (anode -> cathode), 2t+1 = grid
 * current (grid -> cathode). Grid current uses the project's square law (Rg0).
 *
 * Usage: begin(); stamp R/C; addTriode(...); finalize(rate). Per sample fill a source
 * vector b (Norton currents into nodes) and call step(b).
 */
template <int N, int T, int NC>
class TriodeNodalNetwork {
public:
    static constexpr int P = 2 * T;

    struct Tube {
        int g = -1, k = -1, a = -1;
        const wdf::Triode2DLUT* lut = nullptr;
        double rg0 = 1000.0;
    };

    void begin() noexcept {
        for (auto& row : G_) row.fill(0.0);
        nCaps_ = 0; nTubes_ = 0;
    }

    void resistor(int a, int b, double r) noexcept { stamp(a, b, 1.0 / r); }
    void conductance(int a, int b, double g) noexcept { stamp(a, b, g); }

    /// Capacitor; its index (order of calls) is returned. Values are kept across finalize().
    int capacitor(int a, int b, double c) noexcept {
        const int i = nCaps_++;
        capA_[i] = a; capB_[i] = b; capC_[i] = c;
        return i;
    }

    void addTriode(int g, int k, int a, const wdf::Triode2DLUT* lut, double rg0) noexcept {
        tubes_[nTubes_++] = Tube{g, k, a, lut, rg0};
    }

    /// Builds the inverse. dc = true: capacitors open (for the operating point).
    void finalize(double rate, bool dc) noexcept {
        double Gm[N][N];
        for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) Gm[r][c] = G_[r][c];
        for (int c = 0; c < nCaps_; ++c) {
            gc_[c] = dc ? 0.0 : 2.0 * capC_[c] * rate;
            const double g = dc ? 1.0e-12 : gc_[c];
            const int a = capA_[c], b = capB_[c];
            if (a >= 0) Gm[a][a] += g;
            if (b >= 0) Gm[b][b] += g;
            if (a >= 0 && b >= 0) { Gm[a][b] -= g; Gm[b][a] -= g; }
        }
        invert(Gm);
        int pa[P], pb[P];
        for (int t = 0; t < T; ++t) {
            pa[2 * t] = tubes_[t].a; pb[2 * t] = tubes_[t].k;
            pa[2 * t + 1] = tubes_[t].g; pb[2 * t + 1] = tubes_[t].k;
        }
        for (int r = 0; r < N; ++r) for (int p = 0; p < P; ++p)
            Rn_[r][p] = (pb[p] >= 0 ? R_[r][pb[p]] : 0.0) - (pa[p] >= 0 ? R_[r][pa[p]] : 0.0);
        for (int t = 0; t < T; ++t) for (int p = 0; p < P; ++p) {
            const auto& tb = tubes_[t];
            const double vk = tb.k >= 0 ? Rn_[tb.k][p] : 0.0;
            Kc_[2 * t][p] = (tb.g >= 0 ? Rn_[tb.g][p] : 0.0) - vk;
            Kc_[2 * t + 1][p] = (tb.a >= 0 ? Rn_[tb.a][p] : 0.0) - vk;
        }
    }

    /// DC operating point for the given DC sources (call after finalize(rate, true)).
    void solveOperatingPoint(const std::array<double, N>& b) noexcept {
        std::array<double, P> i{};
        std::array<double, N> v{};
        solve(b, i, v, 400, true);
        v_ = v; ports_ = i; portsPrev_ = i;
        for (int c = 0; c < nCaps_; ++c) { capV_[c] = nodeV(v, capA_[c]) - nodeV(v, capB_[c]); capI_[c] = 0.0; }
    }

    /// One sample with Norton source currents b (capacitor histories are added here).
    void step(std::array<double, N> b) noexcept {
        for (int c = 0; c < nCaps_; ++c) {
            const double J = gc_[c] * capV_[c] + capI_[c];
            if (capA_[c] >= 0) b[capA_[c]] += J;
            if (capB_[c] >= 0) b[capB_[c]] -= J;
        }
        std::array<double, P> i{};
        for (int p = 0; p < P; ++p) i[p] = 2.0 * ports_[p] - portsPrev_[p];
        portsPrev_ = ports_;
        std::array<double, N> v{};
        solve(b, i, v, kMaxIterations, false);
        for (int c = 0; c < nCaps_; ++c) {
            const double vc = nodeV(v, capA_[c]) - nodeV(v, capB_[c]);
            capI_[c] = gc_[c] * (vc - capV_[c]) - capI_[c];
            capV_[c] = vc;
        }
        v_ = v; ports_ = i;
    }

    [[nodiscard]] double v(int n) const noexcept { return n < 0 ? 0.0 : v_[n]; }
    [[nodiscard]] double anodeCurrent(int t) const noexcept { return ports_[2 * t]; }
    [[nodiscard]] double gridCurrent(int t) const noexcept { return ports_[2 * t + 1]; }
    [[nodiscard]] int lastIterations() const noexcept { return iterations_; }
    [[nodiscard]] bool lastConverged() const noexcept { return converged_; }
    /// Adds dv to a capacitor's held voltage (start-up kick of an oscillator).
    void nudgeCapacitor(int c, double dv) noexcept { capV_[c] += dv; }
    void setCapacitance(int c, double value) noexcept { capC_[c] = value; }

private:
    static constexpr int kMaxIterations = 40;

    void stamp(int a, int b, double g) noexcept {
        if (a >= 0) G_[a][a] += g;
        if (b >= 0) G_[b][b] += g;
        if (a >= 0 && b >= 0) { G_[a][b] -= g; G_[b][a] -= g; }
    }
    static double nodeV(const std::array<double, N>& v, int n) noexcept { return n < 0 ? 0.0 : v[n]; }

    void invert(double (&Gm)[N][N]) noexcept {
        static thread_local double A[N][2 * N];
        for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) { A[r][c] = Gm[r][c]; A[r][N + c] = (r == c); }
        for (int c = 0; c < N; ++c) {
            int p = c; for (int r = c + 1; r < N; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            if (p != c) for (int k = 0; k < 2 * N; ++k) std::swap(A[c][k], A[p][k]);
            const double inv = 1.0 / A[c][c];
            for (int k = 0; k < 2 * N; ++k) A[c][k] *= inv;
            for (int r = 0; r < N; ++r) if (r != c && A[r][c] != 0.0) {
                const double f = A[r][c];
                for (int k = 0; k < 2 * N; ++k) A[r][k] -= f * A[c][k];
            }
        }
        for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) R_[r][c] = A[r][N + c];
    }

    void portCurrents(const double c[P], double f[P], double d[P][2]) const noexcept {
        for (int t = 0; t < T; ++t) {
            const double vgk = c[2 * t], vpk = c[2 * t + 1];
            double ia, gm, gp;
            tubes_[t].lut->lookupIaAndDerivativesDouble(vgk, vpk, ia, gm, gp);
            f[2 * t] = ia; d[2 * t][0] = gm; d[2 * t][1] = gp;
            const double rg0 = tubes_[t].rg0;
            f[2 * t + 1] = vgk > 0.0 ? vgk * vgk / rg0 : 0.0;
            d[2 * t + 1][0] = vgk > 0.0 ? 2.0 * vgk / rg0 : 0.0;
            d[2 * t + 1][1] = 0.0;
        }
    }

    void solve(const std::array<double, N>& b, std::array<double, P>& i, std::array<double, N>& v,
               int maxIt, bool damped) noexcept {
        std::array<double, N> v0{};
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += R_[r][c] * b[c]; v0[r] = s; }
        double c0[P];
        for (int t = 0; t < T; ++t) {
            const auto& tb = tubes_[t];
            const double vk = nodeV(v0, tb.k);
            c0[2 * t] = nodeV(v0, tb.g) - vk;
            c0[2 * t + 1] = nodeV(v0, tb.a) - vk;
        }
        iterations_ = 0; converged_ = false;
        for (int it = 0; it < maxIt; ++it) {
            ++iterations_;
            double c[P];
            for (int r = 0; r < P; ++r) { double s = c0[r]; for (int k = 0; k < P; ++k) s += Kc_[r][k] * i[k]; c[r] = s; }
            double f[P], d[P][2];
            portCurrents(c, f, d);
            double F[P], J[P][P], norm = 0.0;
            for (int r = 0; r < P; ++r) {
                F[r] = i[r] - f[r]; norm = std::max(norm, std::abs(F[r]));
                const int m0 = r & ~1; // controlling pair of this port's tube
                for (int k = 0; k < P; ++k)
                    J[r][k] = (r == k ? 1.0 : 0.0) - d[r][0] * Kc_[m0][k] - d[r][1] * Kc_[m0 + 1][k];
            }
            if (norm < 1.0e-13) { converged_ = true; break; }
            double dx[P];
            solveP(J, F, dx);
            double stepMax = 0.0;
            for (int r = 0; r < P; ++r) stepMax = std::max(stepMax, std::abs(dx[r]));
            const double scale = (damped && stepMax > 5.0e-4) ? 5.0e-4 / stepMax : 1.0;
            for (int r = 0; r < P; ++r) i[r] -= scale * dx[r];
            if (scale == 1.0 && stepMax < 1.0e-11) { converged_ = true; break; }
        }
        for (int r = 0; r < N; ++r) { double s = v0[r]; for (int k = 0; k < P; ++k) s += Rn_[r][k] * i[k]; v[r] = s; }
    }

    static void solveP(double A[P][P], double b[P], double x[P]) noexcept {
        for (int c = 0; c < P; ++c) {
            int p = c; for (int r = c + 1; r < P; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            if (p != c) { for (int k = 0; k < P; ++k) std::swap(A[c][k], A[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / A[c][c];
            for (int r = c + 1; r < P; ++r) {
                const double f = A[r][c] * inv; if (f == 0.0) continue;
                for (int k = c; k < P; ++k) A[r][k] -= f * A[c][k];
                b[r] -= f * b[c];
            }
        }
        for (int r = P - 1; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < P; ++k) s -= A[r][k] * x[k]; x[r] = s / A[r][r]; }
    }

    std::array<std::array<double, N>, N> G_{};
    double R_[N][N] = {};
    double Rn_[N][P] = {};
    double Kc_[P][P] = {};
    std::array<Tube, T> tubes_{};
    int nTubes_ = 0, nCaps_ = 0;
    std::array<int, NC> capA_{}, capB_{};
    std::array<double, NC> capC_{}, gc_{}, capV_{}, capI_{};
    std::array<double, N> v_{};
    std::array<double, P> ports_{}, portsPrev_{};
    int iterations_ = 0;
    bool converged_ = true;
};

} // namespace dsp::circuits::preamps
