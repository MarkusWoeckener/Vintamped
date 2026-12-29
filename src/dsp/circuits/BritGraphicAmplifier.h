#pragma once

#include "PortSolver.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "poweramps/BritEL34PowerSupply.h"
#include "poweramps/OutputTransformerFluxCore.h"
#include "poweramps/PowerampEL34.h"
#include "dsp/wdf/AnodeStep.h"
#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace dsp::circuits {

/**
 * Complete Brit Graphic 120 '72 electrical path (after the factory drawing "Orange Amplifier
 * Graphic MK II, 120 Watt", 1972; values, sources and assumptions: docs/brit-graphic-reference.md).
 *
 *  - Input 68k / 1M, V1a (220k, 2k2 || 50 uF), Baxandall tone network (BASS and TREBLE 1M log)
 *    straight after the first stage, VOLUME 1M log with 330 pF, V1b (220k, 2k2 || 50 uF).
 *  - F.A.C.: six-position switch that puts 4700, 4700, 2200, 1000 and 330 pF one after the
 *    other in series with the 0.068 uF coupling capacitor.
 *  - V2a (100k || 1000 pF) with the feedback (15k from the 16 ohm tap) and the BOOST pot
 *    (1k linear, wiper over 2 mH + 0.47 uF to ground) in its cathode.
 *  - V2b cathodyne phase inverter, 0.068 uF into 4x EL34 (2k4 grid, 1k screen resistor per
 *    valve, fixed bias from the bias winding), output transformer, voice coil.
 *  - Supply: bridge, 50 uF, choke, 16 uF at the screens, 33k / 16 uF to V2, 33k / 16 uF to V1.
 *
 * Everything from the input to the voice coil, including the feedback loop, is one system
 * solved per sample by Newton. There is no delay in the loop. The cathodyne therefore sees the
 * grid current of the output valves, which loads its two outputs differently.
 *   Linear part: nodal matrix, inverted per control setting. Pots and F.A.C. change it by
 *   rank-one updates (Sherman-Morrison) of the inverse at reference values.
 *   Ports: anode and grid current of the four triodes, grid current of the two EL34 pairs,
 *   feedback current. Anode and screen of the EL34 pairs, transformer and voice coil are
 *   eliminated from the linearised equations in every iteration, so the feedback port only
 *   depends on the two EL34 grid voltages.
 * The supply runs at about 48 kHz with the currents of the previous step; its fastest node
 * (16 uF) moves by millivolts per step.
 */
class BritGraphicAmplifier {
public:
    using Supply = poweramps::BritEL34PowerSupply;
    using Core = poweramps::OutputTransformerFluxCore;

    static constexpr int kFacPositions = 6;
    static constexpr double kValvesPerSide = 2.0;
    static constexpr double kScreenResistor = 1000.0;      // per valve
    static constexpr double kGridStopper = 2400.0;         // per valve
    static constexpr double kFeedbackResistor = 15.0e3;    // from the 16 ohm tap
    static constexpr double kBleeder = 200.0e3;            // 2x 100k across the screen node

    // --- Output transformer (assumptions except the impedance, see the reference doc) ---
    static constexpr double kPrimaryImpedance = 1850.0;    // anode to anode, replacement type OR120A
    static constexpr double kSecondaryImpedance = 8.0;
    static constexpr double kPrimaryInductance = 9.36;     // H
    static constexpr double kRatedPower = 120.0;           // W, < 1 % at 70 Hz
    static constexpr double kCopperHalf = 13.0;            // ohm per primary half
    static constexpr double kSecondaryDCR = 0.11;          // ohm, 8 ohm tap
    static constexpr double kLeakagePrimary = 10.0e-3;     // H, referred to the full primary
    static constexpr double kPrimaryCapacitance = 250.0e-12;
    static constexpr double kCoreLoss = 25.0 * kPrimaryImpedance;

    /// 190-0-190 V winding across the bridge, the centre tap balances the two reservoir halves.
    [[nodiscard]] static Supply::Parameters supplyParameters() noexcept {
        Supply::Parameters p;
        p.bridge = true;
        p.openRms = 380.0;
        p.sourceOhm = 32.43 * (380.0 / 367.8) * (380.0 / 367.8);
        p.mainsHz = 50.0;
        p.cReservoir = 50.0e-6;                // 2x 100 uF in series
        p.chokeH = 5.0; p.chokeOhm = 115.0;
        p.cScreen = 16.0e-6;                   // 2x 32 uF in series
        p.rPI = 33.0e3; p.cPI = 16.0e-6;
        return p;
    }

    /// Bias winding 36-0-36 V, two diodes, 22 uF, 1k, 22 uF, 22k: average minus half the ripple.
    [[nodiscard]] static double biasVoltage() noexcept {
        const double peak = 36.0 * std::sqrt(2.0) - 0.7;
        const double ripple = peak / 23.0e3 / (2.0 * 50.0 * 22.0e-6);
        return -(peak - 0.5 * ripple) * 22.0 / 23.0;
    }

    /// Capacitance between the V1b anode and the switch contact, for position 0 .. 5.
    [[nodiscard]] static double facCapacitance(int position) noexcept {
        static constexpr double chain[5] = {4700e-12, 4700e-12, 2200e-12, 1000e-12, 330e-12};
        double inv = 1.0 / 0.068e-6;
        for (int k = 0; k < std::clamp(position, 0, kFacPositions - 1); ++k) inv += 1.0 / chain[k];
        return 1.0 / inv;
    }

