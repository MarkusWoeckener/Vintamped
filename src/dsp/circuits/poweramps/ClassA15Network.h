#pragma once

#include "dsp/wdf/AnodeStep.h"
#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/preamps/EF86DataSheet.h"
#include "EL84DataSheet.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Class-A 15 Normal channel from the input jack to the EL84 grids, with the
 *        Vib/Trem channel volume at the second phase-inverter grid, as ONE
 *        linear network with nine nonlinear ports (discrete-K / nodal method).
 *
 * Source: JMI drawing OA/031 "AC.15 amplifier circuit No.3" (29-4-60, changes
 * 7-2-61). Designators as printed; values marked "*" on the drawing belong to the
 * bass version and are not used.
 *
 *  input jack 1 -- R5 68k || R6 68k (34k, jack 2 empty) -- G0 (V1 EF86 g1)
 *  K0 (V1 cathode) --R1 2k2 || C2 25u-- 0V                      (2.7 V printed)
 *  S  (V1 screen)  --R2 1M-- BN,  S --C1 0.1u-- 0V
 *  A  (V1 anode)   --R3 220k-- BN                               (90 V printed)
 *  BN --C4 8u-- 0V,  BN --R4 22k-- HT (315 V node)
 *  A --C3 .01u-- A2 --C5 250p-- VT;  SW5 "Brilliance" closed (off) shorts C5
 *  VT ==VR1 500k log (Volume)== 0V, wiper W
 *  W --C6 .01u-- G1 (V2 pin 2);  G1 --R9 1M-- TL
 *  G2 (V2 pin 7) --C10 .01u-- WV (Vib/Trem volume VR2 500k log, wiper);  G2 --R11 1M-- TL
 *  cathodes K --R10 1k2-- TL --R8 47k-- 0V                       (56 V printed)
 *  P1 --R17 100k-- PN,  P2 --R18 100k-- PN                       (220 V printed)
 *  PN --C8 8u-- 0V,  PN --R16 22k-- HT
 *  P1 --C7 .01u-- U1 --R19 220k-- 0V;  P2 --C9 .01u-- U2 --R20 220k-- 0V
 *  U1 --VR3 250k log (Cut)-- X --C11 .005u-- U2
 *  U1 --R21 1k5-- V3 grid;  U2 --R23 1k5-- V4 grid
 *
 * Nonlinear ports: EF86 anode, screen and control-grid currents (3), V2 triode
 * anode currents (2) and grid currents (2), and the grid currents of the two EL84s
 * through their 1k5 stoppers (2). The EL84 cathode voltage comes from the output
 * stage (previous sample; it is held by C12 50 uF).
 *
 * Boundaries: the input is an ideal voltage source behind the 34k of the input
 * network (the 1M R7 across the jack only loads the guitar, which the rig's input
 * coupling handles); VR2 is a Thevenin source at its wiper (the C10 load is not fed
 * back into the Vib/Trem network, ClassA30VibTrem); pot taper is the
 * project's audio-log approximation (w^3); the EF86 and 12AX7 grid-current laws
 * are generic (not on the sheets).
 */
class ClassA15Network {
public:
    static constexpr int N = 19;   // nodes
    static constexpr int P = 9;    // nonlinear ports
    static constexpr int NC = 12;  // capacitors
    enum Node { G0 = 0, K0, S, A, BN, A2, VT, W, G1, G2, K, TL, P1, P2, PN, U1, U2, X, WV };

    static constexpr double kRin = 34000.0;      // R5 || R6
    static constexpr double kR4 = 22000.0;       // EF86 supply decoupling
    static constexpr double kR16 = 22000.0;      // PI supply decoupling
    static constexpr double kStopper = 1500.0;   // R21, R23

    struct Output {
        double u1 = 0, u2 = 0;
        double gridPin1 = 0, gridPin2 = 0;
        double gridCurrent1 = 0, gridCurrent2 = 0;
        double ef86Anode = 0, ef86Screen = 0, ef86Cathode = 0;
        double plate1 = 0, plate2 = 0, cathode = 0, tail = 0, piNode = 0, ef86Node = 0;
        double supplyCurrent = 0;   // drawn from the HT node through R4 and R16
    };

