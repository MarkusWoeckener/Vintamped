#pragma once

#include "dsp/wdf/AnodeStep.h"
#include "dsp/wdf/Triode12AX7.h"
#include "EL84DataSheet.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief AC30 Top Boost tone network, channel mixer, long-tailed-pair phase
 *        inverter, EL84 grid coupling and Cut control as ONE linear network
 *        with six nonlinear ports (discrete-K / nodal method).
 *
 * Sources: JMI OS/010 issue 3 (15-2-65) for the Top Boost network, JMI OS/065
 * issue 4 (11-9-64) for everything from R9 onwards.
 *
 *  CF cathode (V2b, OS/010) --50p-- T1 ==Treble 1M log== T2 --Bass 1M log-- 0V
 *                                         wiper W             wiper N
 *  CF cathode --100k-- M;  M --.022u-- T2;  M --.022u-- N;  N --10k-- 0V
 *  W --R9 220k-- MIX;  MIX --R7 220k-- Normal volume VR1 wiper (500k log)
 *  MIX --C5 .047u-- G1 (V2 pin 2);  G1 --R8 1M-- TL
 *  G2 (V2 pin 7) --C7 .047u-- VW, the Vib/Trem volume VR4 wiper (500k log);  G2 --R17 1M-- TL
 *  cathodes (pins 3,8) K --R16 1.2k-- TL --R15 47k-- 0V          (56.5 V / 55 V printed)
 *  P1 (pin 1) --R18 100k-- PI node,  P2 (pin 6) --R19 100k-- PI node (230 V printed)
 *  P1 --C6 .15u-- U1 --R21 220k-- 0V;  P2 --C9 .15u-- U2 --R20 220k-- 0V
 *  U1 --VR3 250k log (Cut)-- X --C10 .0047u-- U2
 *  U1 --1k5 (R22, R27)-- V3/V5 grids;  U2 --1k5 (R23, R28)-- V4/V6 grids
 *
 * Nonlinear ports: V2 triode anode currents (2), V2 grid currents (2), and the
 * grid currents of the two EL84 pairs through their own 1k5 stoppers (2). The
 * EL84 cathode voltage is supplied by the output stage (previous sample; it is
 * held by C11 250 uF). Triodes use the nominal GE 12AX7 manufacturer table.
 *
 * Boundaries: the V2b cathode follower is a Thevenin source (its small-signal
 * output impedance from its operating point); the Normal (VR1) and Vib/Trem (VR4)
 * wipers are Thevenin sources: the pot-top voltage (computed by the channel with the
 * 500k track as its load) times the taper, behind the wiper resistance t(1-t) 500k;
 * pot taper is the project's audio-log approximation (w^3).
 */
class ClassA30PhaseInverter {
public:
    static constexpr int N = 17;   // nodes
    static constexpr int P = 6;    // nonlinear ports
    static constexpr int NC = 8;   // capacitors
    enum Node { CFK = 0, T1, W, T2, M, NB, MIX, G1, G2, K, TL, P1, P2, U1, U2, X, VW };

    struct Output {
        double u1 = 0, u2 = 0;          // grid lines (before stoppers)
        double gridPin1 = 0, gridPin2 = 0; // EL84 grid pins (absolute)
        double gridCurrent1 = 0, gridCurrent2 = 0; // total of both valves per side
        double plate1 = 0, plate2 = 0, cathode = 0, tail = 0;
        double supplyCurrent = 0;       // drawn from the PI node through R18/R19
    };