    BritGraphicAmplifier() noexcept : lut_(wdf::makeDataSheet12AX7Params()) {
        knee_ = Core::kneeFromRating(kRatedPower, 70.0, kPrimaryImpedance, kPrimaryInductance, 0.01);
        n_ = std::sqrt(kPrimaryImpedance / kSecondaryImpedance);
        buildTopology();
        (void)idleOperatingPoint();
        prepare(192000.0);
    }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        supplyDiv_ = std::max(1, static_cast<int>(std::lround(rate_ / 48000.0)));
        buildBase();
        reset();
    }

    void reset() noexcept {
        const Idle& dc = idleOperatingPoint();
        supply_ = dc.supply;
        supply_.prepare(rate_ / supplyDiv_);
        rails_ = railsPrev_ = railsNext_ = supply_.getRails();
        loadAcc_ = {}; supplyPhase_ = 0;
        v_ = dc.v;
        i_ = {}; iPrev_ = {};
        for (int t = 0; t < 4; ++t) {
            const Tube& tb = kTubes[t];
            const double vgk = v_[tb.g] - v_[tb.k];
            i_[2 * t] = lut_.lookupIaDouble(vgk, v_[tb.a] - v_[tb.k]);
            i_[2 * t + 1] = gridCurrent(vgk, kTriodeGrid);
        }
        iPrev_ = i_;
        for (int c = 0; c < kCaps; ++c) { capV_[c] = nodeV(caps_[c].a, dc.railC) - nodeV(caps_[c].b, dc.railC); capI_[c] = 0.0; }
        // the BOOST capacitor carries the DC share of the cathode voltage at the wiper
        v_[W2] = boost_ * v_[K2];
        lcV_ = v_[W2]; lcVL_ = lcI_ = 0.0;
        for (int s = 0; s < 2; ++s) { side_[s].ia = dc.ia; side_[s].vs = dc.vs; side_[s].is = dc.is; side_[s].va = dc.plate; }
        vaa_ = 0.0; lam_ = 0.0; iCw_ = 0.0; is_ = 0.0; secondary_ = 0.0;
        last_ = {}; last_.plate = dc.plate; last_.screen = dc.screen;
        failures_ = 0; iterations_ = 0;
        dirty_ = true;
    }

    // --- Original controls (0..1 rotation) and the F.A.C. switch (0 = position 1, full bass) ---
    void setVolume(double x) noexcept { set(volume_, x); }
    void setBass(double x) noexcept { set(bass_, x); }
    void setTreble(double x) noexcept { set(treble_, x); }
    void setBoost(double x) noexcept { set(boost_, x); }
    void setFac(int position) noexcept {
        position = std::clamp(position, 0, kFacPositions - 1);
        if (position != fac_) { fac_ = position; dirty_ = true; }
    }
    [[nodiscard]] double getVolume() const noexcept { return volume_; }
    [[nodiscard]] double getBass() const noexcept { return bass_; }
    [[nodiscard]] double getTreble() const noexcept { return treble_; }
    [[nodiscard]] double getBoost() const noexcept { return boost_; }
    [[nodiscard]] int getFac() const noexcept { return fac_; }
    void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(re, 0.1); le_ = std::max(le, 0.0); }

    /**
     * @param input   input-jack voltage (V, after the plugin's input coupling)
     * @param backEMF speaker motional EMF (V)
     * @return speaker terminal voltage (V)
     */
    float processSample(float input, float backEMF = 0.0f) noexcept {
        if (dirty_) updateControls();
        solve(static_cast<double>(input), static_cast<double>(backEMF));
        stepSupply({kValvesPerSide * (side_[0].ia + side_[1].ia),
                    kValvesPerSide * (side_[0].is + side_[1].is) + rails_.screen / kBleeder, supplyCurrent_});
        return static_cast<float>(secondary_);
    }

    // Nodes (public for tests)
    enum Node : int {
        G1 = 0, K1, P1,                   // V1a
        TN, BT, BW, BB, TT, TW, TB, VW,   // tone network, TW = VOLUME top, VW = V1b grid
        K1B, P1B,                         // V1b
        SEL, G2, K2, W2, P2,              // F.A.C. wiper, V2a, BOOST wiper
        G3, K3, KB, P3,                   // V2b cathodyne, KB = its cathode output
        U1, U2, E1, E2,                   // EL34 bias nodes and grids (pairs)
        VD,                               // V1 supply node
        kNodes
    };

    struct Side { double ia = 0, is = 0, vs = 0, va = 0; };   // per valve
    // Diagnostics
    [[nodiscard]] double nodeVoltage(int n) const noexcept { return v_[n]; }
    [[nodiscard]] double anodeCurrent(int t) const noexcept { return i_[2 * t]; }
    [[nodiscard]] double gridCurrent(int t) const noexcept { return i_[2 * t + 1]; }
    [[nodiscard]] double outputGridCurrent(int s) const noexcept { return i_[8 + s]; }
    [[nodiscard]] double feedbackCurrent() const noexcept { return i_[kFb]; }
    [[nodiscard]] const Side& getSide(int s) const noexcept { return side_[s & 1]; }
    [[nodiscard]] const Supply::Rails& getRails() const noexcept { return rails_; }
    [[nodiscard]] double getPrimaryVoltage() const noexcept { return vaa_; }
    [[nodiscard]] double getFluxLinkage() const noexcept { return lam_; }
    [[nodiscard]] double getKneeFluxLinkage() const noexcept { return knee_; }
    [[nodiscard]] double getSecondary() const noexcept { return secondary_; }
    [[nodiscard]] unsigned getFailures() const noexcept { return failures_; }
    [[nodiscard]] int lastIterations() const noexcept { return iterations_; }

    struct Idle {
        Supply supply;
        std::array<double, 27> v{};
        double plate = 0, screen = 0, railC = 0;      // mains-period averages
        double ia = 0, is = 0, vs = 0, bias = 0;      // per EL34
    };
    /// Idle point of supply, triodes and output valves, iterated to consistency (computed once).
    [[nodiscard]] static const Idle& idleOperatingPoint() noexcept {
        static const Idle p = computeIdle();
        return p;
    }

    /// EL34 law of the Brit Lead output stages (PowerampEL34) in double precision, with the
    /// anode voltage smoothly limited to positive values.
    struct Law { double ia, is, iaG, iaS, iaA, isG, isS, isA; };
    [[nodiscard]] static Law law(double vg, double vs, double va) noexcept {
        using P = poweramps::PowerampEL34;
        constexpr double k0 = P::kScreen0, kd = P::kDivert, mu = P::kMuG1G2, knee = P::kVKnee;
        double ik, dik;
        SpaceTable::instance().eval(vg + vs / mu, ik, dik);
        const double r = std::sqrt(va * va + 0.25), vp = 0.5 * (va + r), dvp = vp / r;
        const double th = std::tanh(vp / knee), dth = (1.0 - th * th) / knee * dvp;
        const double a = (1.0 - k0) * th, s = k0 + (1.0 - k0) * (1.0 - th) * kd;
        const double aA = (1.0 - k0) * dth, sA = -(1.0 - k0) * kd * dth;
        return {ik * a, ik * s, dik * a, dik * a / mu, ik * aA, dik * s, dik * s / mu, ik * sA};
    }
    /// Space current Ik(E) of the PowerampEL34 law.
    static void spaceCurrentExact(double e, double& ik, double& dik) noexcept {
        using P = poweramps::PowerampEL34;
        constexpr double vt = P::kVt, beta = P::kBeta, g = P::kGk;
        const double z = e / vt;
        const double E = z > 40.0 ? e : vt * std::log1p(std::exp(z));
        const double dE = z > 40.0 ? 1.0 : 1.0 / (1.0 + std::exp(-z));
        const double sq = std::sqrt(E), den = 1.0 + beta * E;
        ik = g * E * sq / den;
        dik = g * sq * (1.5 + 0.5 * beta * E) / (den * den) * dE;
    }
    /// Cubic Hermite table of the space current; exact values outside its range.
    class SpaceTable {
    public:
        static constexpr double kLo = -80.0, kHi = 120.0, kStep = 0.125;
        static const SpaceTable& instance() noexcept { static const SpaceTable t; return t; }
        void eval(double e, double& ik, double& dik) const noexcept {
            const double x = (e - kLo) * (1.0 / kStep);
            if (!(x >= 0.0) || x >= kN - 1) { spaceCurrentExact(std::max(e, -300.0), ik, dik); return; }
            const int j = static_cast<int>(x);
            const double t = x - j;
            const auto& c = c_[static_cast<std::size_t>(j)];
            ik = c[0] + t * (c[1] + t * (c[2] + t * c[3]));
            dik = (c[1] + t * (2.0 * c[2] + 3.0 * t * c[3])) * (1.0 / kStep);
        }
    private:
        static constexpr int kN = static_cast<int>((kHi - kLo) / kStep) + 1;
        SpaceTable() : c_(kN) {
            for (int j = 0; j < kN; ++j) {
                double a, da, b, db;
                spaceCurrentExact(kLo + j * kStep, a, da);
                spaceCurrentExact(kLo + (j + 1) * kStep, b, db);
                da *= kStep; db *= kStep;
                c_[static_cast<std::size_t>(j)] = {a, da, 3.0 * (b - a) - 2.0 * da - db, 2.0 * (a - b) + da + db};
            }
        }
        std::vector<std::array<double, 4>> c_;
    };

