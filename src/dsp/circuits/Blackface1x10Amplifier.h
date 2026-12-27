#pragma once
#include "dsp/circuits/ChordNewtonMatrix.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/circuits/poweramps/Blackface1x10PowerSupply.h"
#include "dsp/circuits/poweramps/OutputTransformerFluxCore.h"
#include "dsp/circuits/poweramps/PushPullValves.h"
#include "dsp/circuits/poweramps/Tube6V6GT.h"
#include "dsp/circuits/preamps/Blackface1x10Tremolo.h"
#include "dsp/circuits/reverb/ReverbDriverTank.h"
#include "dsp/wdf/DataSheet12AX7Table.h"
#include "dsp/wdf/TriodeTableC1.h"

#include <algorithm>
#include <array>
#include <cmath>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::circuits {

/**
 * Complete Blackface '65 1x10 electrical path after the Fender AA1164 factory drawing
 * (annotated by R. Robinette; values, sources and assumptions in
 * docs/blackface-1x10-reference.md). One channel, original controls VOLUME, TREBLE, BASS,
 * REVERB, SPEED, INTENSITY, the two input jacks and the REVERB and VIBRATO pedals.
 *
 * Main network (31 nodes, linear part inverted once per control change, 12 nonlinear ports):
 *
 *  jack --34k (68k || 68k; Input 2: V/2 behind 34k)-- G1 (V1A grid)
 *  V1A: K1 --1500 || 25u-- 0V, P1 --100k-- D
 *  tone stack: P1 --250p-- TT, TT --(1-t) 250k-- TW --t 250k-- BT (TREBLE 250k-A),
 *              P1 --100k-- A, A --.1-- BT, A --.047-- MD, BT --b 250k-- MD (BASS 250k-A),
 *              MD --6.8k-- 0V
 *  VOLUME 1M-A: TW --(1-v) 1M-- VW --v 1M-- 0V; VW = V1B grid
 *  V1B: K2 --1500 || 25u-- 0V, P2 --100k-- D, P2 --.02-- D2
 *  reverb mix: D2 --(3.3M || 10p)-- G3 (V3B grid); D2 --500p-- SG (driver grid) --1M-- 0V
 *  V3A (recovery): grid = tank output coil, K_A --1500 || 25u-- 0V, PA --100k-- D,
 *                  PA --.003-- RT, RT --(1-r) 100k-- RW --r 100k-- 0V (REVERB 100k-L),
 *                  RW --470k-- G3
 *  V3B: K3 --1500 || 25u-- NT, NT --47-- 0V, NT --2.7k-- speaker (negative feedback),
 *       P3 --100k-- D, P3 --.02-- GP
 *  V4B cathodyne: GP --1M-- J, KP --1k-- J --56k-- 0V, PP --56k-- D
 *  PP --.1-- U1, KP --.1-- U2 (6V6 grids, no stoppers), U1, U2 --220k-- W
 *  INTENSITY 250k-L: S2 --(1-x) 250k-- W --x 250k-- BN; S --.1-- S2; S --.02-- 0V;
 *       tremolo oscillator anode --1M-- S (Norton, preamps::Blackface1x10Tremolo)
 *  bias: BN --22k || 25u-- 0V, BN --diode, 100k-- one end of the HV winding
 *
 * Output stage: 2x 6V6GT (Tube6V6GT), cathodes grounded, grids on U1/U2 (fixed bias
 * through the bias line, modulated by the tremolo), screens on node B, output transformer
 * 125A10B with the data of its Hammond drop-in 1750E (the same transformer as the Tweed
 * '57 1x12: 8500 CT : 8 ohm, 15 W, DCR 150 + 150 / 0.45, Lp 24 H, flux-core saturation),
 * speaker voice coil Re/Le solved here, motional back-EMF from the plugin's speaker model.
 *
 * The network's port currents, the anode-to-anode primary voltage and the speaker current
 * are ONE Newton solve: the 2.7k feedback from the speaker into the V3B cathode tail has no
 * unit delay. The supply rails use the stage currents of the previous sample (fastest
 * supply time constant 1k x 20u = 20 ms), the tremolo oscillator its last output node
 * voltage (1M coupling), the bias rectifier the last bias-node voltage (100k x 25u = 2.5 s).
 *
 * Capacitors, primary capacitance and core flux use BDF2 (issue #117, as the 2x12): the
 * trapezoidal rule left a ringing at Nyquist after every switching edge on full drive.
 */
class Blackface1x10Amplifier {
public:
    using Supply = poweramps::Blackface1x10PowerSupply;
    using T6 = poweramps::Tube6V6GT;

    // Output transformer: Hammond 1750E (listed by Hammond as the 125A10B replacement).
    static constexpr double kPrimaryImpedance = 8500.0, kSecondaryImpedance = 8.0;
    static constexpr double kPrimaryInductance = 24.0, kCopperHalf = 150.0, kSecondaryDCR = 0.45;
    static constexpr double kLeakagePrimary = 46.92e-3;            // see Tweed5E3Amplifier
    static constexpr double kPrimaryCapacitance = 250.0e-12, kCoreLoss = 25.0 * kPrimaryImpedance;
    static constexpr double kRatedPower = 15.0, kRatedFrequency = 70.0, kRatedDistortion = 0.01;
    static constexpr double kGridK = 1.0e-3;                       // 6V6 grid law, A/V^2
    static constexpr double kRg0 = 1000.0;                         // 12AX7 grid law v^2 / Rg0
    static constexpr double kRfb = 2700.0;
    static constexpr double kMaxPrimaryStep = 400.0;               // V per Newton step
    static constexpr double kPrimarySolveStep = 60.0;             // V: larger steps solve the primary alone
    static constexpr double kMaxControlStep = 20.0;               // V per Newton step
    static constexpr double kCurrentTolerance = 1.0e-7;           // A, port currents
    static constexpr double kPrimaryTolerance = 1.0e-3;           // V
    static constexpr double kBiasFeed = 100.0e3, kBiasDiode = 0.7;

