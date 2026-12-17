#pragma once

#include "dsp/wdf/DataSheet12AX7Table.h"
#include "dsp/wdf/DataSheet12AY7Table.h"
#include "dsp/wdf/TriodeTableC1.h"
#include "dsp/circuits/pedals/PotTaper.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Tweed '57 1x12 (Fender 5E3) preamp, tone network and cathodyne phase
 *        inverter from the input jacks to the 6V6 grids as ONE linear network
 *        with ten nonlinear ports (discrete-K / nodal method, as ClassA15Network).
 *
 * Source: Fender 5E3 factory drawing (as annotated by R. Robinette); values and
 * sources in docs/tweed-5e3-reference.md.
 *
 *  jacks -- 68k || 68k (34k) -- GA (V1a, Normal) / GB (V1b, Bright), 12AY7
 *  K1 (shared V1 cathode) --820 R || 25u-- 0V
 *  PA, PB --100k-- B+3 (supply node, Norton source)
 *  PA --.1u-- WN (Normal volume wiper);  PB --.1u-- WB (Bright volume wiper)
 *  Normal volume 1M: WN--(1-a)M--G2, WN--a M--0V; Bright volume the same with WB
 *  WB --500p (bright cap)-- T;  tone pot 1M: T--(1-t)M--G2 (wiper), G2--t M--TB
 *  TB --.005u-- 0V
 *  G2 (V2A grid, 12AX7; no separate grid leak: the volume pots are its leak)
 *  K2 --1500 || 25u-- 0V,  P2 --100k-- B+3
 *  P2 --.02u-- GP (V2B grid),  GP --1M-- J (bootstrap)
 *  KP (V2B cathode) --1500-- J --56k-- 0V,  PP --56k-- B+3
 *  PP --.1u-- U1 --220k-- 0V;  KP --.1u-- U2 --220k-- 0V
 *  U1, U2 --1500 stopper-- 6V6 grids (grid current is a port; the 6V6 cathode
 *  voltage comes from the output stage, previous sample, held by its 25 uF).
 *
 * Inter-electrode capacitances (RCA): 12AY7 g-p 1.3 pF, g-k 1.3 pF; 12AX7 g-p
 * 1.7 pF, g-k 1.6 pF. They matter at V2A: its grid sees up to ~250k from the
 * volume and tone pots (Miller capacitance about 1.7 pF x 40).
 *
 * Input jacks (as the Bassman, RigManager amp_input): 0 Bright high, 1 Normal
 * high, 2 both high jacks (Y cable), 3 Bright low, 4 Normal low. A high jack
 * feeds its grid through both 68k in parallel (34k); a low jack feeds the grid
 * through one 68k while the other 68k goes to ground through the empty high
 * jack's switch: V/2 behind 34k. The grid of the unused channel sits on its
 * 68k pair to ground (34k). The 1M leaks across the high jacks only load the
 * source (RigManager input coupling).
 *
 * Pot law: the project's audio taper (pedals::taper::audio) for all three 1M
 * pots (Fender 1M audio). Grid current: square law, 1 mA at 1 V (project law).
 */
class Tweed5E3Network {
public:
    static constexpr int N = 18;   // nodes
    static constexpr int P = 10;   // nonlinear ports
    static constexpr int NC = 17;  // capacitors
    enum Node { GA = 0, GB, K1, PA, PB, WN, WB, T, TB, G2, K2, P2, GP, KP, J, PP, U1, U2 };

    static constexpr double kRin = 34000.0;      // 68k || 68k
    static constexpr double kRk1 = 820.0, kCk1 = 25.0e-6;
    static constexpr double kRa = 100000.0, kCc = 0.1e-6;
    static constexpr double kPot = 1.0e6, kBright = 500.0e-12, kToneCap = 0.005e-6;
    static constexpr double kRk2 = 1500.0, kCk2 = 25.0e-6, kCpi = 0.02e-6;
    static constexpr double kPiLeak = 1.0e6, kPiRk = 1500.0, kPiTail = 56000.0, kPiRa = 56000.0;
    static constexpr double kCout = 0.1e-6, kRg = 220000.0, kStopper = 1500.0;
    static constexpr double kGridK = 1.0e-3;     // A/V^2, 6V6 grid law (Tube6V6GT note)
    static constexpr double kRg0 = 1000.0;       // triode grid law v^2 / Rg0