private:
    static constexpr int kPorts = 11, kFb = 10, kControls = 10, kCaps = 24, kMaxIterations = 25;
    static constexpr int kRail = -2;                       // capacitor end on the V2 supply rail
    static constexpr double kTriodeGrid = 1000.0;          // square-law grid current, V^2/A
    static constexpr double kPairGrid = 500.0;             // two EL34 grids in parallel
    static constexpr double kInductor = 2.0e-3, kInductorDCR = 8.0, kInductorCap = 0.47e-6;
    static constexpr double kCga = 1.6e-12;                // ECC83 anode-grid capacitance
    static constexpr double kCgk = 1.6e-12;                // ECC83 grid-cathode capacitance
    static constexpr double kEL34In = 2.0 * (15.2e-12 + 1.1e-12 * 21.0); // two valves, Miller at gain 20

    struct Tube { int g, k, a; };
    static constexpr Tube kTubes[4] = {{G1, K1, P1}, {VW, K1B, P1B}, {G2, K2, P2}, {G3, K3, P3}};
    struct Cap { int a = -1, b = -1; double c = 0.0; };
    struct Element { int a, b; };
    using Matrix = ColumnMatrix<kNodes, kNodes>;
    static constexpr int NP = Matrix::kPadded, PW = PortSolver<kPorts>::W;
    static_assert(PW >= kControls);

    static double gridCurrent(double v, double r) noexcept { return v > 0.0 ? v * v / r : 0.0; }
    double nodeV(int n, double rail) const noexcept { return n == kRail ? rail : n < 0 ? 0.0 : v_[n]; }

    void set(double& slot, double x) noexcept {
        x = std::clamp(x, 0.0, 1.0);
        if (x != slot) { slot = x; dirty_ = true; }
    }

    void buildTopology() noexcept {
        caps_ = {{{K1, -1, 50.0e-6}, {P1, TN, 0.068e-6}, {BT, BW, 2200.0e-12}, {BW, BB, 0.022e-6},
                  {TN, TT, 1500.0e-12}, {TB, -1, 0.01e-6}, {TW, VW, 330.0e-12}, {K1B, -1, 50.0e-6},
                  {P1B, SEL, 0.068e-6}, {VD, -1, 16.0e-6}, {P2, kRail, 1000.0e-12}, {P2, G3, 0.068e-6},
                  {P3, U1, 0.068e-6}, {KB, U2, 0.068e-6}, {VW, P1B, kCga}, {G2, P2, kCga},
                  {G3, P3, kCga}, {U1, -1, kEL34In}, {U2, -1, kEL34In}, {G1, P1, kCga},
                  {G1, K1, kCgk}, {VW, K1B, kCgk}, {G2, K2, kCgk}, {G3, K3, kCgk}}};
    }
    static constexpr int kFacCap = 8;

    template <class M>
    static void stamp(M& G, int a, int b, double g) noexcept {
        if (a >= 0) G[a][a] += g;
        if (b >= 0) G[b][b] += g;
        if (a >= 0 && b >= 0) { G[a][b] -= g; G[b][a] -= g; }
    }
    using Dense = std::array<std::array<double, kNodes>, kNodes>;

    /// Variable conductances: the two sections of each pot.
    static constexpr Element kVariable[8] = {{BT, BW}, {BW, BB}, {TT, TW}, {TW, TB}, {TW, VW}, {VW, -1}, {K2, W2}, {W2, -1}};
    static constexpr double kReference[8] = {2e-6, 2e-6, 2e-6, 2e-6, 2e-6, 2e-6, 2e-3, 2e-3};
    void variableConductances(double (&g)[8]) const noexcept {
        auto sect = [](double r) { return 1.0 / std::max(r, 1.0); };
        using pedals::taper::audio;
        const double b = audio(bass_), t = audio(treble_), v = audio(volume_);
        g[0] = sect((1.0 - b) * 1.0e6); g[1] = sect(b * 1.0e6);
        g[2] = sect((1.0 - t) * 1.0e6); g[3] = sect(t * 1.0e6);
        g[4] = sect((1.0 - v) * 1.0e6); g[5] = sect(v * 1.0e6);
        g[6] = sect((1.0 - boost_) * 1.0e3); g[7] = sect(boost_ * 1.0e3);
    }

    static void fixedResistors(Dense& G) noexcept {
        auto R = [&](int a, int b, double r) { stamp(G, a, b, 1.0 / r); };
        R(G1, -1, 68.0e3); R(G1, -1, 1.0e6);
        R(K1, -1, 2.2e3); R(P1, VD, 220.0e3);
        R(TN, BT, 100.0e3); R(BB, -1, 22.0e3); R(BW, TW, 100.0e3);
        R(K1B, -1, 2.2e3); R(P1B, VD, 220.0e3);
        R(SEL, G2, 100.0e3); R(G2, -1, 220.0e3);
        R(K2, -1, 15.0e3); R(K2, -1, kFeedbackResistor); R(P2, -1, 100.0e3);
        R(G3, KB, 1.0e6); R(K3, KB, 1.5e3); R(KB, -1, 100.0e3); R(P3, -1, 100.0e3);
        R(U1, -1, 220.0e3); R(U2, -1, 220.0e3);
        R(U1, E1, 0.5 * kGridStopper); R(U2, E2, 0.5 * kGridStopper);
        R(VD, -1, 33.0e3);
    }

    static void invert(Dense& A, Matrix& out) noexcept {
        Dense I{};
        for (int r = 0; r < kNodes; ++r) I[r][r] = 1.0;
        for (int c = 0; c < kNodes; ++c) {
            int p = c;
            for (int r = c + 1; r < kNodes; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            std::swap(A[c], A[p]); std::swap(I[c], I[p]);
            const double inv = 1.0 / A[c][c];
            for (int k = 0; k < kNodes; ++k) { A[c][k] *= inv; I[c][k] *= inv; }
            for (int r = 0; r < kNodes; ++r) if (r != c && A[r][c] != 0.0) {
                const double f = A[r][c];
                for (int k = 0; k < kNodes; ++k) { A[r][k] -= f * A[c][k]; I[r][k] -= f * I[c][k]; }
            }
        }
        for (int r = 0; r < kNodes; ++r) for (int c = 0; c < kNodes; ++c) out(r, c) = I[r][c];
    }

    /// Inverse at the reference pot positions and F.A.C. position 1 (not real-time critical).
    void buildBase() noexcept {
        Dense G{};
        fixedResistors(G);
        for (int k = 0; k < 8; ++k) stamp(G, kVariable[k].a, kVariable[k].b, kReference[k]);
        caps_[kFacCap].c = facCapacitance(0);   // updateControls() applies the selected position
        for (int c = 0; c < kCaps; ++c) {
            gc_[c] = 2.0 * caps_[c].c * rate_;
            stamp(G, caps_[c].a == kRail ? -1 : caps_[c].a, caps_[c].b == kRail ? -1 : caps_[c].b, gc_[c]);
        }
        // BOOST: 2 mH (with its winding resistance) and 0.47 uF in series, trapezoidal
        lcRL_ = 2.0 * kInductor * rate_;
        lcRC_ = 1.0 / (2.0 * kInductorCap * rate_);
        gLC_ = 1.0 / (lcRL_ + lcRC_ + kInductorDCR);
        stamp(G, W2, -1, gLC_);
        invert(G, base_);
        dirty_ = true;
    }

    /// R <- (R^-1 + dg e e^T)^-1 for a conductance dg between nodes a and b.
    static void updateInverse(Matrix& R, int a, int b, double dg) noexcept {
        if (dg == 0.0) return;
        alignas(32) double u[NP];
        for (int r = 0; r < NP; ++r) u[r] = R.column[a][r] - (b >= 0 ? R.column[b][r] : 0.0);
        const double f = dg / (1.0 + dg * (u[a] - (b >= 0 ? u[b] : 0.0)));
        for (int c = 0; c < kNodes; ++c) {
            const double s = f * u[c];
            for (int r = 0; r < NP; ++r) R.column[c][r] -= s * u[r];
        }
    }

    void updateControls() noexcept {
        R_ = base_;
        double g[8];
        variableConductances(g);
        for (int k = 0; k < 8; ++k) updateInverse(R_, kVariable[k].a, kVariable[k].b, g[k] - kReference[k]);
        caps_[kFacCap].c = facCapacitance(fac_);
        const double gFac = 2.0 * caps_[kFacCap].c * rate_;
        updateInverse(R_, P1B, SEL, gFac - 2.0 * facCapacitance(0) * rate_);
        gc_[kFacCap] = gFac;
        updatePorts();
        dirty_ = false;
    }

    void updatePorts() noexcept {
        for (int r = 0; r < NP; ++r) {
            for (int t = 0; t < 4; ++t) {
                Rn_.column[2 * t][r] = R_.column[kTubes[t].k][r] - R_.column[kTubes[t].a][r];
                Rn_.column[2 * t + 1][r] = R_.column[kTubes[t].k][r] - R_.column[kTubes[t].g][r];
            }
            Rn_.column[8][r] = -R_.column[E1][r];
            Rn_.column[9][r] = -R_.column[E2][r];
            Rn_.column[kFb][r] = R_.column[K2][r];
        }
        for (int p = 0; p < kPorts; ++p) {
            for (int t = 0; t < 4; ++t) {
                Kc_[2 * t][p] = Rn_(kTubes[t].g, p) - Rn_(kTubes[t].k, p);
                Kc_[2 * t + 1][p] = Rn_(kTubes[t].a, p) - Rn_(kTubes[t].k, p);
            }
            Kc_[8][p] = Rn_(E1, p);
            Kc_[9][p] = Rn_(E2, p);
        }
        for (int c = 0; c < kControls; ++c) for (int p = 0; p < kPorts; ++p) KcT_(c, p) = Kc_[c][p];
    }

    /// Linearised output stage around the present estimate: V = V0 + bV . dvg, and per side
    /// ia = ia0 + iaG dvg + iaV dV, vs = vs0 + sG dvg + sV dV.
    struct Output { double V0 = 0, b[2]{}, ia0[2]{}, iaG[2]{}, iaV[2]{}, s0[2]{}, sG[2]{}, sV[2]{}; };

    /// Sources and companion coefficients of transformer and voice coil for one sample.
    struct Drive { double plate = 0, screen = 0, hL = 0, gL = 1, gCw = 0, jCw = 0, zl = 1, e = 0, zt = 0, tHist = 0; };
    /// Iterate: port currents, anode-to-anode voltage, output valves.
    struct Point { alignas(32) double i[PW] = {}; double V = 0; Side sd[2]; };
    static constexpr double kTap = 1.4142135623730951 / kFeedbackResistor;   // 16 ohm tap from the 8 ohm tap

    void solve(double vin, double emf) noexcept {
        const double railC = rails_.pi, plate = rails_.raw, screen = rails_.screen;
        alignas(32) double b[NP] = {};
        b[G1] = vin / 68.0e3;
        b[VD] = railC / 33.0e3;
        b[P2] = b[P3] = railC / 100.0e3;
        b[U1] = b[U2] = idleOperatingPoint().bias / 220.0e3;
        for (int c = 0; c < kCaps; ++c) {
            double J = gc_[c] * capV_[c] + capI_[c];
            if (caps_[c].b == kRail) J += gc_[c] * railC;
            b[caps_[c].a] += J;
            if (caps_[c].b >= 0) b[caps_[c].b] -= J;
        }
        // series L-C branch: v = (RL + RC + r) i + e with e from the states
        const double lcE = lcV_ + lcRC_ * lcI_ - (lcRL_ * lcI_ + lcVL_);
        b[W2] += gLC_ * lcE;

        alignas(32) double v0[NP];
        alignas(32) static constexpr double kZero[NP] = {};
        R_.multiplyAdd(kZero, b, v0);
        alignas(32) double c0[ControlMatrix::kPadded] = {};
        for (int t = 0; t < 4; ++t) {
            c0[2 * t] = v0[kTubes[t].g] - v0[kTubes[t].k];
            c0[2 * t + 1] = v0[kTubes[t].a] - v0[kTubes[t].k];
        }
        c0[8] = v0[E1]; c0[9] = v0[E2];

        // transformer and voice coil: is = (V / n + e) / zl, terminal voltage zt is + tHist
        const double fs = rate_, gL = 2.0 * fs;
        const double lks = kLeakagePrimary / (n_ * n_);
        Drive h;
        h.plate = plate; h.screen = screen;
        h.gL = gL; h.hL = lam_ + vaa_ / gL;
        h.gCw = gL * kPrimaryCapacitance; h.jCw = h.gCw * vaa_ + iCw_;
        h.zl = kSecondaryDCR + re_ + (lks + le_) * fs; h.e = (lks + le_) * fs * is_ - emf;
        h.zt = re_ + le_ * fs; h.tHist = emf - le_ * fs * is_;

        Point p;
        for (int k = 0; k < kPorts; ++k) p.i[k] = 2.0 * i_[k] - iPrev_[k];
        p.V = vaa_; p.sd[0] = side_[0]; p.sd[1] = side_[1];
        iterations_ = 0;
        if (!iterate(c0, h, p, kMaxIterations) && !follow(c0, h, p)) ++failures_;
        iPrev_ = i_;
        const double* i = p.i;
        const double V = p.V;
        const Side (&sd)[2] = p.sd;

        // --- commit ---
        alignas(32) double v[NP];
        Rn_.multiplyAdd(v0, i, v);
        for (int k = 0; k < kNodes; ++k) v_[k] = v[k];
        for (int p = 0; p < kPorts; ++p) i_[p] = i[p];
        for (int k = 0; k < kCaps; ++k) {
            const double vc = v_[caps_[k].a] - nodeV(caps_[k].b, railC);
            capI_[k] = gc_[k] * (vc - capV_[k]) - capI_[k];
            capV_[k] = vc;
        }
        const double iLC = gLC_ * (v_[W2] - lcE);
        lcV_ += lcRC_ * (iLC + lcI_);
        lcVL_ = lcRL_ * (iLC - lcI_) - lcVL_;
        lcI_ = iLC;
        lam_ = h.hL + V / gL;
        iCw_ = h.gCw * V - h.jCw;
        is_ = (V / n_ + h.e) / h.zl;
        secondary_ = h.zt * is_ + h.tHist;
        vaa_ = V; last_ = h;
        for (int s = 0; s < 2; ++s) {
            side_[s] = sd[s];
            side_[s].is = (screen - sd[s].vs) / kScreenResistor;
            side_[s].va = plate - kValvesPerSide * kCopperHalf * sd[s].ia - (s == 0 ? 0.5 : -0.5) * V;
        }
        supplyCurrent_ = (railC - v_[VD]) / 33.0e3 + (2.0 * railC - v_[P2] - v_[P3]) / 100.0e3 - capI_[10];
    }

    /// Newton iteration of the whole network from the estimate p; false if it does not settle.
    bool iterate(const double* c0, const Drive& h, Point& p, int limit) noexcept {
        double entry[4];
        for (double& e : entry) e = wdf::kAnodeEntry;
        alignas(32) double lin[ControlMatrix::kPadded], c[ControlMatrix::kPadded];
        KcT_.multiplyAdd(c0, p.i, lin);
        for (int k = 0; k < ControlMatrix::kPadded; ++k) c[k] = lin[k];
        const double tapV = kTap * h.zt / (n_ * h.zl);
        bool limited = false;
        for (int it = 0; it < limit; ++it) {
            ++iterations_;
            double f[kPorts], d[kPorts][2] = {}, F[kPorts], dx[kPorts];
            for (int t = 0; t < 4; t += 2) {
                const double vg[2] = {c[2 * t], c[2 * t + 2]}, vp[2] = {c[2 * t + 1], c[2 * t + 3]};
                double ia[2], gm[2], gp[2];
                lut_.lookupPair(vg, vp, ia, gm, gp);
                for (int q = 0; q < 2; ++q) {
                    const int k = 2 * (t + q);
                    f[k] = ia[q]; d[k][0] = gm[q]; d[k][1] = gp[q];
                    f[k + 1] = gridCurrent(vg[q], kTriodeGrid);
                    d[k + 1][0] = vg[q] > 0.0 ? 2.0 * vg[q] / kTriodeGrid : 0.0;
                }
            }
            for (int s = 0; s < 2; ++s) {
                f[8 + s] = gridCurrent(c[8 + s], kPairGrid);
                d[8 + s][0] = c[8 + s] > 0.0 ? 2.0 * c[8 + s] / kPairGrid : 0.0;
            }
            // Settle the output stage at the present grid voltages when the last step was large,
            // so that the feedback port follows its real, saturating characteristic.
            Output o = linearise(c[8], c[9], h, p);
            for (int k = 0; k < 16 && std::abs(o.V0 - p.V) > 1.0; ++k) {
                advance(o, 0.0, 0.0, k < 6 ? 400.0 : 60.0, h.screen, p);
                o = linearise(c[8], c[9], h, p);
            }
            f[kFb] = tapV * (o.V0 + n_ * h.e) + kTap * h.tHist;
            d[kFb][0] = tapV * o.b[0]; d[kFb][1] = tapV * o.b[1];
            for (int k = 0; k < kPorts; ++k) F[k] = p.i[k] - f[k];
            if (limited) for (int t = 0; t < 4; ++t) F[2 * t] -= d[2 * t][1] * (lin[2 * t + 1] - c[2 * t + 1]);
            PortSolver<kPorts>::solve(Kc_, kFirst, d, F, dx);
            double step = 0.0;
            for (int k = 0; k < kPorts; ++k) { step = std::max(step, std::abs(dx[k])); p.i[k] -= dx[k]; }
            const double g0 = c[8], g1 = c[9];
            const bool wasLimited = limited;
            KcT_.multiplyAdd(c0, p.i, lin);
            limited = false;
            for (int t = 0; t < 4; ++t) {
                c[2 * t] = lin[2 * t];
                c[2 * t + 1] = wdf::limitAnodeStep(c[2 * t + 1], lin[2 * t + 1], entry[t]);
                limited = limited || c[2 * t + 1] != lin[2 * t + 1];
            }
            c[8] = lin[8]; c[9] = lin[9];
            const double err = advance(o, c[8] - g0, c[9] - g1, 400.0, h.screen, p);
            if (step < 1.0e-9 && err < 1.0e-5 && !limited && !wasLimited) return true;
        }
        return false;
    }

    /// Fallback for steps Newton does not take at once: moves the sources from the last sample,
    /// whose solution is known, to the present one in ever smaller parts.
    bool follow(const double* c1, const Drive& h1, Point& p) noexcept {
        alignas(32) double c0[ControlMatrix::kPadded] = {}, c[ControlMatrix::kPadded] = {};
        for (int t = 0; t < 4; ++t) {
            c0[2 * t] = v_[kTubes[t].g] - v_[kTubes[t].k];
            c0[2 * t + 1] = v_[kTubes[t].a] - v_[kTubes[t].k];
        }
        c0[8] = v_[E1]; c0[9] = v_[E2];
        for (int k = 0; k < kControls; ++k) for (int j = 0; j < kPorts; ++j) c0[k] -= Kc_[k][j] * i_[j];
        Point good;
        for (int k = 0; k < kPorts; ++k) good.i[k] = i_[k];
        good.V = vaa_; good.sd[0] = side_[0]; good.sd[1] = side_[1];
        double at = 0.0, part = 0.25;
        for (int n = 0; n < 40; ++n) {
            const double x = std::min(1.0, at + part);
            for (int k = 0; k < kControls; ++k) c[k] = c0[k] + x * (c1[k] - c0[k]);
            Drive h = h1;
            auto mix = [x](double a, double b) { return a + x * (b - a); };
            h.plate = mix(last_.plate, h1.plate); h.screen = mix(last_.screen, h1.screen);
            h.hL = mix(last_.hL, h1.hL); h.jCw = mix(last_.jCw, h1.jCw);
            h.e = mix(last_.e, h1.e); h.tHist = mix(last_.tHist, h1.tHist);
            p = good;
            if (iterate(c, h, p, 15)) {
                if (x >= 1.0) return true;
                good = p; at = x; part *= 1.5;
            } else {
                part *= 0.25;
            }
        }
        return false;
    }

    /// Moves V, anode currents and screens along the linearisation; returns the largest change.
    static double advance(const Output& o, double dg0, double dg1, double limit, double screen, Point& p) noexcept {
        const double dg[2] = {dg0, dg1};
        const double want = o.V0 + o.b[0] * dg0 + o.b[1] * dg1;
        const double dV = std::clamp(want - p.V, -limit, limit);
        double err = std::abs(want - p.V);
        for (int s = 0; s < 2; ++s) {
            const double ia = std::max(o.ia0[s] + o.iaG[s] * dg[s] + o.iaV[s] * dV, 0.0);
            const double vs = std::clamp(o.s0[s] + o.sG[s] * dg[s] + o.sV[s] * dV, 1.0, screen);
            err = std::max({err, std::abs(vs - p.sd[s].vs), 1.0e3 * std::abs(ia - p.sd[s].ia)});
            p.sd[s].ia = ia; p.sd[s].vs = vs;
        }
        p.V += dV;
        return err;
    }

    Output linearise(double g0, double g1, const Drive& h, const Point& p) const noexcept {
        Output o;
        const double vg[2] = {g0, g1}, V = p.V;
        constexpr double Rc = kValvesPerSide * kCopperHalf, Rs = kScreenResistor;
        for (int s = 0; s < 2; ++s) {
            const double sign = s == 0 ? -0.5 : 0.5;
            const double ia = p.sd[s].ia, vs = p.sd[s].vs, va = h.plate - Rc * ia + sign * V;
            const Law l = law(vg[s], vs, va);
            // r1 = ia - Ia(vg, vs, va), r2 = vs - screen + Rs Is(vg, vs, va)
            const double r1 = ia - l.ia, r2 = vs - h.screen + Rs * l.is;
            const double j11 = 1.0 + Rc * l.iaA, j12 = -l.iaS, j21 = -Rs * Rc * l.isA, j22 = 1.0 + Rs * l.isS;
            const double inv = 1.0 / (j11 * j22 - j12 * j21);
            auto step = [&](double a, double b, double& x, double& y) { x = inv * (j22 * a - j12 * b); y = inv * (j11 * b - j21 * a); };
            double dIa, dS;
            step(-r1, -r2, dIa, dS);
            o.ia0[s] = ia + dIa; o.s0[s] = vs + dS;
            step(l.iaG, -Rs * l.isG, o.iaG[s], o.sG[s]);
            step(sign * l.iaA, -Rs * sign * l.isA, o.iaV[s], o.sV[s]);
        }
        const double lam = h.hL + V / h.gL, x8 = Core::pow8(lam / knee_);
        const double iM = lam * (1.0 + x8) / kPrimaryInductance, diM = (1.0 + 9.0 * x8) / kPrimaryInductance / h.gL;
        constexpr double half = 0.5 * kValvesPerSide, gCore = 1.0 / kCoreLoss;
        const double r = half * (o.ia0[0] - o.ia0[1]) - iM - (h.gCw * V - h.jCw) - gCore * V - (V / n_ + h.e) / (h.zl * n_);
        const double slope = diM + h.gCw + gCore + 1.0 / (h.zl * n_ * n_) - half * (o.iaV[0] - o.iaV[1]);
        o.V0 = V + r / slope;
        o.b[0] = half * o.iaG[0] / slope;
        o.b[1] = -half * o.iaG[1] / slope;
        return o;
    }

    void stepSupply(const Supply::Loads& l) noexcept {
        loadAcc_.plate += l.plate; loadAcc_.screen += l.screen; loadAcc_.pi += l.pi;
        if (++supplyPhase_ >= supplyDiv_) {
            const double k = 1.0 / supplyDiv_;
            railsPrev_ = railsNext_;
            railsNext_ = supply_.process({loadAcc_.plate * k, loadAcc_.screen * k, loadAcc_.pi * k});
            loadAcc_ = {};
            supplyPhase_ = 0;
        }
        const double f = static_cast<double>(supplyPhase_ + 1) / supplyDiv_;
        auto lerp = [f](double a, double b) { return a + f * (b - a); };
        rails_.raw = lerp(railsPrev_.raw, railsNext_.raw);
        rails_.screen = lerp(railsPrev_.screen, railsNext_.screen);
        rails_.pi = lerp(railsPrev_.pi, railsNext_.pi);
        rails_.chokeCurrent = railsNext_.chokeCurrent;
        rails_.rectifierCurrent = railsNext_.rectifierCurrent;
    }

    /// One triode with anode resistance ra from vb and total cathode resistance rk, no grid current.
    static double triodeIdle(const wdf::Triode2DLUT& lut, double vb, double ra, double rkBias, double rkTotal) noexcept {
        double lo = 0.0, hi = vb / (ra + rkTotal);
        for (int k = 0; k < 100; ++k) {
            const double i = 0.5 * (lo + hi);
            (lut.lookupIaDouble(-i * rkBias, vb - i * (ra + rkTotal)) > i ? lo : hi) = i;
        }
        return 0.5 * (lo + hi);
    }

    static Idle computeIdle() noexcept {
        Idle p;
        const wdf::Triode2DLUT lut(wdf::makeDataSheet12AX7Params());
        p.bias = biasVoltage();
        p.supply.setParameters(supplyParameters());
        p.supply.prepare(48000.0);
        double plate = 505.0, screen = 500.0, railC = 400.0, vd = 350.0;
        for (int round = 0; round < 10; ++round) {
            double i1 = 0.0;
            for (int k = 0; k < 60; ++k) {          // two equal stages behind 33k
                i1 = triodeIdle(lut, vd, 220.0e3, 2.2e3, 2.2e3);
                vd += 0.5 * (railC - 2.0 * i1 * 33.0e3 - vd);
            }
            const double rk2 = 1.0 / (2.0 / 15.0e3 + 1.0 / 1.0e3);
            const double i2 = triodeIdle(lut, railC, 100.0e3, rk2, rk2);
            const double i3 = triodeIdle(lut, railC, 100.0e3, 1.5e3, 101.5e3);
            double vs = screen - 2.0, ia = 0.0, is = 0.0;
            for (int k = 0; k < 200; ++k) {
                const Law l = law(p.bias, vs, plate - kValvesPerSide * kCopperHalf * ia);
                ia = l.ia; is = l.is;
                vs += 0.5 * (screen - kScreenResistor * is - vs);
            }
            p.ia = ia; p.is = is; p.vs = vs;
            auto& v = p.v;
            v = {};
            v[K1] = v[K1B] = i1 * 2.2e3;
            v[P1] = v[P1B] = vd - i1 * 220.0e3;
            v[K2] = i2 * rk2; v[P2] = railC - i2 * 100.0e3;
            v[W2] = 0.0;
            v[KB] = v[G3] = i3 * 100.0e3; v[K3] = i3 * 101.5e3; v[P3] = railC - i3 * 100.0e3;
            v[U1] = v[U2] = v[E1] = v[E2] = p.bias;
            v[VD] = vd;
            const Supply::Loads loads{2.0 * kValvesPerSide * ia, 2.0 * kValvesPerSide * is + screen / kBleeder, 2.0 * i1 + i2 + i3};
            p.supply.settle(loads, round == 0 ? 5.0 : 2.0);
            double sr = 0, ss = 0, sx = 0;
            constexpr int kPeriod = 960;
            for (int k = 0; k < kPeriod; ++k) {
                const auto r = p.supply.process(loads);
                sr += r.raw; ss += r.screen; sx += r.pi;
            }
            plate = sr / kPeriod; screen = ss / kPeriod; railC = sx / kPeriod;
        }
        p.plate = plate; p.screen = screen; p.railC = railC;
        return p;
    }

    using ControlMatrix = ColumnMatrix<kControls, kPorts>;
    using NodePorts = ColumnMatrix<kNodes, kPorts>;
    static constexpr int kFirst[kPorts] = {0, 0, 2, 2, 4, 4, 6, 6, 8, 9, 8};

    wdf::Triode2DLUT lut_;
    Matrix base_, R_;
    NodePorts Rn_;
    ControlMatrix KcT_;
    alignas(32) double Kc_[kControls][PW] = {};
    std::array<Cap, kCaps> caps_{};
    std::array<double, kCaps> gc_{}, capV_{}, capI_{};
    std::array<double, kNodes> v_{};
    std::array<double, kPorts> i_{}, iPrev_{};
    double lcRL_ = 0, lcRC_ = 0, gLC_ = 0, lcV_ = 0, lcVL_ = 0, lcI_ = 0;
    Side side_[2];
    Drive last_;
    double vaa_ = 0, lam_ = 0, iCw_ = 0, is_ = 0, secondary_ = 0, supplyCurrent_ = 0;
    double knee_ = 1.0, n_ = 1.0, rate_ = 192000.0, re_ = 6.4, le_ = 0.0;
    double volume_ = 0.5, bass_ = 0.5, treble_ = 0.5, boost_ = 0.5;
    int fac_ = 0, iterations_ = 0;
    unsigned failures_ = 0;
    bool dirty_ = true;
    Supply supply_;
    Supply::Rails rails_{}, railsPrev_{}, railsNext_{};
    Supply::Loads loadAcc_{};
    int supplyDiv_ = 1, supplyPhase_ = 0;
};

} // namespace dsp::circuits