    ClassA15Network() noexcept : lut_(wdf::makeDataSheet12AX7Params()) { build(); }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); build(); }

    void setVolume(double v) noexcept { volume_ = std::clamp(v, 0.0, 1.0); build(); }
    void setCut(double c) noexcept { cut_ = std::clamp(c, 0.0, 1.0); build(); }
    void setBrilliance(bool on) noexcept { brilliance_ = on; build(); }
    /// Vib/Trem channel volume VR2 [0..1].
    void setVibTremVolume(double v) noexcept { vibTremVolume_ = std::clamp(v, 0.0, 1.0); build(); }
    [[nodiscard]] double getVibTremVolume() const noexcept { return vibTremVolume_; }
    [[nodiscard]] double getVolume() const noexcept { return volume_; }
    [[nodiscard]] double getCut() const noexcept { return cut_; }
    [[nodiscard]] bool getBrilliance() const noexcept { return brilliance_; }

    /// DC operating point for the given HT node voltage and EL84 cathode voltage.
    void resetToOperatingPoint(double vHt, double vkEl84) noexcept {
        buildMatrix(true);
        std::array<double, N> b{};
        addSources(b, 0.0, 0.0, vHt);
        std::array<double, P> i{};
        // start the EF86 and PI ports near their printed currents
        i[0] = 0.9e-3; i[1] = 0.2e-3; i[3] = 0.55e-3; i[5] = 0.55e-3;
        std::array<double, N> v{};
        solve(b, vkEl84, i, v, 200);
        v_ = v; ports_ = i; portsPrev_ = i;
        for (int c = 0; c < NC; ++c) { capV_[c] = nodeV(v, capA_[c]) - nodeV(v, capB_[c]); capI_[c] = 0.0; }
        buildMatrix(false);
        last_ = makeOutput(v, i, vHt, vkEl84);
    }

    /// One sample. vIn: Normal input-jack voltage (V); vVib: top of VR2 (V); vHt: 315 V node (V); vkEl84: EL84 cathode (V).
    const Output& process(double vIn, double vVib, double vHt, double vkEl84) noexcept {
        std::array<double, N> b{};
        addSources(b, vIn, vVib, vHt);
        for (int c = 0; c < NC; ++c) {
            const double J = gc_[c] * capV_[c] + capI_[c];
            if (capA_[c] >= 0) b[capA_[c]] += J;
            if (capB_[c] >= 0) b[capB_[c]] -= J;
        }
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
        last_ = makeOutput(v, i, vHt, vkEl84);
        return last_;
    }

    [[nodiscard]] const Output& last() const noexcept { return last_; }
    [[nodiscard]] double node(int n) const noexcept { return v_[n]; }
    [[nodiscard]] int lastIterations() const noexcept { return iterations_; }
    [[nodiscard]] bool lastConverged() const noexcept { return converged_; }
    /// Samples whose solve missed its tolerance since construction.
    [[nodiscard]] unsigned getFailures() const noexcept { return failures_; }