    static double coreKneeFluxLinkage() noexcept {
        static const double knee = poweramps::OutputTransformerFluxCore::kneeFromRating(
            kRatedPower, kRatedFrequency, kPrimaryImpedance, kPrimaryInductance, kRatedDistortion);
        return knee;
    }

    Blackface1x10Amplifier() noexcept : tube_(&wdf::TriodeTableC1::shared(wdf::data_sheet_12ax7::table)) {
        knee_ = coreKneeFluxLinkage();
        n_ = std::sqrt(kPrimaryImpedance / kSecondaryImpedance);
        build(false);
    }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        supply_.prepare(rate_);
        trem_.prepare(rate_);
        reverb_.prepare(rate_);
        build(false);
        reset();
    }

    // --- Original controls (rotation 0..1) ---
    void setVolume(double v) noexcept { setPot(volume_, v); }
    void setTreble(double v) noexcept { setPot(treble_, v); }
    void setBass(double v) noexcept { setPot(bass_, v); }
    void setReverb(double v) noexcept { setPot(reverbPot_, v); }
    void setIntensity(double v) noexcept { setPot(intensity_, v); }
    void setSpeed(double v) noexcept { trem_.setSpeed(v); }
    /// REVERB pedal: true = reverb on (open); closed grounds the recovery grid.
    void setReverbPedal(bool on) noexcept { reverbOn_ = on; }
    /// VIBRATO pedal: true = tremolo on (open).
    void setVibratoPedal(bool on) noexcept { trem_.setFootswitch(on); }
    /// 0 = Input 1 (high), 1 = Input 2 (low: 68k / 68k divider).
    void setInputJack(int jack) noexcept { jack_ = std::clamp(jack, 0, 1); }
    void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(re, 0.1); le_ = std::max(le, 0.0); }

    double getVolume() const noexcept { return volume_; }
    double getTreble() const noexcept { return treble_; }
    double getBass() const noexcept { return bass_; }
    double getReverb() const noexcept { return reverbPot_; }
    double getIntensity() const noexcept { return intensity_; }
    int getInputJack() const noexcept { return jack_; }

    /// DC operating point at the settled supply and bias; all states set to it.
    void reset() noexcept {
        Supply::Rails rails{420.0, 405.0, 320.0, 240.0};
        Supply::Loads loads{0.045, 0.012, 3.5e-3};
        double phase = 0.0, vbn = -34.0;
        for (int pass = 0; pass < 4; ++pass) {
            solveDc(rails, vbn);
            loads = {ia1_ + ia2_, ig21_ + ig22_ + reverb_.supplyCurrent() + trem_.supplyCurrent(), preampCurrent(rails.preamp)};
            supply_.reset(rails, phase);
            const int steps = static_cast<int>(rate_ * (pass == 0 ? 1.5 : 0.5));
            const int avgFrom = steps - static_cast<int>(rate_ / 60.0);
            const double gc = 2.0 * rate_ * kBiasCap;
            double vc = vbn, ic = 0.0, sum[4] = {0, 0, 0, 0}, sumB = 0.0;
            for (int k = 0; k < steps; ++k) {
                const auto r = supply_.processSample(loads);
                // Bias node alone (22k || 25u, the diode feed; no DC load through the pot).
                const double id = biasDiodeCurrent(vc);
                const double h = gc * vc + ic;
                const double v = (h - id) / (gc + 1.0 / kBiasLoad);
                ic = gc * (v - vc) - ic; vc = v;
                if (k >= avgFrom) { sum[0] += r.plate; sum[1] += r.screen; sum[2] += r.mid; sum[3] += r.preamp; sumB += vc; }
            }
            const double cnt = static_cast<double>(steps - avgFrom);
            phase = supply_.getMainsPhase();
            rails = {sum[0] / cnt, sum[1] / cnt, sum[2] / cnt, sum[3] / cnt};
            vbn = sumB / cnt;
        }
        idleRails_ = rails;
        idleBias_ = vbn;
        rails_ = supply_.getRails();
        solveDc(rails_, vbn);
        vaa_ = vaaPrev_ = lam_ = lamPrev_ = is_ = secondary_ = 0.0;
        quiescentPlate_ = 0.5 * (ia1_ + ia2_);
        quiescentScreen_ = 0.5 * (ig21_ + ig22_);
        lastLoads_ = {ia1_ + ia2_, ig21_ + ig22_ + reverb_.supplyCurrent() + trem_.supplyCurrent(), preampCurrent(rails_.preamp)};
        failures_ = 0;
    }

    /**
     * @param input   input-jack voltage (V, after the plugin's input coupling)
     * @param backEMF speaker motional EMF (V) from the plugin's speaker model
     * @return speaker terminal voltage (V)
     */
    float processSample(float input, float backEMF) noexcept {
        rails_ = supply_.processSample(lastLoads_);
        trem_.setSupplyVoltage(rails_.screen);
        trem_.setOutputNodeVoltage(v_[S]);
        const double vOsc = trem_.processSample();
        reverb_.setSupplyVoltage(rails_.screen);
        double vTank = reverb_.tankOutput();
        if (!reverbOn_) vTank = 0.0;
        vTank_ = vTank;

        std::array<double, N> b{};
        addSources(b, static_cast<double>(input), rails_.preamp, vOsc, biasDiodeCurrent(v_[BN]));
        for (int c = 0; c < NC; ++c) {
            // BDF2 history: i = C fs (1.5 v - 2 v[n-1] + 0.5 v[n-2]) = gc v - J.
            const double J = capC_[c] * rate_ * (2.0 * capV_[c] - 0.5 * capV2_[c]);
            if (capA_[c] >= 0) b[capA_[c]] += J;
            if (capB_[c] >= 0) b[capB_[c]] -= J;
        }
        solveSample(b, vTank, static_cast<double>(backEMF));
        for (int c = 0; c < NC; ++c) {
            const double vc = nodeV(v_, capA_[c]) - nodeV(v_, capB_[c]);
            capV2_[c] = capV_[c];
            capV_[c] = vc;
        }
        reverb_.commit(v_[SG]);
        lastLoads_ = {ia1_ + ia2_, ig21_ + ig22_ + reverb_.supplyCurrent() + trem_.supplyCurrent(), preampCurrent(rails_.preamp)};
        return static_cast<float>(secondary_);
    }

    // --- Diagnostics ---
    enum Node { G1 = 0, K1, P1, TT, TW, BT, A, MD, VW, K2, P2, D2, SG, G3, K3, NT, P3, PA, KA, RT, RW,
                GP, KP, J, PP, U1, U2, W, S2, S, BN, N };
    double node(int n) const noexcept { return nodeV(v_, n); }
    const Supply& getSupply() const noexcept { return supply_; }
    const Supply::Rails& getRails() const noexcept { return rails_; }
    const Supply::Rails& getIdleRails() const noexcept { return idleRails_; }
    double getIdleBias() const noexcept { return idleBias_; }
    const preamps::Blackface1x10Tremolo& getTremolo() const noexcept { return trem_; }
    const reverb::ReverbDriverTank& getReverbPath() const noexcept { return reverb_; }
    double getTankOutput() const noexcept { return vTank_; }
    void clearSprings() noexcept { reverb_.clearSprings(); vTank_ = 0.0; }
    double getPlateCurrent(int side) const noexcept { return side == 0 ? ia1_ : ia2_; }
    double getScreenCurrent(int side) const noexcept { return side == 0 ? ig21_ : ig22_; }
    double getPlateVoltage(int side) const noexcept { return side == 0 ? va1_ : va2_; }
    double getGridCurrent(int side) const noexcept { return ports_[side == 0 ? 10 : 11]; }
    double getQuiescentPlateCurrent() const noexcept { return quiescentPlate_; }
    double getQuiescentScreenCurrent() const noexcept { return quiescentScreen_; }
    double getPrimaryVoltage() const noexcept { return vaa_; }
    double getFluxLinkage() const noexcept { return lam_; }
    double getKneeFluxLinkage() const noexcept { return knee_; }
    double getSpeakerCurrent() const noexcept { return is_; }
    double getSecondary() const noexcept { return secondary_; }
    double getPreampSupplyCurrent() const noexcept { return lastLoads_.preamp; }
    unsigned getFailures() const noexcept { return failures_; }
    int getIterations() const noexcept { return iterations_; }