    ClassA30PhaseInverter() noexcept : lut_(wdf::makeDataSheet12AX7Params()) { build(); }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); build(); }

    void setTreble(double t) noexcept { treble_ = std::clamp(t, 0.0, 1.0); build(); }
    void setBass(double b) noexcept { bass_ = std::clamp(b, 0.0, 1.0); build(); }
    void setCut(double c) noexcept { cut_ = std::clamp(c, 0.0, 1.0); build(); }
    void setSourceResistance(double r) noexcept { rcf_ = std::max(1.0, r); build(); }
    /// Normal volume VR1 and Vib/Trem volume VR4 rotation [0..1].
    void setChannelVolumes(double normal, double vibTrem) noexcept {
        normal = std::clamp(normal, 0.0, 1.0); vibTrem = std::clamp(vibTrem, 0.0, 1.0);
        if (normal == normalVol_ && vibTrem == vibVol_) return;
        normalVol_ = normal; vibVol_ = vibTrem; build();
    }
    /// Pot-top voltages of VR1 (Normal) and VR4 (Vib/Trem) for the next sample (AC, volts).
    void setChannelSources(double normalTop, double vibTop) noexcept { normalTop_ = normalTop; vibTop_ = vibTop; }
    [[nodiscard]] double getNormalVolume() const noexcept { return normalVol_; }
    [[nodiscard]] double getVibTremVolume() const noexcept { return vibVol_; }
    [[nodiscard]] double getTreble() const noexcept { return treble_; }
    [[nodiscard]] double getBass() const noexcept { return bass_; }
    [[nodiscard]] double getCut() const noexcept { return cut_; }

    /// DC operating point for the given PI-node voltage and EL84 cathode voltage.
    void resetToOperatingPoint(double vPi, double vkEl84) noexcept {
        buildMatrix(true);
        std::array<double, N> b{};
        b[P1] += vPi * kGa; b[P2] += vPi * kGa;
        std::array<double, P> i{};
        std::array<double, N> v{};
        solve(b, vkEl84, i, v, 60);
        v_ = v; ports_ = i; portsPrev_ = i;
        for (int c = 0; c < NC; ++c) { capV_[c] = nodeV(v, capA_[c]) - nodeV(v, capB_[c]); capI_[c] = 0.0; }
        buildMatrix(false);
        last_ = makeOutput(v, i, vPi, vkEl84);
    }

    /// One sample. vCf: AC voltage of the CF cathode (V); vPi: PI node (V); vkEl84: EL84 cathode (V).
    const Output& process(double vCf, double vPi, double vkEl84) noexcept {
        if (hybrid_) { hybrid_ = false; build(); }
        return step(vCf, vPi, vkEl84);
    }

    /// Hybrid rigs: a foreign preamp output drives R9 220k into the mixer (Top Boost network idle).
    const Output& processHybrid(double vIn, double vPi, double vkEl84) noexcept {
        if (!hybrid_) { hybrid_ = true; build(); }
        return step(vIn, vPi, vkEl84);
    }

private:
    const Output& step(double vSrc, double vPi, double vkEl84) noexcept {
        std::array<double, N> b{};
        if (hybrid_) b[MIX] += vSrc / 220000.0; else b[CFK] += vSrc * gcf_;
        b[MIX] += normalTaper_ * normalTop_ * gNormal_;
        b[VW] += vibTaper_ * vibTop_ * gVib_;
        b[P1] += vPi * kGa; b[P2] += vPi * kGa;
        for (int c = 0; c < NC; ++c) {
            const double J = gc_[c] * capV_[c] + capI_[c];
            if (capA_[c] >= 0) b[capA_[c]] += J;
            if (capB_[c] >= 0) b[capB_[c]] -= J;
        }
        // Linear predictor from the last two samples: the Newton correction is then
        // small enough that one step (quadratic convergence) meets the tolerance.
        std::array<double, P> i{};
        for (int p = 0; p < P; ++p) i[p] = 2.0 * ports_[p] - portsPrev_[p];
        portsPrev_ = ports_;
        std::array<double, N> v{};
        solve(b, vkEl84, i, v, kMaxIterations);
        for (int c = 0; c < NC; ++c) {
            const double vc = nodeV(v, capA_[c]) - nodeV(v, capB_[c]);
            capI_[c] = gc_[c] * (vc - capV_[c]) - capI_[c];
            capV_[c] = vc;
        }
        v_ = v; ports_ = i;
        last_ = makeOutput(v, i, vPi, vkEl84);
        return last_;
    }

public:
    [[nodiscard]] const Output& last() const noexcept { return last_; }
    [[nodiscard]] double node(int n) const noexcept { return v_[n]; }
    [[nodiscard]] int lastIterations() const noexcept { return iterations_; }
    /// false if the last sample hit the iteration cap (hard edges need up to ~20 steps)
    [[nodiscard]] bool lastConverged() const noexcept { return converged_; }
    /// Samples whose solve missed its tolerance since construction.
    [[nodiscard]] unsigned getFailures() const noexcept { return failures_; }

    // Mutation hook for tests: swap the two anode loads' connections to the grid lines.
    void setMutateCrossedCouplingForTest(bool m) noexcept { mutateCross_ = m; build(); }