private:
    static constexpr int kMaxIterations = 60;
    static constexpr int kFullSteps = 20;

    static double nodeV(const std::array<double, N>& v, int n) noexcept { return n < 0 ? 0.0 : v[n]; }

    void addSources(std::array<double, N>& b, double vIn, double vVib, double vHt) const noexcept {
        b[G0] += vIn / kRin;
        b[BN] += vHt / kR4;
        b[PN] += vHt / kR16;
        b[WV] += vVib * gVibSource_;
    }

    void build() noexcept { buildMatrix(false); }

    void buildMatrix(bool dc) noexcept {
        double G[N][N] = {};
        auto stamp = [&](int a, int b, double g) {
            if (a >= 0) G[a][a] += g;
            if (b >= 0) G[b][b] += g;
            if (a >= 0 && b >= 0) { G[a][b] -= g; G[b][a] -= g; }
        };
        stamp(G0, -1, 1.0 / kRin);
        stamp(K0, -1, 1.0 / 2200.0);       // R1
        stamp(S, BN, 1.0 / 1.0e6);         // R2
        stamp(A, BN, 1.0 / 220000.0);      // R3
        stamp(BN, -1, 1.0 / kR4);          // R4 to the HT node (Norton)
        if (!brilliance_) stamp(A2, VT, 1.0e3); // SW5 closed: C5 shorted (1 mOhm)
        const double t = std::clamp(volume_ * volume_ * volume_, 1.0e-4, 1.0 - 1.0e-4);
        stamp(VT, W, 1.0 / ((1.0 - t) * 500000.0)); // VR1 upper section
        stamp(W, -1, 1.0 / (t * 500000.0));         // VR1 lower section
        const double tv = std::clamp(vibTremVolume_ * vibTremVolume_ * vibTremVolume_, 1.0e-4, 1.0 - 1.0e-4);
        stamp(WV, -1, 1.0 / ((1.0 - tv) * 500000.0) + 1.0 / (tv * 500000.0)); // VR2, top driven by vVib
        gVibSource_ = 1.0 / ((1.0 - tv) * 500000.0);
        stamp(G1, TL, 1.0 / 1.0e6);        // R9
        stamp(G2, TL, 1.0 / 1.0e6);        // R11
        stamp(K, TL, 1.0 / 1200.0);        // R10
        stamp(TL, -1, 1.0 / 47000.0);      // R8
        stamp(P1, PN, 1.0 / 100000.0);     // R17
        stamp(P2, PN, 1.0 / 100000.0);     // R18
        stamp(PN, -1, 1.0 / kR16);         // R16 to the HT node (Norton)
        stamp(U1, -1, 1.0 / 220000.0);     // R19
        stamp(U2, -1, 1.0 / 220000.0);     // R20
        const double rc = 250000.0 * (1.0 - cut_) * (1.0 - cut_) * (1.0 - cut_) + 1.0;
        stamp(U1, X, 1.0 / rc);            // VR3
        const int a[NC] = {K0, S, BN, A, A2, W, G2, PN, P1, P2, X, G0};
        const int bn[NC] = {-1, -1, -1, A2, VT, G1, WV, -1, U1, U2, U2, K0};
        // C2, C1, C4, C3, C5, C6, C10, C8, C7, C9, C11, EF86 g1-k (Philips: 3.8 pF)
        const double C[NC] = {25e-6, 0.1e-6, 8e-6, 0.01e-6, 250e-12, 0.01e-6, 0.01e-6, 8e-6,
                              0.01e-6, 0.01e-6, 0.005e-6, 3.8e-12};
        for (int c = 0; c < NC; ++c) {
            capA_[c] = a[c]; capB_[c] = bn[c];
            gc_[c] = dc ? 0.0 : 2.0 * C[c] * rate_;
            stamp(a[c], bn[c], dc ? 1.0e-12 : gc_[c]);
        }
        // invert G (Gauss-Jordan, partial pivot)
        double Am[N][2 * N];
        for (int r = 0; r < N; ++r) { for (int c = 0; c < N; ++c) { Am[r][c] = G[r][c]; Am[r][N + c] = (r == c); } }
        for (int c = 0; c < N; ++c) {
            int p = c; for (int r = c + 1; r < N; ++r) if (std::abs(Am[r][c]) > std::abs(Am[p][c])) p = r;
            if (p != c) for (int k = 0; k < 2 * N; ++k) std::swap(Am[c][k], Am[p][k]);
            const double inv = 1.0 / Am[c][c];
            for (int k = 0; k < 2 * N; ++k) Am[c][k] *= inv;
            for (int r = 0; r < N; ++r) if (r != c && Am[r][c] != 0.0) { const double f = Am[r][c]; for (int k = 0; k < 2 * N; ++k) Am[r][k] -= f * Am[c][k]; }
        }
        for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) R_[r][c] = Am[r][N + c];
        // ports: current from pa to pb (through the valve)
        const int pa[P] = {A, S, G0, P1, G1, P2, G2, U1, U2};
        const int pb[P] = {K0, K0, K0, K, K, K, K, -1, -1};
        for (int r = 0; r < N; ++r) for (int p = 0; p < P; ++p)
            Rn_[r][p] = (pb[p] >= 0 ? R_[r][pb[p]] : 0.0) - R_[r][pa[p]];
        // controlling voltages: c0=G0-K0, c1=S-K0, c2=A-K0, c3=G1-K, c4=P1-K, c5=G2-K, c6=P2-K, c7=U1, c8=U2
        for (int p = 0; p < P; ++p) {
            for (int q = 0; q < P; ++q) {
                const int na = kCtrlA[q], nb = kCtrlB[q];
                Kc_[q][p] = Rn_[na][p] - (nb >= 0 ? Rn_[nb][p] : 0.0);
            }
        }
    }

    static constexpr int kCtrlA[P] = {G0, S, A, G1, P1, G2, P2, U1, U2};
    static constexpr int kCtrlB[P] = {K0, K0, K0, K, K, K, K, -1, -1};

    static constexpr int kAnodes[3] = {2, 4, 6};   // controlling voltages that are anode-cathode voltages

    /// Port currents f(c) and their Jacobian df/dc (dense P x P, mostly zero).
    void portCurrents(const double c[P], double vkEl, double f[P], double d[P][P]) const noexcept {
        // Only the block-diagonal entries used by solve() are written.
        const auto e = preamps::EF86DataSheet::evaluate(c[0], c[1], c[2]);
        f[0] = e.ia;  d[0][0] = e.dIa_dVg; d[0][1] = e.dIa_dVs; d[0][2] = e.dIa_dVa;
        f[1] = e.ig2; d[1][0] = e.dIs_dVg; d[1][1] = e.dIs_dVs; d[1][2] = e.dIs_dVa;
        const double kg = preamps::EF86DataSheet::kGridK;
        f[2] = c[0] > 0 ? kg * c[0] * c[0] : 0.0;
        d[2][0] = c[0] > 0 ? 2.0 * kg * c[0] : 0.0;
        for (int s = 0; s < 2; ++s) {
            const double vgk = c[3 + 2 * s], vpk = c[4 + 2 * s];
            double ia, gm, gp;
            lut_.lookupIaAndDerivativesDouble(vgk, vpk, ia, gm, gp);
            const int ip = 3 + 2 * s, ig = 4 + 2 * s;
            f[ip] = ia; d[ip][3 + 2 * s] = gm; d[ip][4 + 2 * s] = gp;
            const double rg0 = 1000.0;
            f[ig] = vgk > 0 ? vgk * vgk / rg0 : 0.0;
            d[ig][3 + 2 * s] = vgk > 0 ? 2.0 * vgk / rg0 : 0.0;
            d[ig][4 + 2 * s] = 0.0;
        }
        for (int s = 0; s < 2; ++s) {
            const auto g = EL84DataSheet::gridThroughStopper(c[7 + s] - vkEl, kStopper);
            f[7 + s] = g.ig;
            d[7 + s][7 + s] = g.dIg_du;
        }
    }

    void solve(const std::array<double, N>& b, double vkEl, std::array<double, P>& i,
               std::array<double, N>& v, int maxIt) noexcept {
        std::array<double, N> v0{};
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += R_[r][c] * b[c]; v0[r] = s; }
        double c0[P];
        for (int q = 0; q < P; ++q) c0[q] = v0[kCtrlA[q]] - (kCtrlB[q] >= 0 ? v0[kCtrlB[q]] : 0.0);
        iterations_ = 0;
        converged_ = false;
        double lin[P], c[P];      // port voltages the currents i give; voltages the valves are evaluated at
        double entry[P];
        for (double& e : entry) e = wdf::kAnodeEntry;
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
            double F[P];
            double norm = 0.0;
            for (int r = 0; r < P; ++r) { F[r] = i[r] - f[r]; norm = std::max(norm, std::abs(F[r])); }
            if (norm < 1.0e-11 && !limited) { converged_ = true; break; }
            if (limited) {
                // Valves linearized at c, not at lin: only the anodes differ.
                for (int q : kAnodes) {
                    const double m = lin[q] - c[q];
                    if (q == 2) { F[0] -= df[0][2] * m; F[1] -= df[1][2] * m; }
                    else F[q - 1] -= df[q - 1][q] * m;
                }
            }
            // Rows of df that are zero (grid ports below conduction) make the matching
            // row of J a unit row: dx = F there, and only the conducting ports remain
            // in a smaller dense system.
            bool act[P];
            act[0] = act[1] = act[3] = act[5] = true;
            act[2] = df[2][0] != 0.0;
            act[4] = df[4][3] != 0.0;
            act[6] = df[6][5] != 0.0;
            act[7] = df[7][7] != 0.0;
            act[8] = df[8][8] != 0.0;
            int idx[P], m = 0;
            for (int r = 0; r < P; ++r) if (act[r]) idx[m++] = r;
            // J = I - df * Kc, rows of the active ports only (df is block sparse).
            auto jRow = [&](int r, int k) -> double {
                double s = 0.0;
                switch (r) {
                    case 0: case 1: s = df[r][0] * Kc_[0][k] + df[r][1] * Kc_[1][k] + df[r][2] * Kc_[2][k]; break;
                    case 2: s = df[2][0] * Kc_[0][k]; break;
                    case 3: case 4: s = df[r][3] * Kc_[3][k] + df[r][4] * Kc_[4][k]; break;
                    case 5: case 6: s = df[r][5] * Kc_[5][k] + df[r][6] * Kc_[6][k]; break;
                    default: s = df[r][r] * Kc_[r][k]; break;
                }
                return (r == k ? 1.0 : 0.0) - s;
            };
            double dx[P];
            for (int r = 0; r < P; ++r) dx[r] = F[r];
            double A[P][P], rhs[P];
            for (int a = 0; a < m; ++a) {
                const int r = idx[a];
                double s = F[r];
                for (int k = 0; k < P; ++k) if (!act[k]) s -= jRow(r, k) * F[k];
                rhs[a] = s;
                for (int c = 0; c < m; ++c) A[a][c] = jRow(r, idx[c]);
            }
            double xa[P];
            solveDense(A, rhs, xa, m);
            for (int a = 0; a < m; ++a) dx[idx[a]] = xa[a];
            double step = 0.0;
            const double damp = it < kFullSteps || it >= kFullSteps + 10 ? 1.0 : 0.5;   // breaks the rare cycle of a joint step
            for (int r = 0; r < P; ++r) { i[r] -= damp * dx[r]; step = std::max(step, std::abs(dx[r])); }
            if (step < 1.0e-9 && !limited) { converged_ = true; break; }
            portVoltages();
            limited = false;
            for (int r = 0; r < P; ++r) {
                const double to = (r == 2 || r == 4 || r == 6) ? wdf::limitAnodeStep(c[r], lin[r], entry[r]) : lin[r];
                limited = limited || to != lin[r];
                c[r] = to;
            }
        }
        if (!converged_) ++failures_;
        for (int r = 0; r < N; ++r) { double s = v0[r]; for (int k = 0; k < P; ++k) s += Rn_[r][k] * i[k]; v[r] = s; }
    }

    /// Dense solve of the leading m x m block (partial pivoting).
    static void solveDense(double Am[P][P], double b[P], double x[P], int m) noexcept {
        for (int c = 0; c < m; ++c) {
            int p = c; for (int r = c + 1; r < m; ++r) if (std::abs(Am[r][c]) > std::abs(Am[p][c])) p = r;
            if (p != c) { for (int k = 0; k < m; ++k) std::swap(Am[c][k], Am[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / Am[c][c];
            for (int r = c + 1; r < m; ++r) { const double f = Am[r][c] * inv; for (int k = c + 1; k < m; ++k) Am[r][k] -= f * Am[c][k]; b[r] -= f * b[c]; }
        }
        for (int r = m - 1; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < m; ++k) s -= Am[r][k] * x[k]; x[r] = s / Am[r][r]; }
    }

    Output makeOutput(const std::array<double, N>& v, const std::array<double, P>& i, double vHt, double vkEl) const noexcept {
        Output o;
        o.u1 = v[U1]; o.u2 = v[U2];
        const auto g1 = EL84DataSheet::gridThroughStopper(v[U1] - vkEl, kStopper);
        const auto g2 = EL84DataSheet::gridThroughStopper(v[U2] - vkEl, kStopper);
        o.gridPin1 = vkEl + g1.vgk; o.gridPin2 = vkEl + g2.vgk;
        o.gridCurrent1 = i[7]; o.gridCurrent2 = i[8];
        o.ef86Anode = v[A]; o.ef86Screen = v[S]; o.ef86Cathode = v[K0];
        o.plate1 = v[P1]; o.plate2 = v[P2]; o.cathode = v[K]; o.tail = v[TL];
        o.piNode = v[PN]; o.ef86Node = v[BN];
        o.supplyCurrent = (vHt - v[BN]) / kR4 + (vHt - v[PN]) / kR16;
        return o;
    }

    wdf::Triode2DLUT lut_;
    double rate_ = 192000.0;
    double volume_ = 0.5, cut_ = 0.0, vibTremVolume_ = 0.0;
    double gVibSource_ = 0.0;
    bool brilliance_ = false;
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