    struct Output {
        double gridPin1 = 0, gridPin2 = 0;        // 6V6 grid pins (behind the stoppers)
        double gridCurrent1 = 0, gridCurrent2 = 0;
        double u1 = 0, u2 = 0;
        double v1aPlate = 0, v1bPlate = 0, v1Cathode = 0;
        double v2aGrid = 0, v2aPlate = 0, v2aCathode = 0;
        double piGrid = 0, piPlate = 0, piCathode = 0, piJunction = 0;
        double supplyCurrent = 0;                 // drawn from B+3
    };

    Tweed5E3Network() noexcept
        : v1_(&wdf::TriodeTableC1::shared(wdf::data_sheet_12ay7::table)),
          v2_(&wdf::TriodeTableC1::shared(wdf::data_sheet_12ax7::table)) { build(); }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); build(); }

    /// Bright and Normal volumes and Tone, rotation 0..1 (clockwise = louder / brighter).
    /// Each change rebuilds the network inverse (18 x 18); unchanged values are skipped.
    void setBrightVolume(double v) noexcept { v = std::clamp(v, 0.0, 1.0); if (v != bright_) { bright_ = v; build(); } }
    void setNormalVolume(double v) noexcept { v = std::clamp(v, 0.0, 1.0); if (v != normal_) { normal_ = v; build(); } }
    void setTone(double v) noexcept { v = std::clamp(v, 0.0, 1.0); if (v != tone_) { tone_ = v; build(); } }
    void setInputJack(int jack) noexcept { jack_ = std::clamp(jack, 0, 4); }
    [[nodiscard]] double getBrightVolume() const noexcept { return bright_; }
    [[nodiscard]] double getNormalVolume() const noexcept { return normal_; }
    [[nodiscard]] double getTone() const noexcept { return tone_; }
    [[nodiscard]] int getInputJack() const noexcept { return jack_; }

    /// DC operating point at the B+3 voltage and the 6V6 cathode voltage.
    void resetToOperatingPoint(double vB3, double vk6v6) noexcept {
        buildMatrix(true);
        std::array<double, N> b{};
        addSources(b, 0.0, vB3);
        std::array<double, P> i{};
        i[0] = i[2] = 1.1e-3; i[4] = 0.85e-3; i[6] = 0.85e-3;
        std::array<double, N> v{};
        solve(b, vk6v6, i, v, 200);
        v_ = v; ports_ = i; portsPrev_ = i;
        for (int c = 0; c < NC; ++c) { capV_[c] = capV2_[c] = nodeV(v, capA_[c]) - nodeV(v, capB_[c]); }
        buildMatrix(false);
        last_ = makeOutput(v, i, vB3, vk6v6);
    }

    /// One sample. vIn: input-jack voltage (V); vB3: preamp supply node (V); vk6v6: 6V6 cathode (V).
    const Output& process(double vIn, double vB3, double vk6v6) noexcept {
        std::array<double, N> b{};
        addSources(b, vIn, vB3);
        for (int c = 0; c < NC; ++c) {
            // BDF2: i = C fs (1.5 v - 2 v[n-1] + 0.5 v[n-2]).
            const double Jc = capC_[c] * rate_ * (2.0 * capV_[c] - 0.5 * capV2_[c]);
            if (capA_[c] >= 0) b[capA_[c]] += Jc;
            if (capB_[c] >= 0) b[capB_[c]] -= Jc;
        }
        std::array<double, P> i{};
        for (int p = 0; p < P; ++p) i[p] = 2.0 * ports_[p] - portsPrev_[p];
        portsPrev_ = ports_;
        std::array<double, N> v{};
        solve(b, vk6v6, i, v, kMaxIterations);
        for (int c = 0; c < NC; ++c) {
            const double vc = nodeV(v, capA_[c]) - nodeV(v, capB_[c]);
            capV2_[c] = capV_[c];
            capV_[c] = vc;
        }
        v_ = v; ports_ = i;
        last_ = makeOutput(v, i, vB3, vk6v6);
        return last_;
    }

    [[nodiscard]] const Output& last() const noexcept { return last_; }
    [[nodiscard]] double node(int n) const noexcept { return v_[n]; }
    [[nodiscard]] int lastIterations() const noexcept { return iterations_; }
    [[nodiscard]] bool lastConverged() const noexcept { return converged_; }

    struct GridResult { double vgk = 0, ig = 0, dIg_du = 0; };
    /// 6V6 grid behind its stopper: u = node voltage - cathode; ig = k vg^2, vg = u - rs ig.
    [[nodiscard]] static GridResult gridThroughStopper(double u) noexcept {
        GridResult g;
        if (u <= 0.0) { g.vgk = u; return g; }
        const double a = kStopper * kGridK;
        const double root = std::sqrt(1.0 + 4.0 * a * u);
        const double vg = (root - 1.0) / (2.0 * a);
        g.vgk = vg;
        g.ig = kGridK * vg * vg;
        g.dIg_du = 2.0 * kGridK * vg / root;
        return g;
    }