private:
    static constexpr int kMaxIterations = 60;
    static constexpr int kFullSteps = 20;
    static constexpr double kGa = 1.0 / 100000.0;   // R18, R19
    static constexpr double kStopper = 1500.0;      // R22/R27, R23/R28 (per valve)
    static constexpr double kPot = 500000.0;        // VR1, VR4

    static double nodeV(const std::array<double, N>& v, int n) noexcept { return n < 0 ? 0.0 : v[n]; }

    void build() noexcept { buildMatrix(false); }

    void buildMatrix(bool dc) noexcept {
        double G[N][N] = {};
        auto stamp = [&](int a, int b, double g) {
            if (a >= 0) G[a][a] += g;
            if (b >= 0) G[b][b] += g;
            if (a >= 0 && b >= 0) { G[a][b] -= g; G[b][a] -= g; }
        };
        gcf_ = 1.0 / rcf_;
        stamp(CFK, -1, gcf_);
        const double t = std::clamp(treble_ * treble_ * treble_, 1.0e-4, 1.0 - 1.0e-4);
        const double bb = std::clamp(bass_ * bass_ * bass_, 1.0e-4, 1.0 - 1.0e-4);
        stamp(T1, W, 1.0 / ((1.0 - t) * 1.0e6));
        stamp(W, T2, 1.0 / (t * 1.0e6));
        // Bass pot: T2 end .. ground end, wiper N. Rotation up moves the wiper to the ground end
        // (see tests: raising Bass raises the 100 Hz response).
        stamp(T2, NB, 1.0 / (bb * 1.0e6));
        stamp(NB, -1, 1.0 / ((1.0 - bb) * 1.0e6));
        stamp(CFK, M, 1.0 / 100000.0);
        stamp(NB, -1, 1.0 / 10000.0);
        if (hybrid_) stamp(MIX, -1, 1.0 / 220000.0); // R9 to the foreign source (Norton)
        else stamp(W, MIX, 1.0 / 220000.0);          // R9
        // R7 220k in series with the VR1 wiper resistance (source in step())
        normalTaper_ = normalVol_ * normalVol_ * normalVol_;
        gNormal_ = 1.0 / (220000.0 + normalTaper_ * (1.0 - normalTaper_) * kPot);
        stamp(MIX, -1, gNormal_);
        // VR4 wiper (C7 sits between it and G2)
        vibTaper_ = vibVol_ * vibVol_ * vibVol_;
        gVib_ = 1.0 / std::max(1.0, vibTaper_ * (1.0 - vibTaper_) * kPot);
        stamp(VW, -1, gVib_);
        stamp(G1, TL, 1.0 / 1.0e6);      // R8
        stamp(G2, TL, 1.0 / 1.0e6);      // R17
        stamp(K, TL, 1.0 / 1200.0);      // R16
        stamp(TL, -1, 1.0 / 47000.0);    // R15
        stamp(P1, -1, kGa); stamp(P2, -1, kGa);
        stamp(U1, -1, 1.0 / 220000.0);   // R21
        stamp(U2, -1, 1.0 / 220000.0);   // R20
        const double rc = 250000.0 * (1.0 - cut_) * (1.0 - cut_) * (1.0 - cut_) + 1.0;
        stamp(U1, X, 1.0 / rc);          // VR3
        // capacitors
        const int a[NC] = {CFK, T2, M, MIX, G2, mutateCross_ ? P2 : P1, mutateCross_ ? P1 : P2, X};
        const int bn[NC] = {T1, M, NB, G1, VW, U1, U2, U2};
        const double C[NC] = {50e-12, 22e-9, 22e-9, 47e-9, 47e-9, 0.15e-6, 0.15e-6, 4.7e-9};
        for (int c = 0; c < NC; ++c) {
            capA_[c] = a[c]; capB_[c] = bn[c];
            gc_[c] = dc ? 0.0 : 2.0 * C[c] * rate_;
            stamp(a[c], bn[c], dc ? 1.0e-12 : gc_[c]);
        }
        // invert G (Gauss-Jordan, partial pivot)
        double A[N][2 * N];
        for (int r = 0; r < N; ++r) { for (int c = 0; c < N; ++c) { A[r][c] = G[r][c]; A[r][N + c] = (r == c); } }
        for (int c = 0; c < N; ++c) {
            int p = c; for (int r = c + 1; r < N; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            if (p != c) for (int k = 0; k < 2 * N; ++k) std::swap(A[c][k], A[p][k]);
            const double inv = 1.0 / A[c][c];
            for (int k = 0; k < 2 * N; ++k) A[c][k] *= inv;
            for (int r = 0; r < N; ++r) if (r != c && A[r][c] != 0.0) { const double f = A[r][c]; for (int k = 0; k < 2 * N; ++k) A[r][k] -= f * A[c][k]; }
        }
        for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) R_[r][c] = A[r][N + c];
        // ports: current from pa to pb
        const int pa[P] = {P1, G1, P2, G2, U1, U2};
        const int pb[P] = {K, K, K, K, -1, -1};
        for (int r = 0; r < N; ++r) for (int p = 0; p < P; ++p) {
            Rn_[r][p] = (pb[p] >= 0 ? R_[r][pb[p]] : 0.0) - R_[r][pa[p]];
        }
        // controlling voltages c = Cc v: c0=G1-K, c1=P1-K, c2=G2-K, c3=P2-K, c4=U1, c5=U2
        for (int p = 0; p < P; ++p) {
            Kc_[0][p] = Rn_[G1][p] - Rn_[K][p];
            Kc_[1][p] = Rn_[P1][p] - Rn_[K][p];
            Kc_[2][p] = Rn_[G2][p] - Rn_[K][p];
            Kc_[3][p] = Rn_[P2][p] - Rn_[K][p];
            Kc_[4][p] = Rn_[U1][p];
            Kc_[5][p] = Rn_[U2][p];
        }
    }

    void portCurrents(const double c[P], double vkEl, double i[P], double d[P][P]) const noexcept {
        for (int r = 0; r < P; ++r) for (int k = 0; k < P; ++k) d[r][k] = 0.0;
        for (int s = 0; s < 2; ++s) {
            const double vgk = c[2 * s], vpk = c[2 * s + 1];
            double ia, gm, gp;
            lut_.lookupIaAndDerivativesDouble(vgk, vpk, ia, gm, gp);
            const int ip = (s == 0) ? 0 : 2, ig = (s == 0) ? 1 : 3;
            i[ip] = ia; d[ip][2 * s] = gm; d[ip][2 * s + 1] = gp;
            const double rg0 = 1000.0;
            i[ig] = vgk > 0 ? vgk * vgk / rg0 : 0.0;
            d[ig][2 * s] = vgk > 0 ? 2.0 * vgk / rg0 : 0.0;
        }
        for (int s = 0; s < 2; ++s) {
            const auto g = EL84DataSheet::gridThroughStopper(c[4 + s] - vkEl, kStopper);
            i[4 + s] = 2.0 * g.ig;              // two valves in parallel per side
            d[4 + s][4 + s] = 2.0 * g.dIg_du;
        }
    }

    void solve(const std::array<double, N>& b, double vkEl, std::array<double, P>& i,
               std::array<double, N>& v, int maxIt) noexcept {
        std::array<double, N> v0{};
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += R_[r][c] * b[c]; v0[r] = s; }
        double c0[P] = {v0[G1] - v0[K], v0[P1] - v0[K], v0[G2] - v0[K], v0[P2] - v0[K], v0[U1], v0[U2]};
        // unknown: port currents i;  F(i) = i - f(c0 + Kc i) = 0
        iterations_ = 0;
        converged_ = false;
        double lin[P], c[P];      // port voltages the currents i give; voltages the valves are evaluated at
        double entry[2] = {wdf::kAnodeEntry, wdf::kAnodeEntry};
        auto portVoltages = [&]() noexcept {
            for (int r = 0; r < P; ++r) { double s = c0[r]; for (int k = 0; k < P; ++k) s += Kc_[r][k] * i[k]; lin[r] = s; }
        };
        portVoltages();
        for (int r = 0; r < P; ++r) c[r] = lin[r];
        bool limited = false;
        for (int it = 0; it < maxIt; ++it) {
            ++iterations_;
            double f[P], df[P][P];
            portCurrents(c, vkEl, f, df);
            double F[P], J[P][P];
            double norm = 0.0;
            for (int r = 0; r < P; ++r) {
                F[r] = i[r] - f[r]; norm = std::max(norm, std::abs(F[r]));
                // df is sparse: anode rows depend on (vgk, vpk), grid rows on their own vgk / u.
                const int m0 = (r < 4) ? (r & 2) : r;
                const double d0 = df[r][m0];
                const double d1 = (r == 0 || r == 2) ? df[r][m0 + 1] : 0.0;
                for (int k = 0; k < P; ++k) {
                    double s = d0 * Kc_[m0][k];
                    if (d1 != 0.0) s += d1 * Kc_[m0 + 1][k];
                    J[r][k] = (r == k ? 1.0 : 0.0) - s;
                }
            }
            if (norm < 1.0e-12 && !limited) { converged_ = true; break; }
            // Valves linearized at c, not at lin: only the anodes (c1, c3) differ.
            if (limited) for (int r : {0, 2}) F[r] -= df[r][r + 1] * (lin[r + 1] - c[r + 1]);
            double dx[P];
            solveP(J, F, dx);
            double step = 0.0;
            const double damp = it < kFullSteps || it >= kFullSteps + 10 ? 1.0 : 0.5;   // breaks the rare cycle of a joint step
            for (int r = 0; r < P; ++r) { i[r] -= damp * dx[r]; step = std::max(step, std::abs(dx[r])); }
            // remaining error after a step of 1e-10 A is ~1e-20 A (quadratic convergence)
            if (step < 1.0e-10 && !limited) { converged_ = true; break; }
            portVoltages();
            for (int r : {0, 2, 4, 5}) c[r] = lin[r];
            c[1] = wdf::limitAnodeStep(c[1], lin[1], entry[0]);
            c[3] = wdf::limitAnodeStep(c[3], lin[3], entry[1]);
            limited = c[1] != lin[1] || c[3] != lin[3];
        }
        if (!converged_) ++failures_;
        for (int r = 0; r < N; ++r) { double s = v0[r]; for (int k = 0; k < P; ++k) s += Rn_[r][k] * i[k]; v[r] = s; }
    }

    static void solveP(double A[P][P], double b[P], double x[P]) noexcept {
        for (int c = 0; c < P; ++c) {
            int p = c; for (int r = c + 1; r < P; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            if (p != c) { for (int k = 0; k < P; ++k) std::swap(A[c][k], A[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / A[c][c];
            for (int r = c + 1; r < P; ++r) { const double f = A[r][c] * inv; if (f == 0.0) continue; for (int k = c; k < P; ++k) A[r][k] -= f * A[c][k]; b[r] -= f * b[c]; }
        }
        for (int r = P - 1; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < P; ++k) s -= A[r][k] * x[k]; x[r] = s / A[r][r]; }
    }

    Output makeOutput(const std::array<double, N>& v, const std::array<double, P>& i, double vPi, double vkEl) const noexcept {
        Output o;
        o.u1 = v[U1]; o.u2 = v[U2];
        const auto g1 = EL84DataSheet::gridThroughStopper(v[U1] - vkEl, kStopper);
        const auto g2 = EL84DataSheet::gridThroughStopper(v[U2] - vkEl, kStopper);
        o.gridPin1 = vkEl + g1.vgk; o.gridPin2 = vkEl + g2.vgk;
        o.gridCurrent1 = i[4]; o.gridCurrent2 = i[5];
        o.plate1 = v[P1]; o.plate2 = v[P2]; o.cathode = v[K]; o.tail = v[TL];
        o.supplyCurrent = (vPi - v[P1]) * kGa + (vPi - v[P2]) * kGa;
        return o;
    }

    wdf::Triode2DLUT lut_;
    double rate_ = 192000.0;
    double treble_ = 0.5, bass_ = 0.5, cut_ = 0.0, rcf_ = 650.0, gcf_ = 1.0 / 650.0;
    double normalVol_ = 0.0, vibVol_ = 0.0, normalTaper_ = 0.0, vibTaper_ = 0.0;
    double gNormal_ = 1.0 / 220000.0, gVib_ = 1.0;
    double normalTop_ = 0.0, vibTop_ = 0.0;
    bool mutateCross_ = false;
    bool hybrid_ = false;
    double R_[N][N] = {};
    double Rn_[N][P] = {};
    double Kc_[P][P] = {};
    int capA_[NC] = {}, capB_[NC] = {};
    double gc_[NC] = {}, capV_[NC] = {}, capI_[NC] = {};
    std::array<double, N> v_{};
    std::array<double, P> ports_{};
    std::array<double, P> portsPrev_{};
    Output last_{};
    int iterations_ = 0;
    unsigned failures_ = 0;
    bool converged_ = true;
};

} // namespace dsp::circuits::poweramps
