#pragma once

#include "dsp/wdf/AnodeStep.h"
#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/PortSolver.h"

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
            Rn_(r, p) = (pb[p] >= 0 ? R_(r, pb[p]) : 0.0) - (pa[p] >= 0 ? R_(r, pa[p]) : 0.0);
        for (int t = 0; t < T; ++t) for (int p = 0; p < P; ++p) {
            const auto& tb = tubes_[t];
            const double vk = tb.k >= 0 ? Rn_(tb.k, p) : 0.0;
            Kc_[2 * t][p] = (tb.g >= 0 ? Rn_(tb.g, p) : 0.0) - vk;
            Kc_[2 * t + 1][p] = (tb.a >= 0 ? Rn_(tb.a, p) : 0.0) - vk;
        }
        for (int r = 0; r < P; ++r) for (int p = 0; p < P; ++p) KcT_(r, p) = Kc_[r][p];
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
    /// Samples whose solve missed its tolerance since construction.
    [[nodiscard]] unsigned getFailures() const noexcept { return failures_; }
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
        for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) R_(r, c) = A[r][N + c];
    }

    void portCurrents(const double c[P], double f[P], double d[P][2]) const noexcept {
        for (int t = 0; t < T; t += 2) {
            const int u = t + 1 < T ? t + 1 : t;
            const double vg[2] = {c[2 * t], c[2 * u]}, vp[2] = {c[2 * t + 1], c[2 * u + 1]};
            double ia[2], gm[2], gp[2];
            if (tubes_[t].lut == tubes_[u].lut) tubes_[t].lut->lookupPair(vg, vp, ia, gm, gp);
            else {
                tubes_[t].lut->lookupIaAndDerivativesDouble(vg[0], vp[0], ia[0], gm[0], gp[0]);
                tubes_[u].lut->lookupIaAndDerivativesDouble(vg[1], vp[1], ia[1], gm[1], gp[1]);
            }
            f[2 * t] = ia[0]; d[2 * t][0] = gm[0]; d[2 * t][1] = gp[0];
            f[2 * u] = ia[1]; d[2 * u][0] = gm[1]; d[2 * u][1] = gp[1];
        }
        for (int t = 0; t < T; ++t) {
            const double vgk = c[2 * t];
            const double rg0 = tubes_[t].rg0;
            f[2 * t + 1] = vgk > 0.0 ? vgk * vgk / rg0 : 0.0;
            d[2 * t + 1][0] = vgk > 0.0 ? 2.0 * vgk / rg0 : 0.0;
            d[2 * t + 1][1] = 0.0;
        }
    }

    void solve(const std::array<double, N>& b, std::array<double, P>& i, std::array<double, N>& v,
               int maxIt, bool damped) noexcept {
        alignas(32) double v0[NP] = {};
        R_.multiplyAdd(v0, b.data(), v0);
        alignas(32) double c0[PP] = {};
        for (int t = 0; t < T; ++t) {
            const auto& tb = tubes_[t];
            const double vk = tb.k < 0 ? 0.0 : v0[tb.k];
            c0[2 * t] = (tb.g < 0 ? 0.0 : v0[tb.g]) - vk;
            c0[2 * t + 1] = (tb.a < 0 ? 0.0 : v0[tb.a]) - vk;
        }
        iterations_ = 0; converged_ = false;
        // lin: voltages the currents i give; c: voltages the valves are evaluated at. They differ
        // only for an anode whose step across the knee is limited (wdf::limitAnodeStep).
        alignas(32) double lin[PP], c[PP];
        KcT_.multiplyAdd(c0, i.data(), lin);
        for (int r = 0; r < PP; ++r) c[r] = lin[r];
        double entry[T];
        for (double& e : entry) e = wdf::kAnodeEntry;
        bool limited = false;
        for (int it = 0; it < maxIt; ++it) {
            ++iterations_;
            double f[P], d[P][2];
            portCurrents(c, f, d);
            double F[P], norm = 0.0;
            for (int r = 0; r < P; ++r) { F[r] = i[r] - f[r]; norm = std::max(norm, std::abs(F[r])); }
            if (norm < 1.0e-13 && !limited) { converged_ = true; break; }
            if (limited) for (int r = 0; r < P; r += 2) F[r] -= d[r][1] * (lin[r + 1] - c[r + 1]);
            double dx[P];
            PortSolver<P>::solve(Kc_, kFirst.control, d, F, dx);
            double stepMax = 0.0;
            for (int r = 0; r < P; ++r) stepMax = std::max(stepMax, std::abs(dx[r]));
            const double scale = (damped && stepMax > 5.0e-4) ? 5.0e-4 / stepMax : 1.0;
            for (int r = 0; r < P; ++r) i[r] -= scale * dx[r];
            // Quadratic convergence: after a step of 1e-10 A the error left is below 1e-13 A.
            if (scale == 1.0 && stepMax < kStepTolerance && !limited) { converged_ = true; break; }
            KcT_.multiplyAdd(c0, i.data(), lin);
            limited = false;
            for (int t = 0; t < T; ++t) {
                c[2 * t] = lin[2 * t];
                c[2 * t + 1] = wdf::limitAnodeStep(c[2 * t + 1], lin[2 * t + 1], entry[t]);
                limited = limited || c[2 * t + 1] != lin[2 * t + 1];
            }
        }
        if (!converged_) ++failures_;
        alignas(32) double vp[NP];
        Rn_.multiplyAdd(v0, i.data(), vp);
        for (int r = 0; r < N; ++r) v[r] = vp[r];
    }

    std::array<std::array<double, N>, N> G_{};
    static constexpr int NP = (N + 3) / 4 * 4, PP = PortSolver<P>::W;
    static constexpr double kStepTolerance = 1.0e-10;
    struct First { int control[P] = {}; constexpr First() noexcept { for (int p = 0; p < P; ++p) control[p] = p & ~1; } };
    static constexpr First kFirst{};   // controlling pair of each port's tube
    ColumnMatrix<N, N> R_;
    ColumnMatrix<N, P> Rn_;
    ColumnMatrix<P, P> KcT_;
    alignas(32) double Kc_[P][PP] = {};   // the same by rows
    std::array<Tube, T> tubes_{};
    int nTubes_ = 0, nCaps_ = 0;
    std::array<int, NC> capA_{}, capB_{};
    std::array<double, NC> capC_{}, gc_{}, capV_{}, capI_{};
    std::array<double, N> v_{};
    std::array<double, P> ports_{}, portsPrev_{};
    int iterations_ = 0;
    unsigned failures_ = 0;
    bool converged_ = true;
};

} // namespace dsp::circuits::preamps