private:
    static constexpr int kMaxIterations = 60;

    static double nodeV(const std::array<double, N>& v, int n) noexcept { return n < 0 ? 0.0 : v[n]; }

    void addSources(std::array<double, N>& b, double vIn, double vB3) const noexcept {
        // Jack routing: scale of the jack voltage at the Normal (A) and Bright (B) grids.
        double sA = 0.0, sB = 0.0;
        switch (jack_) {
            case 0: sB = 1.0; break;
            case 1: sA = 1.0; break;
            case 2: sA = sB = 1.0; break;
            case 3: sB = 0.5; break;
            default: sA = 0.5; break;
        }
        b[GA] += sA * vIn / kRin;
        b[GB] += sB * vIn / kRin;
        b[PA] += vB3 / kRa;
        b[PB] += vB3 / kRa;
        b[P2] += vB3 / kRa;
        b[PP] += vB3 / kPiRa;
    }

    void build() noexcept { buildMatrix(false); }

    void buildMatrix(bool dc) noexcept {
        double G[N][N] = {};
        auto stamp = [&](int a, int b, double g) {
            if (a >= 0) G[a][a] += g;
            if (b >= 0) G[b][b] += g;
            if (a >= 0 && b >= 0) { G[a][b] -= g; G[b][a] -= g; }
        };
        auto pot = [](double x) { return std::clamp(pedals::taper::audio(x), 1.0e-4, 1.0 - 1.0e-4); };
        stamp(GA, -1, 1.0 / kRin);
        stamp(GB, -1, 1.0 / kRin);
        stamp(K1, -1, 1.0 / kRk1);
        stamp(PA, -1, 1.0 / kRa);          // to B+3 (Norton)
        stamp(PB, -1, 1.0 / kRa);
        const double aN = pot(normal_), aB = pot(bright_), t = pot(tone_);
        stamp(WN, G2, 1.0 / ((1.0 - aN) * kPot));
        stamp(WN, -1, 1.0 / (aN * kPot));
        stamp(WB, G2, 1.0 / ((1.0 - aB) * kPot));
        stamp(WB, -1, 1.0 / (aB * kPot));
        stamp(T, G2, 1.0 / ((1.0 - t) * kPot));
        stamp(G2, TB, 1.0 / (t * kPot));
        stamp(K2, -1, 1.0 / kRk2);
        stamp(P2, -1, 1.0 / kRa);          // to B+3 (Norton)
        stamp(GP, J, 1.0 / kPiLeak);
        stamp(KP, J, 1.0 / kPiRk);
        stamp(J, -1, 1.0 / kPiTail);
        stamp(PP, -1, 1.0 / kPiRa);        // to B+3 (Norton)
        stamp(U1, -1, 1.0 / kRg);
        stamp(U2, -1, 1.0 / kRg);
        const int a[NC] = {K1, PA, PB, WB, TB, K2, P2, PP, KP,
                           GA, GA, GB, GB, G2, G2, GP, GP};
        const int bn[NC] = {-1, WN, WB, T, -1, -1, GP, U1, U2,
                            K1, PA, K1, PB, K2, P2, KP, PP};
        const double C[NC] = {kCk1, kCc, kCc, kBright, kToneCap, kCk2, kCpi, kCout, kCout,
                              1.3e-12, 1.3e-12, 1.3e-12, 1.3e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12};
        for (int c = 0; c < NC; ++c) {
            capA_[c] = a[c]; capB_[c] = bn[c];
            capC_[c] = C[c];
            gc_[c] = dc ? 0.0 : 1.5 * C[c] * rate_;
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
        for (int r = 0; r < N; ++r) for (int p = 0; p < P; ++p)
            Rn_[r][p] = (kPortB[p] >= 0 ? R_[r][kPortB[p]] : 0.0) - R_[r][kPortA[p]];
        for (int p = 0; p < P; ++p)
            for (int q = 0; q < P; ++q)
                Kc_[q][p] = Rn_[kCtrlA[q]][p] - (kCtrlB[q] >= 0 ? Rn_[kCtrlB[q]][p] : 0.0);
    }

    // Ports: 0/1 V1a anode/grid, 2/3 V1b, 4/5 V2A, 6/7 V2B, 8/9 6V6 grids (through the stoppers).
    static constexpr int kPortA[P] = {PA, GA, PB, GB, P2, G2, PP, GP, U1, U2};
    static constexpr int kPortB[P] = {K1, K1, K1, K1, K2, K2, KP, KP, -1, -1};
    // Controlling voltages: c0 = GA-K1, c1 = PA-K1, c2 = GB-K1, c3 = PB-K1, c4 = G2-K2,
    // c5 = P2-K2, c6 = GP-KP, c7 = PP-KP, c8 = U1, c9 = U2.
    static constexpr int kCtrlA[P] = {GA, PA, GB, PB, G2, P2, GP, PP, U1, U2};
    static constexpr int kCtrlB[P] = {K1, K1, K1, K1, K2, K2, KP, KP, -1, -1};

    /// Port currents f(c) and the nonzero entries of df/dc.
    void portCurrents(const double c[P], double vk6, double f[P], double d[P][P]) const noexcept {
        for (int s = 0; s < 4; ++s) {
            const int g = 2 * s, a = 2 * s + 1;
            const double vgk = c[g], vpk = c[a];
            double ia, gm, gp;
            (s < 2 ? v1_ : v2_)->eval(vgk, vpk, ia, gm, gp);
            f[g] = ia; d[g][g] = gm; d[g][a] = gp;                     // anode port (index 2s)
            f[a] = vgk > 0.0 ? vgk * vgk / kRg0 : 0.0;                 // grid port (index 2s+1)
            d[a][g] = vgk > 0.0 ? 2.0 * vgk / kRg0 : 0.0;
            d[a][a] = 0.0;
        }
        for (int s = 0; s < 2; ++s) {
            const auto g = gridThroughStopper(c[8 + s] - vk6);
            f[8 + s] = g.ig;
            d[8 + s][8 + s] = g.dIg_du;
        }
    }

    void solve(const std::array<double, N>& b, double vk6, std::array<double, P>& i,
               std::array<double, N>& v, int maxIt) noexcept {
        std::array<double, N> v0{};
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += R_[r][c] * b[c]; v0[r] = s; }
        double c0[P];
        for (int q = 0; q < P; ++q) c0[q] = v0[kCtrlA[q]] - (kCtrlB[q] >= 0 ? v0[kCtrlB[q]] : 0.0);
        iterations_ = 0;
        converged_ = false;
        double prevStep = 0.0;
        for (int it = 0; it < maxIt; ++it) {
            ++iterations_;
            double c[P];
            for (int r = 0; r < P; ++r) { double s = c0[r]; for (int k = 0; k < P; ++k) s += Kc_[r][k] * i[k]; c[r] = s; }
            double f[P], df[P][P];
            portCurrents(c, vk6, f, df);
            double F[P];
            double norm = 0.0;
            for (int r = 0; r < P; ++r) { F[r] = i[r] - f[r]; norm = std::max(norm, std::abs(F[r])); }
            if (norm < 1.0e-12) { converged_ = true; break; }
            // Grid ports below conduction have zero rows: their update is dx = F
            // (the current goes to zero); only the conducting ports form the dense system.
            bool act[P];
            for (int s = 0; s < 4; ++s) { act[2 * s] = true; act[2 * s + 1] = df[2 * s + 1][2 * s] != 0.0; }
            act[8] = df[8][8] != 0.0;
            act[9] = df[9][9] != 0.0;
            int idx[P], m = 0;
            for (int r = 0; r < P; ++r) if (act[r]) idx[m++] = r;
            // Port index -> control indices: the anode port 2s depends on c[2s], c[2s+1];
            // the grid port 2s+1 on c[2s]; the 6V6 grid ports on themselves.
            auto jRow = [&](int r, int k) -> double {
                double s = 0.0;
                if (r < 8) {
                    const int g = r & ~1;
                    if ((r & 1) == 0) s = df[r][g] * Kc_[g][k] + df[r][g + 1] * Kc_[g + 1][k];
                    else s = df[r][g] * Kc_[g][k];
                } else {
                    s = df[r][r] * Kc_[r][k];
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
                for (int cc = 0; cc < m; ++cc) A[a][cc] = jRow(r, idx[cc]);
            }
            double xa[P];
            solveDense(A, rhs, xa, m);
            for (int a = 0; a < m; ++a) dx[idx[a]] = xa[a];
            double step = 0.0;
            for (int r = 0; r < P; ++r) { i[r] -= dx[r]; step = std::max(step, std::abs(dx[r])); }
            if (step < 1.0e-10) { converged_ = true; break; }
            // Contracting full step: the remaining error is bounded by step r / (1 - r).
            if (it > 0 && step < 0.5 * prevStep) {
                const double r = step / prevStep;
                if (step * r / (1.0 - r) < 1.0e-10) { converged_ = true; break; }
            }
            prevStep = step;
        }
        for (int r = 0; r < N; ++r) { double s = v0[r]; for (int k = 0; k < P; ++k) s += Rn_[r][k] * i[k]; v[r] = s; }
    }

    static void solveDense(double Am[P][P], double b[P], double x[P], int m) noexcept {
        for (int c = 0; c < m; ++c) {
            int p = c; for (int r = c + 1; r < m; ++r) if (std::abs(Am[r][c]) > std::abs(Am[p][c])) p = r;
            if (p != c) { for (int k = 0; k < m; ++k) std::swap(Am[c][k], Am[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / Am[c][c];
            for (int r = c + 1; r < m; ++r) { const double f = Am[r][c] * inv; for (int k = c + 1; k < m; ++k) Am[r][k] -= f * Am[c][k]; b[r] -= f * b[c]; }
        }
        for (int r = m - 1; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < m; ++k) s -= Am[r][k] * x[k]; x[r] = s / Am[r][r]; }
    }

    Output makeOutput(const std::array<double, N>& v, const std::array<double, P>& i, double vB3, double vk6) const noexcept {
        Output o;
        o.u1 = v[U1]; o.u2 = v[U2];
        const auto g1 = gridThroughStopper(v[U1] - vk6);
        const auto g2 = gridThroughStopper(v[U2] - vk6);
        o.gridPin1 = vk6 + g1.vgk; o.gridPin2 = vk6 + g2.vgk;
        o.gridCurrent1 = i[8]; o.gridCurrent2 = i[9];
        o.v1aPlate = v[PA]; o.v1bPlate = v[PB]; o.v1Cathode = v[K1];
        o.v2aGrid = v[G2]; o.v2aPlate = v[P2]; o.v2aCathode = v[K2];
        o.piGrid = v[GP]; o.piPlate = v[PP]; o.piCathode = v[KP]; o.piJunction = v[J];
        o.supplyCurrent = (vB3 - v[PA]) / kRa + (vB3 - v[PB]) / kRa + (vB3 - v[P2]) / kRa + (vB3 - v[PP]) / kPiRa;
        return o;
    }

    const wdf::TriodeTableC1* v1_;   // 12AY7 (V1)
    const wdf::TriodeTableC1* v2_;   // 12AX7 (V2)
    double rate_ = 192000.0;
    double bright_ = 0.5, normal_ = 0.0, tone_ = 0.5;
    int jack_ = 0;
    double R_[N][N] = {};
    double Rn_[N][P] = {};
    double Kc_[P][P] = {};
    int capA_[NC] = {}, capB_[NC] = {};
    double gc_[NC] = {}, capC_[NC] = {}, capV_[NC] = {}, capV2_[NC] = {};
    std::array<double, N> v_{};
    std::array<double, P> ports_{};
    std::array<double, P> portsPrev_{};
    Output last_{};
    int iterations_ = 0;
    bool converged_ = true;
};

} // namespace dsp::circuits::poweramps