private:
    static constexpr int P = 12;   // ports
    static constexpr int Q = 13;   // controlling voltages
    static constexpr int NC = 25;  // capacitors
    static constexpr double kRin = 34000.0, kRa = 100.0e3, kRk = 1500.0, kCk = 25.0e-6;
    static constexpr double kBiasLoad = 22.0e3, kBiasCap = 25.0e-6;

    // Ports: 0/1 V1A anode/grid, 2/3 V1B, 4/5 V3B, 6/7 PI, 8 V3A anode, 9 driver grid,
    // 10/11 6V6 grids. Current flows from node A to node B of the port.
    static constexpr int kPortA[P] = {P1, G1, P2, VW, P3, G3, PP, GP, PA, SG, U1, U2};
    static constexpr int kPortB[P] = {K1, K1, K2, K2, K3, K3, KP, KP, KA, -1, -1, -1};
    // Controls: 0/1 V1A g-k, p-k; 2/3 V1B; 4/5 V3B; 6/7 PI; 8/9 V3A (grid = tank, added
    // as an offset); 10 driver grid; 11/12 6V6 grids.
    static constexpr int kCtrlA[Q] = {G1, P1, VW, P2, G3, P3, GP, PP, -1, PA, SG, U1, U2};
    static constexpr int kCtrlB[Q] = {K1, K1, K2, K2, K3, K3, KP, KP, KA, KA, -1, -1, -1};

    using Valve = poweramps::LoadedValve;

    /// One 6V6 behind its half of the primary copper (cathode grounded).
    static Valve valve(double vg, double vs, double vBase, double guess) noexcept {
        return poweramps::solveLoadedValve<T6>({vg, vs, vBase, guess}, kCopperHalf);
    }

    static double nodeV(const std::array<double, N>& v, int n) noexcept { return n < 0 ? 0.0 : v[n]; }

    void setPot(double& slot, double v) noexcept {
        v = std::clamp(v, 0.0, 1.0);
        if (v == slot) return;
        slot = v;
        build(false);
    }

    double biasDiodeCurrent(double vbn) const noexcept {
        // Current out of the bias node through the diode and 100k into the HV winding end.
        const double drive = vbn - supply_.hvInstant() - kBiasDiode;
        return drive > 0.0 ? drive / kBiasFeed : 0.0;
    }

    double preampCurrent(double vd) const noexcept {
        return (vd - v_[P1]) / kRa + (vd - v_[P2]) / kRa + (vd - v_[P3]) / kRa + (vd - v_[PA]) / kRa + (vd - v_[PP]) / 56.0e3;
    }

    void addSources(std::array<double, N>& b, double vIn, double vD, double vOsc, double iDiode) const noexcept {
        b[G1] += (jack_ == 0 ? 1.0 : 0.5) * vIn / kRin;
        b[P1] += vD / kRa; b[P2] += vD / kRa; b[P3] += vD / kRa; b[PA] += vD / kRa;
        b[PP] += vD / 56.0e3;
        b[S] += vOsc / preamps::Blackface1x10Tremolo::kRout;
        b[BN] -= iDiode;
    }

    void build(bool dc) noexcept {
        for (auto& row : G_) row.fill(0.0);
        auto stamp = [&](int a, int bn, double g) {
            if (a >= 0) G_[a][a] += g;
            if (bn >= 0) G_[bn][bn] += g;
            if (a >= 0 && bn >= 0) { G_[a][bn] -= g; G_[bn][a] -= g; }
        };
        auto clampPot = [](double x) { return std::clamp(x, 1.0e-4, 1.0 - 1.0e-4); };
        const double t = clampPot(pedals::taper::audio(treble_));
        const double bs = clampPot(pedals::taper::audio(bass_));
        const double vol = clampPot(pedals::taper::audio(volume_));
        const double rv = clampPot(reverbPot_);
        const double x = clampPot(intensity_);
        stamp(G1, -1, 1.0 / kRin);
        stamp(K1, -1, 1.0 / kRk);
        stamp(P1, -1, 1.0 / kRa);                       // to D (Norton)
        stamp(TT, TW, 1.0 / ((1.0 - t) * 250.0e3));
        stamp(TW, BT, 1.0 / (t * 250.0e3));
        stamp(P1, A, 1.0 / 100.0e3);
        stamp(BT, MD, 1.0 / (bs * 250.0e3));
        stamp(MD, -1, 1.0 / 6800.0);
        stamp(TW, VW, 1.0 / ((1.0 - vol) * 1.0e6));
        stamp(VW, -1, 1.0 / (vol * 1.0e6));
        stamp(K2, -1, 1.0 / kRk);
        stamp(P2, -1, 1.0 / kRa);
        stamp(D2, G3, 1.0 / 3.3e6);
        stamp(SG, -1, 1.0 / 1.0e6);
        stamp(K3, NT, 1.0 / kRk);
        stamp(NT, -1, 1.0 / 47.0);
        stamp(NT, -1, 1.0 / kRfb);                      // to the speaker (source in the solve)
        stamp(P3, -1, 1.0 / kRa);
        stamp(PA, -1, 1.0 / kRa);
        stamp(KA, -1, 1.0 / kRk);
        stamp(RT, RW, 1.0 / ((1.0 - rv) * 100.0e3));
        stamp(RW, -1, 1.0 / (rv * 100.0e3));
        stamp(RW, G3, 1.0 / 470.0e3);
        stamp(GP, J, 1.0 / 1.0e6);
        stamp(KP, J, 1.0 / 1000.0);
        stamp(J, -1, 1.0 / 56.0e3);
        stamp(PP, -1, 1.0 / 56.0e3);
        stamp(U1, W, 1.0 / 220.0e3);
        stamp(U2, W, 1.0 / 220.0e3);
        stamp(S2, W, 1.0 / ((1.0 - x) * 250.0e3));
        stamp(W, BN, 1.0 / (x * 250.0e3));
        stamp(S, -1, 1.0 / preamps::Blackface1x10Tremolo::kRout);
        stamp(BN, -1, 1.0 / kBiasLoad);
        const int ca[NC] = {K1, P1, A, A, K2, P2, D2, D2, K3, P3, PA, PP, KP, S, S, BN,
                            G1, G1, VW, VW, G3, G3, GP, GP, KA};
        const int cb[NC] = {-1, TT, BT, MD, -1, D2, G3, SG, NT, GP, RT, U1, U2, -1, S2, -1,
                            K1, P1, K2, P2, K3, P3, KP, PP, -1};
        const double C[NC] = {kCk, 250.0e-12, 0.1e-6, 0.047e-6, kCk, 0.02e-6, 10.0e-12, 500.0e-12, kCk, 0.02e-6,
                              0.003e-6, 0.1e-6, 0.1e-6, 0.02e-6, 0.1e-6, kBiasCap,
                              1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, kCk};
        for (int c = 0; c < NC; ++c) {
            capA_[c] = ca[c]; capB_[c] = cb[c];
            capC_[c] = C[c];
            gc_[c] = dc ? 0.0 : 1.5 * C[c] * rate_;
            stamp(ca[c], cb[c], dc ? 1.0e-12 : gc_[c]);
        }
        // Inverse (Gauss-Jordan, partial pivot).
        for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) { work_[r][c] = G_[r][c]; work_[r][N + c] = (r == c) ? 1.0 : 0.0; }
        for (int c = 0; c < N; ++c) {
            int p = c; for (int r = c + 1; r < N; ++r) if (std::abs(work_[r][c]) > std::abs(work_[p][c])) p = r;
            if (p != c) for (int k = 0; k < 2 * N; ++k) std::swap(work_[c][k], work_[p][k]);
            const double inv = 1.0 / work_[c][c];
            for (int k = 0; k < 2 * N; ++k) work_[c][k] *= inv;
            for (int r = 0; r < N; ++r) if (r != c && work_[r][c] != 0.0) {
                const double f = work_[r][c];
                for (int k = 0; k < 2 * N; ++k) work_[r][k] -= f * work_[c][k];
            }
        }
        for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) R_[r][c] = work_[r][N + c];
        for (int r = 0; r < N; ++r) {
            for (int p = 0; p < P; ++p)
                Rn_[r][p] = (kPortB[p] >= 0 ? R_[r][kPortB[p]] : 0.0) - R_[r][kPortA[p]];
            rfb_[r] = R_[r][NT] / kRfb;
        }
        for (int q = 0; q < Q; ++q) {
            for (int p = 0; p < P; ++p)
                Kc_[q][p] = (kCtrlA[q] >= 0 ? Rn_[kCtrlA[q]][p] : 0.0) - (kCtrlB[q] >= 0 ? Rn_[kCtrlB[q]][p] : 0.0);
            kfb_[q] = (kCtrlA[q] >= 0 ? rfb_[kCtrlA[q]] : 0.0) - (kCtrlB[q] >= 0 ? rfb_[kCtrlB[q]] : 0.0);
        }
        for (int r = 0; r < N; ++r) {
            for (int c = 0; c < N; ++c) RT_[c][r] = R_[r][c];
            for (int p = 0; p < P; ++p) RnT_[p][r] = Rn_[r][p];
            rfbP_[r] = rfb_[r];
        }
        for (int q = 0; q < Q; ++q) {
            for (int p = 0; p < P; ++p) KcT_[p][q] = Kc_[q][p];
            kfbP_[q] = kfb_[q];
        }
        matrix_.setGains(Kc_, kfb_, kPortCtrl, 11, 12);
    }

    /// Port currents and their nonzero derivatives d[p][0..1] with respect to the port's
    /// controls (anode ports: g-k, p-k; grid ports: their one control).
    void portCurrents(const double c[Q], double f[P], double d[P][2]) noexcept {
        static constexpr int stage[5][3] = {{0, 0, 1}, {2, 2, 3}, {4, 4, 5}, {6, 6, 7}, {8, 8, 9}}; // port, cg, cp
        // The first four stages share one group of table lanes.
        double ia4[4], gm4[4], gp4[4], vg4[4], vp4[4];
        for (int s = 0; s < 4; ++s) { vg4[s] = c[stage[s][1]]; vp4[s] = c[stage[s][2]]; }
        tube_->eval4(vg4, vp4, ia4, gm4, gp4);
        for (int s = 0; s < 5; ++s) {
            const int p = stage[s][0], g = stage[s][1], a = stage[s][2];
            double ia, gm, gp;
            if (s < 4) { ia = ia4[s]; gm = gm4[s]; gp = gp4[s]; }
            else tube_->eval(c[g], c[a], ia, gm, gp);
            f[p] = ia; d[p][0] = gm; d[p][1] = gp;
            if (s < 4) {
                const double vgk = c[g];
                f[p + 1] = vgk > 0.0 ? vgk * vgk / kRg0 : 0.0;
                d[p + 1][0] = vgk > 0.0 ? 2.0 * vgk / kRg0 : 0.0;
                d[p + 1][1] = 0.0;
            }
        }
        double ig, dig;
        reverb_.gridCurrent(c[10], ig, dig);
        f[9] = ig; d[9][0] = dig; d[9][1] = 0.0;
        for (int k = 0; k < 2; ++k) {
            const double u = c[11 + k];
            f[10 + k] = u > 0.0 ? kGridK * u * u : 0.0;
            d[10 + k][0] = u > 0.0 ? 2.0 * kGridK * u : 0.0;
            d[10 + k][1] = 0.0;
        }
    }
    // Controls each port depends on (second entry -1 for one-control ports).
    static constexpr int kPortCtrl[P][2] = {{0, 1}, {0, -1}, {2, 3}, {2, -1}, {4, 5}, {4, -1},
                                            {6, 7}, {6, -1}, {8, 9}, {10, -1}, {11, -1}, {12, -1}};
    static constexpr bool kAlwaysActive[P] = {true, false, true, false, true, false, true, false, true, false, false, false};

    /// Joint Newton: port currents and the anode-to-anode primary voltage. The speaker
    /// current is linear in the primary voltage (secondary loop) and is eliminated.
    void solveSample(const std::array<double, N>& b, double vTank, double emf) noexcept {
        const double fs = rate_;
        const double B1 = rails_.plate, B2 = rails_.screen;
        // BDF2 for the primary flux and capacitance, as for the network capacitors:
        // lam = (2 lam[n-1] - 0.5 lam[n-2] + T vaa) / 1.5, iCw = C fs (1.5 vaa - 2 vaa[n-1] + 0.5 vaa[n-2]).
        const double gL = 1.5 * fs, hL = (2.0 * lam_ - 0.5 * lamPrev_) / 1.5;
        const double gCw = 1.5 * fs * kPrimaryCapacitance, jCw = fs * kPrimaryCapacitance * (2.0 * vaa_ - 0.5 * vaaPrev_);
        const double gCore = 1.0 / kCoreLoss;
        const double lks = kLeakagePrimary / (n_ * n_);
        const double zl = kSecondaryDCR + re_ + (lks + le_) * fs, hl = (lks + le_) * fs * is_;
        // Secondary loop: vaa / n - zl is + hl - emf = 0  ->  is = sA vaa + sB
        const double sA = 1.0 / (n_ * zl), sB = (hl - emf) / zl;
        // Speaker terminal (feedback source): vsec = zsp is + hsp = tA vaa + tB
        const double zsp = re_ + le_ * fs, hsp = -le_ * fs * is_ + emf;
        const double tA = zsp * sA, tB = zsp * sB + hsp;

        std::array<double, N> v0{};
        alignas(32) double v0p[NP] = {};
#if defined(__AVX2__)
        {
            // Four nodes per AVX2 register, each summed in the order of the scalar row
            // product (0 + R[r][0] b[0] + ...), so the result is the same to the bit.
            __m256d acc[NP / 4];
            for (int g = 0; g < NP / 4; ++g) acc[g] = _mm256_setzero_pd();
            for (int c = 0; c < N; ++c) {
                const __m256d bv = _mm256_set1_pd(b[c]);
                for (int g = 0; g < NP / 4; ++g) acc[g] = _mm256_add_pd(acc[g], _mm256_mul_pd(_mm256_load_pd(&RT_[c][4 * g]), bv));
            }
            for (int g = 0; g < NP / 4; ++g) _mm256_store_pd(v0p + 4 * g, acc[g]);
        }
#else
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += R_[r][c] * b[c]; v0p[r] = s; }
#endif
        for (int r = 0; r < N; ++r) v0[r] = v0p[r];
        alignas(32) double c0[QP] = {};
        for (int q = 0; q < Q; ++q) c0[q] = nodeV(v0, kCtrlA[q]) - nodeV(v0, kCtrlB[q]) + kfb_[q] * tB;
        c0[8] += vTank;

        constexpr int NV = P + 1;    // ports + primary voltage
        double x[NV];
        Valve va{}, vb{};
        double ga = ia1_, gb = ia2_;
        int total = 0;

        alignas(32) double c[QP] = {};
        auto newton = [&](double maxPrimaryStep, double maxControlStep, int maxIterations) -> bool {
#if defined(__AVX2__)
            {
                // Four controls per AVX2 register, in the summation order of the scalar loop.
                const __m256d tav = _mm256_set1_pd(tA), xpv = _mm256_set1_pd(x[P]);
                __m256d acc[QP / 4];
                for (int g = 0; g < QP / 4; ++g)
                    acc[g] = _mm256_add_pd(_mm256_load_pd(c0 + 4 * g), _mm256_mul_pd(_mm256_mul_pd(_mm256_load_pd(kfbP_ + 4 * g), tav), xpv));
                for (int k = 0; k < P; ++k) {
                    const __m256d xv = _mm256_set1_pd(x[k]);
                    for (int g = 0; g < QP / 4; ++g) acc[g] = _mm256_add_pd(acc[g], _mm256_mul_pd(_mm256_load_pd(&KcT_[k][4 * g]), xv));
                }
                for (int g = 0; g < QP / 4; ++g) _mm256_store_pd(c + 4 * g, acc[g]);
            }
#else
            for (int q = 0; q < Q; ++q) {
                double s = c0[q] + kfb_[q] * tA * x[P];
                for (int k = 0; k < P; ++k) s += Kc_[q][k] * x[k];
                c[q] = s;
            }
#endif
            double prevStep = 0.0, prevStepP = 0.0;
            for (int it = 0; it < maxIterations; ++it) {
                ++total;
                auto valves = [&](double vaa) {
                    poweramps::solveLoadedPair<T6>({c[11], B2, B1 - 0.5 * vaa, ga}, {c[12], B2, B1 + 0.5 * vaa, gb}, kCopperHalf, va, vb);
                    ga = va.ia; gb = vb.ia;
                };
                valves(x[P]);
                // At fixed grid voltages the primary equation falls strictly with vaa. Far from its
                // root (valve knee, cut-off) it is solved on its own, inside a bracket: the joint
                // step would cross the knee and back, or creep along in limited steps.
                {
                    auto eq = [&](double u, double& dF) {
                        const double l = hL + u / gL, y = poweramps::OutputTransformerFluxCore::pow8(l / knee_);
                        dF = -0.25 * (va.dIaB + vb.dIaB) - (1.0 + 9.0 * y) / kPrimaryInductance / gL - gCw - gCore - sA / n_;
                        return 0.5 * (va.ia - vb.ia) - l * (1.0 + y) / kPrimaryInductance - (gCw * u - jCw) - gCore * u - (sA * u + sB) / n_;
                    };
                    double u = x[P], dF, Fp = eq(u, dF);
                    if (std::abs(Fp / dF) > kPrimarySolveStep) {
                        double lo = -1.0e30, hi = 1.0e30;
                        for (int k = 0; k < 40; ++k) {
                            if (Fp > 0.0) lo = u; else hi = u;
                            double un = u - Fp / dF;
                            if (!(un >= lo && un <= hi)) un = 0.5 * (lo + hi);
                            const double du = un - u; u = un;
                            valves(u);
                            Fp = eq(u, dF);
                            if (std::abs(du) < 1.0) break;
                        }
                        const double dv = u - x[P]; x[P] = u;
                        for (int q = 0; q < Q; ++q) c[q] += kfb_[q] * tA * dv;
                        valves(u);
                    }
                }
                const double vaa = x[P];
                double f[P], d[P][2];
                portCurrents(c, f, d);
                double F[NV];
                for (int p = 0; p < P; ++p) F[p] = x[p] - f[p];
                const double lam = hL + vaa / gL;
                const double x8 = poweramps::OutputTransformerFluxCore::pow8(lam / knee_);
                const double iM = lam * (1.0 + x8) / kPrimaryInductance;
                const double diM = (1.0 + 9.0 * x8) / kPrimaryInductance / gL;
                F[P] = 0.5 * (va.ia - vb.ia) - iM - (gCw * vaa - jCw) - gCore * vaa - (sA * vaa + sB) / n_;

                double dx[NV];
                if (!matrix_.solve(F, f, d, kAlwaysActive,
                                   {0.5 * va.dIaE, 0.5 * vb.dIaE, -0.25 * (va.dIaB + vb.dIaB) - diM - gCw - gCore - sA / n_}, tA, dx))
                    return false;
                // Limit the primary-voltage step and scale the whole step with it.
                double scale = std::abs(dx[P]) > maxPrimaryStep ? maxPrimaryStep / std::abs(dx[P]) : 1.0;
                // Same for the controlling voltages (tube grids and anodes).
                alignas(32) double dc[QP];
#if defined(__AVX2__)
                {
                    // Four controls per AVX2 register, in the summation order of the scalar loop.
                    const __m256d tav = _mm256_set1_pd(tA), dpv = _mm256_set1_pd(dx[P]);
                    __m256d acc[QP / 4];
                    for (int g = 0; g < QP / 4; ++g) acc[g] = _mm256_mul_pd(_mm256_mul_pd(_mm256_load_pd(kfbP_ + 4 * g), tav), dpv);
                    for (int k = 0; k < P; ++k) {
                        const __m256d xv = _mm256_set1_pd(dx[k]);
                        for (int g = 0; g < QP / 4; ++g) acc[g] = _mm256_add_pd(acc[g], _mm256_mul_pd(_mm256_load_pd(&KcT_[k][4 * g]), xv));
                    }
                    for (int g = 0; g < QP / 4; ++g) _mm256_store_pd(dc + 4 * g, acc[g]);
                }
#else
                for (int q = 0; q < Q; ++q) {
                    double s = kfb_[q] * tA * dx[P];
                    for (int k = 0; k < P; ++k) s += Kc_[q][k] * dx[k];
                    dc[q] = s;
                }
#endif
                double dcMax = 0.0;
#if defined(__AVX2__)
                {
                    const __m256d sgn = _mm256_set1_pd(-0.0);
                    __m256d mx = _mm256_setzero_pd();
                    for (int g = 0; g < QP / 4; ++g) mx = _mm256_max_pd(mx, _mm256_andnot_pd(sgn, _mm256_load_pd(dc + 4 * g)));
                    alignas(32) double t[4];
                    _mm256_store_pd(t, mx);
                    dcMax = std::max(std::max(t[0], t[1]), std::max(t[2], t[3]));
                }
#else
                for (int q = 0; q < Q; ++q) dcMax = std::max(dcMax, std::abs(dc[q]));
#endif
                if (dcMax * scale > maxControlStep) scale = maxControlStep / dcMax;
                for (int q = 0; q < Q; ++q) c[q] -= scale * dc[q];
                double step = 0.0;
                for (int p = 0; p < P; ++p) { x[p] -= scale * dx[p]; step = std::max(step, std::abs(dx[p])); }
                x[P] -= scale * dx[P];
                if (step < kCurrentTolerance && std::abs(dx[P]) < kPrimaryTolerance) return true;
                // A full step that contracts by r against the previous one leaves an error of
                // at most step r / (1 - r) for a contracting iteration: accept when that bound is
                // inside the tolerances, which saves the iteration that would only confirm it.
                if (scale == 1.0 && it > 0 && step < 0.5 * prevStep && std::abs(dx[P]) < 0.5 * prevStepP) {
                    const double r = step / prevStep, rP = std::abs(dx[P]) / prevStepP;
                    if (step * r / (1.0 - r) < kCurrentTolerance && std::abs(dx[P]) * rP / (1.0 - rP) < kPrimaryTolerance) return true;
                }
                // Refactor when the step was limited or the chord contracts slowly.
                if (scale < 1.0 || (it > 0 && (step > kChordContraction * prevStep
                                               || std::abs(dx[P]) > kChordContraction * prevStepP)))
                    matrix_.invalidate();
                prevStep = step; prevStepP = std::abs(dx[P]);
            }
            matrix_.invalidate();
            return false;
        };

        bool ok = false;
        // First attempt from the extrapolated point; if that does not converge, start again
        // from the previous sample's solution with small steps, which then always arrive.
        for (int attempt = 0; attempt < 2 && !ok; ++attempt) {
            const double ext = attempt == 0 ? 1.0 : 0.0;
            for (int p = 0; p < P; ++p) x[p] = ports_[p] + ext * (ports_[p] - portsPrev_[p]);
            x[P] = vaa_ + ext * (vaa_ - vaaPrev_);
            ga = ia1_; gb = ia2_;
            ok = attempt == 0 ? newton(kMaxPrimaryStep, kMaxControlStep, kMaxIterations)
                              : newton(kRetryPrimaryStep, kRetryControlStep, kRetryIterations);
        }
        iterations_ = total;
        if (!ok) ++failures_;

        const double vaa = x[P], is = sA * vaa + sB;
        const double vsec = zsp * is + hsp;
#if defined(__AVX2__)
        {
            const __m256d sv = _mm256_set1_pd(vsec);
            __m256d acc[NP / 4];
            for (int g = 0; g < NP / 4; ++g)
                acc[g] = _mm256_add_pd(_mm256_load_pd(v0p + 4 * g), _mm256_mul_pd(_mm256_load_pd(rfbP_ + 4 * g), sv));
            for (int k = 0; k < P; ++k) {
                const __m256d xv = _mm256_set1_pd(x[k]);
                for (int g = 0; g < NP / 4; ++g) acc[g] = _mm256_add_pd(acc[g], _mm256_mul_pd(_mm256_load_pd(&RnT_[k][4 * g]), xv));
            }
            alignas(32) double vp[NP];
            for (int g = 0; g < NP / 4; ++g) _mm256_store_pd(vp + 4 * g, acc[g]);
            for (int r = 0; r < N; ++r) v_[r] = vp[r];
        }
#else
        for (int r = 0; r < N; ++r) {
            double s = v0[r] + rfb_[r] * vsec;
            for (int k = 0; k < P; ++k) s += Rn_[r][k] * x[k];
            v_[r] = s;
        }
#endif
        portsPrev_ = ports_;
        for (int p = 0; p < P; ++p) ports_[p] = x[p];
        lamPrev_ = lam_;
        lam_ = hL + vaa / gL;
        secondary_ = vsec;
        vaaPrev_ = vaa_;
        vaa_ = vaa; is_ = is;
        ia1_ = va.ia; ia2_ = vb.ia; ig21_ = va.ig2; ig22_ = vb.ig2;
        va1_ = va.va; va2_ = vb.va;
    }

    /// DC operating point of network and output valves at the given rails and bias node.
    void solveDc(const Supply::Rails& rails, double vbn) noexcept {
        trem_.reset(rails.screen);
        reverb_.reset(rails.screen);
        build(true);
        std::array<double, N> b{};
        addSources(b, 0.0, rails.preamp, trem_.anodeVoltage(), 0.0);
        b[BN] += vbn / kBiasLoad;
        std::array<double, N> v0{};
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += R_[r][c] * b[c]; v0[r] = s; }
        double c0[Q];
        for (int q = 0; q < Q; ++q) c0[q] = nodeV(v0, kCtrlA[q]) - nodeV(v0, kCtrlB[q]);
        double x[P] = {0.8e-3, 0, 0.8e-3, 0, 0.8e-3, 0, 0.85e-3, 0, 0.8e-3, 0, 0, 0};
        for (int it = 0; it < 400; ++it) {
            double c[Q];
            for (int q = 0; q < Q; ++q) { double s = c0[q]; for (int k = 0; k < P; ++k) s += Kc_[q][k] * x[k]; c[q] = s; }
            double f[P], d[P][2];
            portCurrents(c, f, d);
            double F[P], Jm[P][P], rhs[P], dx[P];
            for (int r = 0; r < P; ++r) {
                F[r] = x[r] - f[r];
                const int q0 = kPortCtrl[r][0], q1 = kPortCtrl[r][1];
                for (int k = 0; k < P; ++k) {
                    double s = d[r][0] * Kc_[q0][k];
                    if (q1 >= 0) s += d[r][1] * Kc_[q1][k];
                    Jm[r][k] = (r == k ? 1.0 : 0.0) - s;
                }
                rhs[r] = F[r];
            }
            if (!solveDense(Jm, rhs, dx, P)) break;
            double stepMax = 0.0;
            for (int r = 0; r < P; ++r) stepMax = std::max(stepMax, std::abs(dx[r]));
            const double scale = stepMax > 5.0e-4 ? 5.0e-4 / stepMax : 1.0;
            for (int r = 0; r < P; ++r) x[r] -= scale * dx[r];
            if (scale == 1.0 && stepMax < 1.0e-13) break;
        }
        for (int r = 0; r < N; ++r) { double s = v0[r]; for (int k = 0; k < P; ++k) s += Rn_[r][k] * x[k]; v_[r] = s; }
        for (int p = 0; p < P; ++p) ports_[p] = portsPrev_[p] = x[p];
        // Output valves at idle (no primary voltage).
        const Valve a = valve(v_[U1], rails.screen, rails.plate, 0.03);
        const Valve bb = valve(v_[U2], rails.screen, rails.plate, 0.03);
        ia1_ = a.ia; ia2_ = bb.ia; ig21_ = a.ig2; ig22_ = bb.ig2; va1_ = a.va; va2_ = bb.va;
        build(false);
        for (int c = 0; c < NC; ++c) { capV_[c] = capV2_[c] = nodeV(v_, capA_[c]) - nodeV(v_, capB_[c]); }
        trem_.setOutputNodeVoltage(v_[S]);
    }

    template <int M>
    static bool solveDense(double (&Am)[M][M], double (&b)[M], double (&x)[M], int m) noexcept {
        for (int c = 0; c < m; ++c) {
            int p = c; for (int r = c + 1; r < m; ++r) if (std::abs(Am[r][c]) > std::abs(Am[p][c])) p = r;
            if (!(std::abs(Am[p][c]) > 1.0e-300)) return false;
            if (p != c) { for (int k = 0; k < m; ++k) std::swap(Am[c][k], Am[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / Am[c][c];
            for (int r = c + 1; r < m; ++r) {
                const double f = Am[r][c] * inv; if (f == 0.0) continue;
                for (int k = c + 1; k < m; ++k) Am[r][k] -= f * Am[c][k];
                b[r] -= f * b[c];
            }
        }
        for (int r = m - 1; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < m; ++k) s -= Am[r][k] * x[k]; x[r] = s / Am[r][r]; }
        return true;
    }

    static constexpr int kMaxIterations = 40;
    // Second attempt (about one sample in a thousand at full drive): V, V, iterations.
    static constexpr double kRetryPrimaryStep = 60.0, kRetryControlStep = 5.0;
    static constexpr int kRetryIterations = 400;
    static constexpr double kChordContraction = 0.25;

    const wdf::TriodeTableC1* tube_;
    double rate_ = 192000.0, knee_ = 1.0, n_ = 32.6;
    double volume_ = 0.5, treble_ = 0.5, bass_ = 0.5, reverbPot_ = 0.0, intensity_ = 0.0;
    int jack_ = 0;
    bool reverbOn_ = true;
    Supply supply_;
    preamps::Blackface1x10Tremolo trem_;
    reverb::ReverbDriverTank reverb_;
    Supply::Rails rails_{420.0, 405.0, 320.0, 240.0}, idleRails_{420.0, 405.0, 320.0, 240.0};
    Supply::Loads lastLoads_{};
    double idleBias_ = -34.0, vTank_ = 0.0;

    std::array<std::array<double, N>, N> G_{};
    double work_[N][2 * N] = {};
    double R_[N][N] = {};
    double Rn_[N][P] = {};
    double rfb_[N] = {};
    double Kc_[Q][P] = {};
    double kfb_[Q] = {};
    // Transposed copies padded to whole AVX2 lane groups for the per-sample products.
    static constexpr int NP = (N + 3) / 4 * 4, QP = (Q + 3) / 4 * 4;
    alignas(32) double RT_[N][NP] = {};
    alignas(32) double RnT_[P][NP] = {};
    alignas(32) double rfbP_[NP] = {};
    alignas(32) double KcT_[P][QP] = {};
    alignas(32) double kfbP_[QP] = {};
    int capA_[NC] = {}, capB_[NC] = {};
    double gc_[NC] = {}, capC_[NC] = {}, capV_[NC] = {}, capV2_[NC] = {};
    std::array<double, N> v_{};
    std::array<double, P> ports_{}, portsPrev_{};

    double re_ = 6.7, le_ = 0.53e-3;
    double vaa_ = 0.0, vaaPrev_ = 0.0, lam_ = 0.0, lamPrev_ = 0.0, is_ = 0.0, secondary_ = 0.0;
    double ia1_ = 0.03, ia2_ = 0.03, ig21_ = 0.003, ig22_ = 0.003, va1_ = 410.0, va2_ = 410.0;
    double quiescentPlate_ = 0.0, quiescentScreen_ = 0.0;
    unsigned failures_ = 0;
    ChordNewtonMatrix<P, float> matrix_;
    int iterations_ = 0;
};

} // namespace dsp::circuits
