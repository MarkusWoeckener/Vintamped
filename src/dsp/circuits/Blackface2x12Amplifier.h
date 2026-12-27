#pragma once
#include "dsp/circuits/ChordNewtonMatrix.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/circuits/poweramps/Blackface2x12PowerSupply.h"
#include "dsp/circuits/poweramps/OutputTransformerFluxCore.h"
#include "dsp/circuits/poweramps/PushPullValves.h"
#include "dsp/circuits/poweramps/PhaseInverterAB763.h"
#include "dsp/circuits/poweramps/Tube6L6GC.h"
#include "dsp/circuits/poweramps/VoiceCoil.h"
#include "dsp/circuits/preamps/AB763Tremolo.h"
#include "dsp/circuits/reverb/ReverbDriverTank.h"
#include "dsp/wdf/DataSheet12AX7Table.h"
#include "dsp/wdf/TriodeKorenSmooth.h"
#include "dsp/wdf/TriodeTableC1.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace dsp::circuits {

/**
 * Complete Blackface '65 2x12 electrical path after the Fender AB763 Twin drawing
 * (annotated by R. Robinette; values, sources and assumptions in
 * docs/blackface-2x12-reference.md). Two channels with the original controls: Normal
 * (BRIGHT, VOLUME, TREBLE, MIDDLE, BASS) and Vibrato (BRIGHT, VOLUME, TREBLE, MIDDLE, BASS,
 * REVERB, SPEED, INTENSITY), the four input jacks and the REVERB and VIBRATO pedals.
 *
 * Main network (41 nodes, 19 ports; the part without the pots is inverted once per step size,
 * a control change then inverts only the 12 nodes of the pots):
 *
 *  per channel (n = Normal V1, v = Vibrato V2):
 *    jack --34k (68k || 68k; Input 2: V/2 behind 34k)-- G1 (V1A/V2A grid)
 *    first triode: K1 --1500 || 25u-- 0V, P1 --100k-- D
 *    tone stack: P1 --250p-- TT, TT --(1-t) 250k-- TW --t 250k-- BT (TREBLE 250k-A),
 *                P1 --100k-- A, A --.1-- BT, A --.047-- MD, BT --b 250k-- MD (BASS 250k-A),
 *                MD --m 10k-- 0V (MIDDLE 10k-A)
 *    VOLUME 1M-A: TW --(1-v) 1M-- VW --v 1M-- 0V; BRIGHT: TW --120p-- VW (switch on)
 *  V1B/V2B: grids VWn/VWv, shared cathode KA --820 || 25u-- 0V, anodes --100k-- D
 *  Normal out: P1Bn --.047-- N1 --220k-- Y
 *  Vibrato out: P2Bv --.02-- D2; D2 --(3.3M || 10p)-- G4 (V4B grid, 220k leak);
 *               D2 --500p-- SG (12AT7 reverb driver grid) --1M-- 0V
 *  V4A recovery: grid = tank output coil, shared cathode KE --820 || 25u-- 0V,
 *                P4A --100k-- D, P4A --.003-- RT, RT --(1-r) 100k-- RW --r 100k-- 0V
 *                (REVERB 100k-L), RW --470k-- G4
 *  V4B mixer: P4B --100k-- D, P4B --.1-- X, X --INTENSITY 50k-RA + LDR (AB763Tremolo)-- 0V,
 *             X --220k-- Y
 *  PI (12AT7 long-tailed pair): Y --.001-- GP1, GP1 --1M-- J, GP2 --1M-- J, KP --470-- J,
 *             J --22k-- NT, GP2 --.1-- NT, NT --100-- 0V, NT --820-- 4 ohm speaker tap;
 *             PA1 --82k-- C, PA2 --100k-- C; PA1 --.1-- U2, PA2 --.1-- U1,
 *             U1, U2 --220k-- -52 V bias (the output-transformer phasing that makes the
 *             820 R loop negative, as in the amplifier)
 *
 * Output stage: 4x 6L6GC (Tube6L6GC), two per side, each behind a 1500 grid stopper and a
 * 470 screen resistor (the parallel valves are identical, so one valve law per side carries
 * twice the current), cathodes grounded, output transformer 125A29A with the data of its
 * Hammond drop-in 1750W (2000 CT : 4 ohm, 100 W, DCR 22.8 / 0.41, Lp 2.5 H, leakage 1.31 mH,
 * flux-core saturation), speaker voice coils solved here as a lossy inductance
 * (VoiceCoil: the published C12N impedance), motional back-EMF from the plugin's speaker model.
 *
 * The network's port currents, the anode-to-anode primary voltage and the speaker current
 * are ONE Newton solve: the 820 R feedback into the phase-inverter tail has no unit delay, nor
 * have the 6L6GC screens behind their 470 R (solved inside the valve pair). The supply rails
 * use the stage currents of the previous base step (fastest supply time constant 1k x 20u =
 * 20 ms), the tremolo its LDR conductance from its own sub-rate solve.
 *
 * Time steps follow the signal (issue #117): the base step is 1/96000 s (two samples of the
 * 192 kHz the amplifier is called at), at switching edges it is halved up to twice. At
 * full drive nearly the whole deviation from a time-step-converged solution sits in the few
 * samples around those edges. Capacitors, core flux, primary capacitance, leakage and voice
 * coil use BDF2, which damps the ringing a switching edge leaves under the trapezoidal rule,
 * and BDF3 in runs of base steps. The output is delayed by one sample (5 us).
 */
class Blackface2x12Amplifier {
public:
    using Supply = poweramps::Blackface2x12PowerSupply;
    using T6 = poweramps::Tube6L6GC;

    // Output transformer: Hammond 1750W (listed by Hammond as the 125A29A replacement).
    static constexpr double kPrimaryImpedance = 2000.0, kSecondaryImpedance = 4.0;
    static constexpr double kPrimaryInductance = 2.5, kCopperHalf = 11.4, kSecondaryDCR = 0.41;
    static constexpr double kLeakagePrimary = 1.31e-3;
    static constexpr double kPrimaryCapacitance = 250.0e-12, kCoreLoss = 25.0 * kPrimaryImpedance;
    static constexpr double kRatedPower = 100.0, kRatedFrequency = 70.0, kRatedDistortion = 0.01;
    static constexpr double kGridK = 1.0e-3;                       // 6L6GC grid law per valve, A/V^2
    static constexpr double kGridStopper = 1500.0, kScreenResistor = 470.0;
    static constexpr double kRg0 = 1000.0;                         // triode grid law v^2 / Rg0
    static constexpr double kRfb = 820.0, kRfbShunt = 100.0;
    static constexpr double kBias = -52.0;
    static constexpr double kMaxPrimaryStep = 400.0;               // V per Newton step
    static constexpr double kPrimarySolveStep = 60.0;             // V: larger steps solve the primary alone
    static constexpr double kMaxControlStep = 20.0;               // V per Newton step

    using VoiceCoil = poweramps::VoiceCoil;

    static double coreKneeFluxLinkage() noexcept {
        static const double knee = poweramps::OutputTransformerFluxCore::kneeFromRating(
            kRatedPower, kRatedFrequency, kPrimaryImpedance, kPrimaryInductance, kRatedDistortion);
        return knee;
    }

    Blackface2x12Amplifier() noexcept
        : tube_(&wdf::TriodeTableC1::shared(wdf::data_sheet_12ax7::table)),
          pi_(poweramps::make12AT7SectionParams()) {
        knee_ = coreKneeFluxLinkage();
        n_ = std::sqrt(kPrimaryImpedance / kSecondaryImpedance);
        trem_.setBiasTapVoltage(kBias);
    }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        group_ = rate_ >= 176400.0 ? 2 : 1;
        baseRate_ = rate_ / group_;
        supply_.prepare(baseRate_);
        trem_.prepare(baseRate_);
        reverb_.prepare(baseRate_);
        invalidateRest();
        reset();
    }

    // --- Original controls (rotation 0..1, switches) ---
    void setNormalVolume(double v) noexcept { setPot(volume_[0], v); }
    void setNormalTreble(double v) noexcept { setPot(treble_[0], v); }
    void setNormalMiddle(double v) noexcept { setPot(middle_[0], v); }
    void setNormalBass(double v) noexcept { setPot(bass_[0], v); }
    void setNormalBright(bool on) noexcept { setSwitch(bright_[0], on); }
    void setVibratoVolume(double v) noexcept { setPot(volume_[1], v); }
    void setVibratoTreble(double v) noexcept { setPot(treble_[1], v); }
    void setVibratoMiddle(double v) noexcept { setPot(middle_[1], v); }
    void setVibratoBass(double v) noexcept { setPot(bass_[1], v); }
    void setVibratoBright(bool on) noexcept { setSwitch(bright_[1], on); }
    void setReverb(double v) noexcept { setPot(reverbPot_, v); }
    void setSpeed(double v) noexcept { trem_.setSpeed(static_cast<float>(v)); }
    void setIntensity(double v) noexcept { trem_.setIntensity(static_cast<float>(v)); }
    /// REVERB pedal: true = reverb on (open); closed grounds the recovery grid.
    void setReverbPedal(bool on) noexcept { reverbOn_ = on; }
    /// VIBRATO pedal: true = tremolo on.
    void setVibratoPedal(bool on) noexcept { trem_.setFootswitch(on); }
    /// 0 Vibrato In 1, 1 Normal In 1, 2 both In 1 (Y cable), 3 Vibrato In 2, 4 Normal In 2.
    void setInputChannel(int c) noexcept {
        c = std::clamp(c, 0, 4);
        if (c == channel_) return;
        channel_ = c;
        idleHold_ = static_cast<int>(kIdleHold * baseRate_);
    }
    void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(re, 0.05); le_ = std::max(le, 0.0); }

    /// Solves both channels jointly even if one has no guitar (reference for tests).
    void setJointSolveForTest(bool joint) noexcept { jointOnly_ = joint; }

    double getNormalVolume() const noexcept { return volume_[0]; }
    double getVibratoVolume() const noexcept { return volume_[1]; }
    double getReverb() const noexcept { return reverbPot_; }
    int getInputChannel() const noexcept { return channel_; }

    /// DC operating point at the settled supply; all states set to it.
    void reset() noexcept {
        Supply::Rails rails{460.0, 458.0, 450.0, 410.0};
        double phase = 0.0;
        for (int pass = 0; pass < 4; ++pass) {
            solveDc(rails);
            const Supply::Loads loads = currentLoads(rails);
            supply_.reset(rails, loads.screen + loads.phaseInverter + loads.preamp, phase);
            const int steps = static_cast<int>(baseRate_ * (pass == 0 ? 1.5 : 0.5));
            const int avgFrom = steps - static_cast<int>(baseRate_ / 60.0);
            double sum[4] = {0, 0, 0, 0};
            for (int k = 0; k < steps; ++k) {
                const auto r = supply_.processSample(loads);
                if (k >= avgFrom) { sum[0] += r.plate; sum[1] += r.screen; sum[2] += r.phaseInverter; sum[3] += r.preamp; }
            }
            const double cnt = static_cast<double>(steps - avgFrom);
            phase = supply_.getMainsPhase();
            rails = {sum[0] / cnt, sum[1] / cnt, sum[2] / cnt, sum[3] / cnt};
        }
        idleRails_ = rails;
        rails_ = supply_.getRails();
        solveDc(rails_);
        secondary_ = 0.0;
        State& st = state_[0];
        for (double& y : st.y) y = 0.0;
        st.t = 0.0;
        for (int c = 0; c < NC; ++c) st.y[c] = nodeV(v_, capA_[c]) - nodeV(v_, capB_[c]);
        for (int p = 0; p < P; ++p) st.y[YPort + p] = ports_[p];
        for (int q = 0; q < Q; ++q) st.y[YCtrl + q] = nodeV(v_, kCtrlA[q]) - nodeV(v_, kCtrlB[q]);
        state_[1] = state_[2] = st; state_[1].t = -1.0; state_[2].t = -2.0;
        level_ = equal_ = count_ = 0;
        envelope_ = 0.0;
        for (double& u : in_) u = 0.0;
        for (double& u : emf_) u = 0.0;
        for (double& u : out_) u = 0.0;
        quiescentPlate_ = 0.5 * (ia1_ + ia2_);
        quiescentScreen_ = 0.5 * (ig21_ + ig22_);
        lastLoads_ = currentLoads(rails_);
        failures_ = 0;
        // Slopes of the first and second 12AX7 stage at idle (the same in both channels).
        for (int k = 0; k < 2; ++k) {
            const double* y = state_[0].y + YCtrl + 4 * k;
            const double vg[4] = {y[0], y[0], y[0], y[0]}, vp[4] = {y[1], y[1], y[1], y[1]};
            double ia[4], gm[4], gp[4];
            tube_->eval4(vg, vp, ia, gm, gp);
            if (gm[0] != idleGm_[k] || gp[0] != idleGp_[k]) { idleGm_[k] = gm[0]; idleGp_[k] = gp[0]; invalidateRest(); }
        }
        idleHold_ = 0;
    }

    /**
     * @param input   input-jack voltage (V, after the plugin's input coupling)
     * @param backEMF speaker motional EMF (V) from the plugin's speaker model
     * @return speaker terminal voltage (V)
     */
    float processSample(float input, float backEMF) noexcept {
        in_[3 + count_] = static_cast<double>(input);
        emf_[3 + count_] = static_cast<double>(backEMF);
        if (++count_ == group_) {
            count_ = 0;
            processGroup();
            for (int i = 0; i < 3; ++i) { in_[i] = in_[group_ + i]; emf_[i] = emf_[group_ + i]; }
        }
        return static_cast<float>(out_[count_]);
    }

    // --- Diagnostics ---
    enum Node {
        G1n = 0, K1n, P1n, TTn, TWn, BTn, An, MDn, VWn,
        G1v, K1v, P1v, TTv, TWv, BTv, Av, MDv, VWv,
        KA, PBn, N1, PBv, D2, SG, G4, KE, P4A, RT, RW, P4B, X, Y,
        GP1, GP2, KP, J, NT, PA1, PA2, U1, U2, N
    };
    double node(int n) const noexcept { return nodeV(v_, n); }
    const Supply& getSupply() const noexcept { return supply_; }
    const Supply::Rails& getRails() const noexcept { return rails_; }
    const Supply::Rails& getIdleRails() const noexcept { return idleRails_; }
    const preamps::AB763Tremolo& getTremolo() const noexcept { return trem_; }
    const reverb::ReverbDriverTank& getReverbPath() const noexcept { return reverb_; }
    double getTankOutput() const noexcept { return vTank_; }
    void clearSprings() noexcept { reverb_.clearSprings(); vTank_ = 0.0; }
    /// Current of ONE valve on side 0 (PI 82k plate) or side 1 (100k plate).
    double getPlateCurrent(int side) const noexcept { return side == 0 ? ia1_ : ia2_; }
    double getScreenCurrent(int side) const noexcept { return side == 0 ? ig21_ : ig22_; }
    double getPlateVoltage(int side) const noexcept { return side == 0 ? va1_ : va2_; }
    double getScreenVoltage(int side) const noexcept { return rails_.screen - kScreenResistor * (side == 0 ? ig21_ : ig22_); }
    double getQuiescentPlateCurrent() const noexcept { return quiescentPlate_; }
    double getQuiescentScreenCurrent() const noexcept { return quiescentScreen_; }
    double getPrimaryVoltage() const noexcept { return state_[head_].y[YVaa]; }
    double getFluxLinkage() const noexcept { return state_[head_].y[YLam]; }
    double getKneeFluxLinkage() const noexcept { return knee_; }
    double getSpeakerCurrent() const noexcept { return state_[head_].y[YIs]; }
    double getSecondary() const noexcept { return secondary_; }
    double getNodeXConductance() const noexcept { return gX_; }
    unsigned getFailures() const noexcept { return failures_; }
    /// True while the channel without a guitar is kept out of the joint solve.
    bool channelIdle() const noexcept { return idle_ >= 0; }
    int getIterations() const noexcept { return iterations_; }

private:
    static constexpr int P = 19;   // ports
    static constexpr int Q = 20;   // controlling voltages
    static constexpr int NC = 36;  // capacitors
    // With the guitar in one channel only, the two stages of the other channel idle. They are
    // linearized at their operating point inside the network; the rest of their current is a
    // source, checked after every step against the valve law with the Newton tolerance. The
    // joint solve then has the ports and controls below (the first four belong to the channel
    // in use), which costs a quarter less.
    static constexpr int PI = P - 4, QI = Q - 4;
    static constexpr int kIdleTries = 4;
    static constexpr double kIdleGrid = -0.3, kIdleHold = 0.25;   // V: no grid current near; s with both channels after a change
    /// Port / control of the full set for entry i of the set in use (idle < 0: both channels solved).
    static constexpr int fullIndex(int idle, int i) noexcept { return idle < 0 ? i : i < 4 ? i + (i > 1 ? 2 : 0) + 2 * (1 - idle) : i + 4; }
    static constexpr int idleIndex(int idle, int i) noexcept { return i + (i > 1 ? 2 : 0) + 2 * idle; }
    static constexpr double kRin = 34000.0, kRa = 100.0e3, kCk = 25.0e-6;

    // Ports (current from node A to node B):
    //  0/1 V1A anode/grid, 2/3 V2A, 4/5 V1B, 6/7 V2B, 8 V4A anode, 9/10 V4B, 11/12 PI 82k
    //  section, 13/14 PI 100k section, 15 driver grid, 16/17 power grids (U1/U2), 18 LDR.
    static constexpr int kPortA[P] = {P1n, G1n, P1v, G1v, PBn, VWn, PBv, VWv, P4A, P4B, G4,
                                      PA1, GP1, PA2, GP2, SG, U1, U2, X};
    static constexpr int kPortB[P] = {K1n, K1n, K1v, K1v, KA, KA, KA, KA, KE, KE, KE,
                                      KP, KP, KP, KP, -1, -1, -1, -1};
    // Controls: 0/1 V1A g-k, p-k; 2/3 V2A; 4/5 V1B; 6/7 V2B; 8/9 V4A (grid = tank, added as
    // offset); 10/11 V4B; 12/13 PI 82k; 14/15 PI 100k; 16 driver grid; 17/18 U1/U2; 19 X.
    static constexpr int kCtrlA[Q] = {G1n, P1n, G1v, P1v, VWn, PBn, VWv, PBv, -1, P4A, G4, P4B,
                                      GP1, PA1, GP2, PA2, SG, U1, U2, X};
    static constexpr int kCtrlB[Q] = {K1n, K1n, K1v, K1v, KA, KA, KA, KA, KE, KE, KE, KE,
                                      KP, KP, KP, KP, -1, -1, -1, -1};
    static constexpr int kPortCtrl[P][2] = {{0, 1}, {0, -1}, {2, 3}, {2, -1}, {4, 5}, {4, -1}, {6, 7}, {6, -1},
                                            {8, 9}, {10, 11}, {10, -1}, {12, 13}, {12, -1}, {14, 15}, {14, -1},
                                            {16, -1}, {17, -1}, {18, -1}, {19, -1}};
    static constexpr bool kAlwaysActive[P] = {true, false, true, false, true, false, true, false,
                                              true, true, false, true, false, true, false,
                                              false, false, false, true};

    using Valve = poweramps::LoadedValve;

    static constexpr bool kAnodeControl[Q] = {false, true, false, true, false, true, false, true, false, true,
                                              false, true, false, true, false, true, false, false, false, false};
    static constexpr int NP = (N + 3) / 4 * 4;
    /// Nodes the pots and BRIGHT switches connect to; all other elements of the network are fixed.
    static constexpr int NV = 12, NF = N - NV;
    static constexpr int kPotNode[NV] = {TTn, TWn, BTn, MDn, VWn, TTv, TWv, BTv, MDv, VWv, RT, RW};
    static constexpr int kBrightCap[2] = {4, 9};   // their capacitors
    // Step control. Level l solves with base rate 2^l. A step is repeated with a smaller one when the
    // solution differs from the parabola through the last three states by more than these voltages.
    // Levels above kMaxLevel are used only where the Newton solve does not converge.
    static constexpr int kMaxLevel = 2, kRescueLevel = 6, kLevels = kRescueLevel + 1;
    static constexpr double kTolPrimary = 10.0, kTolGrid = 0.5, kTolAnode = 50.0, kTolDriverGrid = 50.0, kTolPowerGrid = 10.0;

    static constexpr double kNewtonCurrent = 1.0e-6, kNewtonPrimary = 1.0;   // A, V: Newton error accepted at full swing
    // Both tolerances follow the level of the primary voltage (peak, falling with kEnvelopeFall per
    // base step), so a quiet signal is solved as exactly as a loud one, relative to itself.
    static constexpr double kEnvelopeFall = 0.9995, kFullSwing = 1000.0, kMinSize = 1.0e-3;

    /// Below this share of the tolerance the step doubles. A small share keeps a steady tone at one
    /// step size; changing back and forth costs accuracy.
    static constexpr double kGrow = 0.05;

    static double controlTolerance(int q) noexcept {
        return q == 16 ? kTolDriverGrid : q >= 17 ? kTolPowerGrid : kAnodeControl[q] ? kTolAnode : kTolGrid;
    }

    /// Everything that depends on the step size, by columns in whole AVX2 lane groups.
    struct Net {
        alignas(32) double R[N][NP] = {};     // [source node][node]
        alignas(32) double Rn[P][NP] = {};    // [port][node]
        alignas(32) double rfb[NP] = {};
        alignas(32) double Kc[P][Q] = {};     // [port][control]
        alignas(32) double kfb[Q] = {};
        // The network without its pots, eliminated down to the pot nodes: inverse R = rest + to S^-1 from,
        // with S = core + the pot conductances.
        alignas(32) double rest[N][NP] = {};  // [source node][node]
        alignas(32) double to[NV][NP] = {};   // [pot node][node]
        alignas(32) double from[N][NV] = {};  // [source node][pot node]
        double core[NV][NV] = {};
        ChordNewtonMatrix<P, float> matrix;
        ChordNewtonMatrix<PI, float> idleMatrix;
        double fs = 0.0, a0 = 1.5;
        bool valid = false, restValid = false;
    };
    /// One solved time: capacitor voltages, flux, primary voltage, speaker current, currents of
    /// the voice-coil sections, speaker voltage, port currents, controls.
    enum { YLam = NC, YVaa, YIs, YCoil, YSec = YCoil + VoiceCoil::kSections, YPort = NC + 8, YCtrl = YPort + 20, YCount = YCtrl + Q };
    struct State { alignas(32) double y[YCount] = {}; double t = 0.0; };

    /// One 6L6GC behind its share of the primary copper (two valves per half: va = vBase -
    /// Rcu * 2 ia), cathode grounded, screen at vs.
    static Valve valve(double vg, double vs, double vBase, double guess) noexcept {
        return poweramps::solveLoadedValve<T6>({vg, vs, vBase, guess}, 2.0 * kCopperHalf);
    }

    /// Internal grid voltage behind the 1500 R stopper for node voltage u (grid law k g^2):
    /// g + Rs k g^2 = u. Returns g and dg/du.
    static void stopperGrid(double u, double& g, double& dg) noexcept {
        if (u <= 0.0) { g = u; dg = 1.0; return; }
        constexpr double a = kGridStopper * kGridK;
        const double s = std::sqrt(1.0 + 4.0 * a * u);
        g = (s - 1.0) / (2.0 * a);
        dg = 1.0 / s;
    }

    static double nodeV(const std::array<double, N>& v, int n) noexcept { return n < 0 ? 0.0 : v[n]; }

    void setPot(double& slot, double v) noexcept {
        v = std::clamp(v, 0.0, 1.0);
        if (v == slot) return;
        slot = v;
        invalidateNets();
    }
    void setSwitch(bool& slot, bool on) noexcept {
        if (on == slot) return;
        slot = on;
        invalidateNets();
    }

    Supply::Loads currentLoads(const Supply::Rails& r) const noexcept {
        const double vd = r.preamp, vc = r.phaseInverter;
        const double pre = (vd - v_[P1n]) / kRa + (vd - v_[P1v]) / kRa + (vd - v_[PBn]) / kRa + (vd - v_[PBv]) / kRa
                         + (vd - v_[P4A]) / kRa + (vd - v_[P4B]) / kRa;
        const double pi = (vc - v_[PA1]) / 82.0e3 + (vc - v_[PA2]) / 100.0e3;
        return {2.0 * (ia1_ + ia2_), 2.0 * (ig21_ + ig22_) + reverb_.supplyCurrent() + trem_.getSupplyCurrent(), pi, pre};
    }

    void addSources(std::array<double, N>& b, double vIn, double vD, double vC) const noexcept {
        static constexpr double kNorm[5] = {0.0, 1.0, 1.0, 0.0, 0.5};
        static constexpr double kVib[5] = {1.0, 0.0, 1.0, 0.5, 0.0};
        b[G1n] += kNorm[channel_] * vIn / kRin;
        b[G1v] += kVib[channel_] * vIn / kRin;
        b[P1n] += vD / kRa; b[P1v] += vD / kRa; b[PBn] += vD / kRa; b[PBv] += vD / kRa;
        b[P4A] += vD / kRa; b[P4B] += vD / kRa;
        b[PA1] += vC / 82.0e3; b[PA2] += vC / 100.0e3;
        b[U1] += kBias / 220.0e3; b[U2] += kBias / 220.0e3;
    }

    /// After a control change.
    void invalidateNets() noexcept { for (Net& net : nets_) net.valid = false; }
    /// After a change of the step rate, of the idle channel or of its slopes.
    void invalidateRest() noexcept { for (Net& net : nets_) net.valid = net.restValid = false; }

    /// Inverse of the left half of a in its right half (Gauss-Jordan, partial pivot).
    template <int M>
    static void invert(double (&a)[M][2 * M]) noexcept {
        for (int c = 0; c < M; ++c) {
            int p = c;
            for (int r = c + 1; r < M; ++r) if (std::abs(a[r][c]) > std::abs(a[p][c])) p = r;
            if (p != c) for (int k = 0; k < 2 * M; ++k) std::swap(a[c][k], a[p][k]);
            const double inv = 1.0 / a[c][c];
            for (int k = 0; k < 2 * M; ++k) a[c][k] *= inv;
            for (int r = 0; r < M; ++r) if (r != c && a[r][c] != 0.0) {
                const double f = a[r][c];
                for (int k = 0; k < 2 * M; ++k) a[r][k] -= f * a[c][k];
            }
        }
    }

    static constexpr double kCapGround = 1.0e-12;   // S: a capacitor in the DC network

    /// Everything but the pots and the BRIGHT capacitors, eliminated down to the pot nodes.
    void buildRest(Net& net, double fs, double a0) noexcept {
        const bool dc = fs == 0.0;
        const int idle = dc ? -1 : idle_;
        for (auto& row : G_) row.fill(0.0);
        auto stamp = [&](int a, int bn, double g) {
            if (a >= 0) G_[a][a] += g;
            if (bn >= 0) G_[bn][bn] += g;
            if (a >= 0 && bn >= 0) { G_[a][bn] -= g; G_[bn][a] -= g; }
        };
        const int chG[2] = {G1n, G1v}, chK[2] = {K1n, K1v}, chP[2] = {P1n, P1v}, chA[2] = {An, Av};
        for (int c = 0; c < 2; ++c) {
            stamp(chG[c], -1, 1.0 / kRin);
            stamp(chK[c], -1, 1.0 / 1500.0);
            stamp(chP[c], -1, 1.0 / kRa);                       // to D (Norton)
            stamp(chP[c], chA[c], 1.0 / 100.0e3);
        }
        stamp(KA, -1, 1.0 / 820.0);
        stamp(PBn, -1, 1.0 / kRa);
        stamp(N1, Y, 1.0 / 220.0e3);
        stamp(PBv, -1, 1.0 / kRa);
        stamp(D2, G4, 1.0 / 3.3e6);
        stamp(SG, -1, 1.0 / 1.0e6);
        stamp(G4, -1, 1.0 / 220.0e3);
        stamp(KE, -1, 1.0 / 820.0);
        stamp(P4A, -1, 1.0 / kRa);
        stamp(RW, G4, 1.0 / 470.0e3);
        stamp(P4B, -1, 1.0 / kRa);
        stamp(X, Y, 1.0 / 220.0e3);
        stamp(GP1, J, 1.0 / 1.0e6);
        stamp(GP2, J, 1.0 / 1.0e6);
        stamp(KP, J, 1.0 / 470.0);
        stamp(J, NT, 1.0 / 22.0e3);
        stamp(NT, -1, 1.0 / kRfbShunt);
        stamp(NT, -1, 1.0 / kRfb);                      // to the speaker (source in the solve)
        stamp(PA1, -1, 1.0 / 82.0e3);
        stamp(PA2, -1, 1.0 / 100.0e3);
        stamp(U1, -1, 1.0 / 220.0e3);
        stamp(U2, -1, 1.0 / 220.0e3);
        const int ca[NC] = {K1n, P1n, An, An, TWn,
                            K1v, P1v, Av, Av, TWv,
                            KA, PBn, PBv, D2, D2, KE, P4A, P4B, Y, GP2, PA1, PA2,
                            G1n, G1n, G1v, G1v, VWn, VWn, VWv, VWv, G4, G4,
                            GP1, GP1, GP2, GP2};
        const int cb[NC] = {-1, TTn, BTn, MDn, VWn,
                            -1, TTv, BTv, MDv, VWv,
                            -1, N1, D2, G4, SG, -1, RT, X, GP1, NT, U2, U1,
                            K1n, P1n, K1v, P1v, KA, PBn, KA, PBv, KE, P4B,
                            KP, PA1, KP, PA2};
        const double C[NC] = {kCk, 250.0e-12, 0.1e-6, 0.047e-6, 0.0,
                              kCk, 250.0e-12, 0.1e-6, 0.047e-6, 0.0,
                              kCk, 0.047e-6, 0.02e-6, 10.0e-12, 500.0e-12, kCk, 0.003e-6, 0.1e-6, 0.001e-6, 0.1e-6, 0.1e-6, 0.1e-6,
                              1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12,
                              2.2e-12, 1.5e-12, 2.2e-12, 1.5e-12};
        for (int c = 0; c < NC; ++c) {
            capA_[c] = ca[c]; capB_[c] = cb[c];
            if (c == kBrightCap[0] || c == kBrightCap[1]) continue;
            capC_[c] = C[c];
            stamp(ca[c], cb[c], dc ? kCapGround : a0 * C[c] * fs);
        }
        if (idle >= 0)
            for (int k = 0; k < 2; ++k) {
                const int a = kPortA[idleIndex(idle, 2 * k)], c = kPortB[idleIndex(idle, 2 * k)], g = kCtrlA[idleIndex(idle, 2 * k)];
                const double gm = idleGm_[k], gp = idleGp_[k];
                G_[a][g] += gm; G_[a][a] += gp; G_[a][c] -= gm + gp;
                G_[c][g] -= gm; G_[c][a] -= gp; G_[c][c] += gm + gp;
            }

        // F = fixed nodes, V = pot nodes: rest = G_FF^-1, to = -G_FF^-1 G_FV (1 at the pot node
        // itself), from = -G_VF G_FF^-1 (likewise), core = G_VV - G_VF G_FF^-1 G_FV.
        int fixed[NF], count = 0;
        for (int n = 0; n < N; ++n)
            if (std::find(kPotNode, kPotNode + NV, n) == kPotNode + NV) fixed[count++] = n;
        for (int r = 0; r < NF; ++r) for (int c = 0; c < NF; ++c) { work_[r][c] = G_[fixed[r]][fixed[c]]; work_[r][NF + c] = r == c ? 1.0 : 0.0; }
        invert(work_);
        for (auto& column : net.rest) for (double& v : column) v = 0.0;
        for (auto& column : net.to) for (double& v : column) v = 0.0;
        for (auto& column : net.from) for (double& v : column) v = 0.0;
        for (int r = 0; r < NF; ++r) for (int c = 0; c < NF; ++c) net.rest[fixed[c]][fixed[r]] = work_[r][NF + c];
        for (int v = 0; v < NV; ++v) {
            const int n = kPotNode[v];
            net.to[v][n] = net.from[n][v] = 1.0;
            for (int r = 0; r < NF; ++r) {
                double t = 0.0, f = 0.0;
                for (int k = 0; k < NF; ++k) { t -= work_[r][NF + k] * G_[fixed[k]][n]; f -= G_[n][fixed[k]] * work_[k][NF + r]; }
                net.to[v][fixed[r]] = t;
                net.from[fixed[r]][v] = f;
            }
        }
        for (int r = 0; r < NV; ++r)
            for (int c = 0; c < NV; ++c) {
                double s = G_[kPotNode[r]][kPotNode[c]];
                for (int k = 0; k < NF; ++k) s += G_[kPotNode[r]][fixed[k]] * net.to[c][fixed[k]];
                net.core[r][c] = s;
            }
        net.restValid = true;
    }

    /// fs = steps per second, 0 for the DC network; a0 = leading coefficient of the BDF formula.
    void build(Net& net, double fs, double a0) noexcept {
        if (!net.restValid) buildRest(net, fs, a0);
        const bool dc = fs == 0.0;
        const int idle = dc ? -1 : idle_;
        double S[NV][2 * NV] = {};
        for (int r = 0; r < NV; ++r) { for (int c = 0; c < NV; ++c) S[r][c] = net.core[r][c]; S[r][NV + r] = 1.0; }
        // a, b: places in kPotNode.
        auto stamp = [&](int a, int b, double g) {
            S[a][a] += g;
            if (b >= 0) { S[b][b] += g; S[a][b] -= g; S[b][a] -= g; }
        };
        auto clampPot = [](double x) { return std::clamp(x, 1.0e-4, 1.0 - 1.0e-4); };
        for (int c = 0; c < 2; ++c) {
            const double t = clampPot(pedals::taper::audio(treble_[c]));
            const double bs = clampPot(pedals::taper::audio(bass_[c]));
            const double md = clampPot(pedals::taper::audio(middle_[c]));
            const double vol = clampPot(pedals::taper::audio(volume_[c]));
            const int TT = 5 * c, TW = TT + 1, BT = TT + 2, MD = TT + 3, VW = TT + 4;
            stamp(TT, TW, 1.0 / ((1.0 - t) * 250.0e3));
            stamp(TW, BT, 1.0 / (t * 250.0e3));
            stamp(BT, MD, 1.0 / (bs * 250.0e3));
            stamp(MD, -1, 1.0 / (md * 10.0e3));
            stamp(TW, VW, 1.0 / ((1.0 - vol) * 1.0e6));
            stamp(VW, -1, 1.0 / (vol * 1.0e6));
            const double bright = bright_[c] ? 120.0e-12 : 0.0;
            capC_[kBrightCap[c]] = bright;
            stamp(TW, VW, dc ? kCapGround : a0 * bright * fs);
        }
        const double rv = clampPot(reverbPot_);
        stamp(10, 11, 1.0 / ((1.0 - rv) * 100.0e3));
        stamp(11, -1, 1.0 / (rv * 100.0e3));
        invert(S);

        alignas(32) double toS[NV][NP] = {};   // to S^-1
        for (int c = 0; c < NV; ++c)
            for (int v = 0; v < NV; ++v) {
                const double s = S[v][NV + c];
                for (int r = 0; r < NP; ++r) toS[c][r] += net.to[v][r] * s;
            }
        for (int c = 0; c < N; ++c) {
            alignas(32) double column[NP];
            for (int r = 0; r < NP; ++r) column[r] = net.rest[c][r];
            for (int v = 0; v < NV; ++v) {
                const double s = net.from[c][v];
                if (s == 0.0) continue;
                for (int r = 0; r < NP; ++r) column[r] += toS[v][r] * s;
            }
            for (int r = 0; r < NP; ++r) net.R[c][r] = column[r];
        }
        for (int r = 0; r < NP; ++r) net.rfb[r] = net.R[NT][r] / kRfb;
        if (idle < 0) gains<P, Q>(net, net.matrix, idle); else gains<PI, QI>(net, net.idleMatrix, idle);
        net.fs = fs;
        net.a0 = a0;
        net.valid = true;
    }

    /// Port and control gains of the set in use.
    template <int Pn, int Qn, class Matrix>
    void gains(Net& net, Matrix& matrix, int idle) noexcept {
        double Kc[Qn][Pn], kfb[Qn];
        int ctrl[Pn][2];
        for (int p = 0; p < Pn; ++p) {
            const int f = fullIndex(idle, p), a = kPortA[f], b = kPortB[f];
            for (int r = 0; r < NP; ++r) net.Rn[p][r] = (b >= 0 ? net.R[b][r] : 0.0) - net.R[a][r];
            for (int k = 0; k < 2; ++k) {
                ctrl[p][k] = -1;
                for (int q = 0; q < Qn; ++q) if (fullIndex(idle, q) == kPortCtrl[f][k]) ctrl[p][k] = q;
            }
        }
        for (int q = 0; q < Qn; ++q) {
            const int a = kCtrlA[fullIndex(idle, q)], b = kCtrlB[fullIndex(idle, q)];
            for (int p = 0; p < Pn; ++p) net.Kc[p][q] = Kc[q][p] = (a >= 0 ? net.Rn[p][a] : 0.0) - (b >= 0 ? net.Rn[p][b] : 0.0);
            net.kfb[q] = kfb[q] = (a >= 0 ? net.rfb[a] : 0.0) - (b >= 0 ? net.rfb[b] : 0.0);
        }
        matrix.setGains(Kc, kfb, ctrl, Qn - 3, Qn - 2);
    }

    /// Currents of the two idle stages at their controls: anode, grid, anode, grid.
    void idleCurrents(const double (&c)[4], double (&f)[4]) const noexcept {
        const double vg[4] = {c[0], c[2], c[0], c[2]}, vp[4] = {c[1], c[3], c[1], c[3]};
        double ia[4], gm[4], gp[4];
        tube_->eval4(vg, vp, ia, gm, gp);
        for (int k = 0; k < 2; ++k) { f[2 * k] = ia[k]; f[2 * k + 1] = c[2 * k] > 0.0 ? c[2 * k] * c[2 * k] / kRg0 : 0.0; }
    }
    /// Anode current already inside the network.
    double idleLinear(const double (&c)[4], int k) const noexcept { return idleGm_[k] * c[2 * k] + idleGp_[k] * c[2 * k + 1]; }

    void setIdle(int idle) noexcept {
        if (idle == idle_) return;
        idle_ = idle;
        invalidateRest();
    }
    /// The channel without a guitar, -1 while both are in use or its stages are away from idle.
    void chooseIdle() noexcept {
        if (idleHold_ > 0) { --idleHold_; setIdle(-1); return; }
        const int unused = channel_ == 2 || jointOnly_ ? -1 : channel_ == 1 || channel_ == 4 ? 1 : 0;
        if (unused == idle_) return;
        if (unused >= 0) {
            const double* y = state_[head_].y + YCtrl;
            if (y[idleIndex(unused, 0)] > kIdleGrid || y[idleIndex(unused, 2)] > kIdleGrid) { setIdle(-1); return; }
        }
        setIdle(unused);
    }

    /// Port currents and their nonzero derivatives d[p][0..1] with respect to the port's
    /// controls (anode ports: g-k, p-k; grid ports: their one control).
    template <int Pn>
    void portCurrents(const double* c, double (&f)[Pn], double (&d)[Pn][2]) noexcept {
        constexpr int o = P - Pn, S = o == 0 ? 8 : 6, S7 = S - 2;   // stages, 12AX7 stages
        // {anode port, grid port or -1, g-k control, p-k control}
        static constexpr int full[8][4] = {{0, 1, 0, 1}, {2, 3, 2, 3}, {4, 5, 4, 5}, {6, 7, 6, 7},
                                           {8, -1, 8, 9}, {9, 10, 10, 11}, {11, 12, 12, 13}, {13, 14, 14, 15}};
        static constexpr auto stage = [] {
            std::array<std::array<int, 4>, S> s{};
            for (int i = 0; i < S; ++i)
                for (int k = 0; k < 4; ++k) {
                    const int v = full[i < S - 4 ? i : i + 8 - S][k];
                    s[i][k] = i < S - 4 || v < 0 ? v : v - o;
                }
            return s;
        }();
        // The 12AX7 stages in groups of four table lanes (six stages: the last two lanes repeat the last one).
        double ia6[8], gm6[8], gp6[8];
        {
            double vg[8], vp[8];
            for (int i = 0; i < (S7 + 3) / 4 * 4; ++i) { const int k = i < S7 ? i : S7 - 1; vg[i] = c[stage[k][2]]; vp[i] = c[stage[k][3]]; }
            tube_->eval4(vg, vp, ia6, gm6, gp6);
            if constexpr (S7 > 4) tube_->eval4(vg + 4, vp + 4, ia6 + 4, gm6 + 4, gp6 + 4);
        }
        double iaP[2], gmP[2], gpP[2];
        {
            const double vg[2] = {c[12 - o], c[14 - o]}, vp[2] = {c[13 - o], c[15 - o]};
            pi_.eval2(vg, vp, iaP, gmP, gpP);
        }
        for (int i = 0; i < S; ++i) {
            const auto& s = stage[i];
            const int p = s[0], gp = s[1], g = s[2];
            double ia, gm, gpl;
            if (i >= S7) { ia = iaP[i - S7]; gm = gmP[i - S7]; gpl = gpP[i - S7]; }
            else { ia = ia6[i]; gm = gm6[i]; gpl = gp6[i]; }
            f[p] = ia; d[p][0] = gm; d[p][1] = gpl;
            if (gp >= 0) {
                const double vgk = c[g];
                f[gp] = vgk > 0.0 ? vgk * vgk / kRg0 : 0.0;
                d[gp][0] = vgk > 0.0 ? 2.0 * vgk / kRg0 : 0.0;
                d[gp][1] = 0.0;
            }
        }
        double ig, dig;
        reverb_.gridCurrent(c[16 - o], ig, dig);
        f[15 - o] = ig; d[15 - o][0] = dig; d[15 - o][1] = 0.0;
        for (int k = 0; k < 2; ++k) {
            double g, dg;
            stopperGrid(c[17 - o + k], g, dg);
            // Two valves per side, each kGridK g^2 behind its own stopper.
            f[16 - o + k] = g > 0.0 ? 2.0 * kGridK * g * g : 0.0;
            d[16 - o + k][0] = g > 0.0 ? 4.0 * kGridK * g * dg : 0.0;
            d[16 - o + k][1] = 0.0;
        }
        f[18 - o] = gX_ * c[19 - o]; d[18 - o][0] = gX_; d[18 - o][1] = 0.0;
    }

    /// Share of full swing the Newton tolerances are scaled with.
    double newtonSize() const noexcept { return std::clamp(envelope_ / kFullSwing, kMinSize, 1.0); }

    /// Joint Newton: port currents and the anode-to-anode primary voltage. The speaker
    /// current is linear in the primary voltage (secondary loop) and is eliminated.
    template <int Pn, int Qn, class Matrix>
    bool solveStep(Net& net, Matrix& matrix_, const std::array<double, N>& b, const double* y1, const double* past, const double* guess,
                   double vTank, double emf, bool last, State& out) noexcept {
        const double fs = net.fs;
        const auto& RT_ = net.R; const auto& RnT_ = net.Rn; const auto& rfbP_ = net.rfb;
        const auto& KcT_ = net.Kc; const auto& kfb_ = net.kfb;
        constexpr int o = P - Pn;
        // The gains of the set in use, kAlwaysActive of its ports.
        struct Active { bool v[Pn] = {}; constexpr Active() noexcept { for (int p = 0; p < Pn; ++p) v[p] = kAlwaysActive[p < 4 ? p : p + o]; } };
        static constexpr Active active;
        const double B1 = rails_.plate;
        // The same BDF formula for flux, primary capacitance and speaker current as for the network
        // capacitors: dy/dt = fs (a0 y - past), past = the weighted earlier values.
        const double gL = net.a0 * fs, hL = past[YLam] / net.a0;
        const double gCw = net.a0 * fs * kPrimaryCapacitance, jCw = fs * kPrimaryCapacitance * past[YVaa];
        const double gCore = 1.0 / kCoreLoss;
        const double lks = kLeakagePrimary / (n_ * n_);
        const double hIs = fs * past[YIs];
        // Voice coil: u = zc is - hc. Each section: i_L = gain is + hist, u = R (is - i_L).
        const double coilSize = le_ / VoiceCoil::kLe, l0 = VoiceCoil::kL0 * coilSize;
        double zc = l0 * net.a0 * fs, hc = l0 * hIs, coilGain[VoiceCoil::kSections], coilHist[VoiceCoil::kSections];
        for (int m = 0; m < VoiceCoil::kSections; ++m) {
            const double xl = VoiceCoil::kL[m] * fs, d = 1.0 / (VoiceCoil::kR[m] + xl * net.a0);
            coilGain[m] = VoiceCoil::kR[m] * d;
            coilHist[m] = xl * past[YCoil + m] * d;
            zc += coilSize * VoiceCoil::kR[m] * xl * net.a0 * d;
            hc += coilSize * VoiceCoil::kR[m] * coilHist[m];
        }
        const double zl = kSecondaryDCR + re_ + lks * net.a0 * fs + zc, hl = lks * hIs + hc;
        // Secondary loop: vaa / n - zl is + hl - emf = 0  ->  is = sA vaa + sB
        const double sA = 1.0 / (n_ * zl), sB = (hl - emf) / zl;
        // Speaker terminal (feedback source): vsec = zsp is + hsp = tA vaa + tB
        const double zsp = re_ + zc, hsp = emf - hc;
        const double tA = zsp * sA, tB = zsp * sB + hsp;

        std::array<double, N> v0{};
        alignas(32) double v0p[NP] = {};
#if defined(__AVX2__)
        {
            // Four nodes per AVX2 register.
            __m256d acc[NP / 4];
            for (int g = 0; g < NP / 4; ++g) acc[g] = _mm256_setzero_pd();
            for (int c = 0; c < N; ++c) {
                const __m256d bv = _mm256_set1_pd(b[c]);
                for (int g = 0; g < NP / 4; ++g) acc[g] = _mm256_fmadd_pd(_mm256_load_pd(&RT_[c][4 * g]), bv, acc[g]);
            }
            for (int g = 0; g < NP / 4; ++g) _mm256_store_pd(v0p + 4 * g, acc[g]);
        }
#else
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += RT_[c][r] * b[c]; v0p[r] = s; }
#endif
        for (int r = 0; r < N; ++r) v0[r] = v0p[r];
        int full[Qn];
        for (int q = 0; q < Qn; ++q) full[q] = o == 0 ? q : fullIndex(idle_, q);
        double c0[Qn];
        for (int q = 0; q < Qn; ++q) c0[q] = nodeV(v0, kCtrlA[full[q]]) - nodeV(v0, kCtrlB[full[q]]) + kfb_[q] * tB;
        c0[8 - o] += vTank;

        constexpr int NU = Pn + 1;    // ports + primary voltage
        const double size = newtonSize();
        const double tolCurrent = kNewtonCurrent * size, tolPrimary = kNewtonPrimary * size;
        double x[NU];
        auto& pair = pair_;
        auto& va = pair[0]; auto& vb = pair[1];
        double ga = ia1_, gb = ia2_, sg[2] = {rails_.screen - kScreenResistor * ig21_, rails_.screen - kScreenResistor * ig22_};
        int total = 0;

        // One Newton solve over all ports and the primary voltage (issue #117). The former
        // block Gauss-Seidel (input triodes V1A/V2A, then the rest) oscillated on full drive:
        // with V2B in grid conduction the loading of the tone stack moved V1A/V2A every pass.
        double c[Qn];
        auto newton = [&](double maxPrimaryStep, double maxControlStep, int maxIterations) -> bool {
#if defined(__AVX2__)
            {
                // Four controls per AVX2 register, in the summation order of the scalar loop.
                const __m256d tav = _mm256_set1_pd(tA), xpv = _mm256_set1_pd(x[Pn]);
                __m256d acc[Qn / 4];
                for (int g = 0; g < Qn / 4; ++g)
                    acc[g] = _mm256_add_pd(_mm256_loadu_pd(c0 + 4 * g), _mm256_mul_pd(_mm256_mul_pd(_mm256_loadu_pd(kfb_ + 4 * g), tav), xpv));
                for (int k = 0; k < Pn; ++k) {
                    const __m256d xv = _mm256_set1_pd(x[k]);
                    for (int g = 0; g < Qn / 4; ++g) acc[g] = _mm256_fmadd_pd(_mm256_load_pd(&KcT_[k][4 * g]), xv, acc[g]);
                }
                for (int g = 0; g < Qn / 4; ++g) _mm256_storeu_pd(c + 4 * g, acc[g]);
            }
#else
            for (int q = 0; q < Qn; ++q) {
                double s = c0[q] + kfb_[q] * tA * x[Pn];
                for (int k = 0; k < Pn; ++k) s += KcT_[k][q] * x[k];
                c[q] = s;
            }
#endif
            double prevStep = 0.0, prevStepP = 0.0;
            for (int it = 0; it < maxIterations; ++it) {
                ++total;
                double gAi, gBi, dgA, dgB;
                stopperGrid(c[17 - o], gAi, dgA);
                stopperGrid(c[18 - o], gBi, dgB);
                auto valves = [&](double vaa) {
                    // Start values: the last solution moved along its slopes.
                    const double at[4] = {gAi, B1 - 0.5 * vaa, gBi, B1 + 0.5 * vaa};
                    if (pairKnown_) {
                        const double e0 = at[0] - pairAt_[0], b0 = at[1] - pairAt_[1], e1 = at[2] - pairAt_[2], b1 = at[3] - pairAt_[3];
                        ga = std::max(0.0, va.ia + va.dIaE * e0 + va.dIaB * b0); sg[0] = std::clamp(va.vs + va.dVsE * e0 + va.dVsB * b0, 10.0, rails_.screen);
                        gb = std::max(0.0, vb.ia + vb.dIaE * e1 + vb.dIaB * b1); sg[1] = std::clamp(vb.vs + vb.dVsE * e1 + vb.dVsB * b1, 10.0, rails_.screen);
                    }
                    poweramps::solveScreenLoadedPair<T6>({{gAi, rails_.screen, at[1], ga}, {gBi, rails_.screen, at[3], gb}},
                                                          sg, 2.0 * kCopperHalf, kScreenResistor, pair);
                    for (int k = 0; k < 4; ++k) pairAt_[k] = at[k];
                    pairKnown_ = true;
                };
                valves(x[Pn]);
                // At fixed grid voltages the primary equation falls strictly with vaa. Far from its
                // root (valve knee, cut-off) it is solved on its own, inside a bracket: the joint
                // step would cross the knee and back, or creep along in limited steps.
                {
                    auto eq = [&](double u, double& dF) {
                        const double l = hL + u / gL, y = poweramps::OutputTransformerFluxCore::pow8(l / knee_);
                        dF = -0.5 * (va.dIaB + vb.dIaB) - (1.0 + 9.0 * y) / kPrimaryInductance / gL - gCw - gCore - sA / n_;
                        return (va.ia - vb.ia) - l * (1.0 + y) / kPrimaryInductance - (gCw * u - jCw) - gCore * u - (sA * u + sB) / n_;
                    };
                    double u = x[Pn], dF, Fp = eq(u, dF);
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
                        const double dv = u - x[Pn]; x[Pn] = u;
                        for (int q = 0; q < Qn; ++q) c[q] += kfb_[q] * tA * dv;
                        stopperGrid(c[17 - o], gAi, dgA); stopperGrid(c[18 - o], gBi, dgB);
                        valves(u);
                    }
                }
                const double vaa = x[Pn];
                double f[Pn], d[Pn][2];
                portCurrents<Pn>(c, f, d);
                double F[NU];
                for (int p = 0; p < Pn; ++p) F[p] = x[p] - f[p];
                const double lam = hL + vaa / gL;
                const double x8 = poweramps::OutputTransformerFluxCore::pow8(lam / knee_);
                const double iM = lam * (1.0 + x8) / kPrimaryInductance;
                const double diM = (1.0 + 9.0 * x8) / kPrimaryInductance / gL;
                // Side currents are two valves each.
                F[Pn] = (va.ia - vb.ia) - iM - (gCw * vaa - jCw) - gCore * vaa - (sA * vaa + sB) / n_;

                double dx[NU];
                if (!matrix_.solve(F, f, d, active.v,
                                   {va.dIaE * dgA, vb.dIaE * dgB, -0.5 * (va.dIaB + vb.dIaB) - diM - gCw - gCore - sA / n_}, tA, dx))
                    return false;
                // Limit the primary-voltage step and scale the whole step with it.
                double scale = std::abs(dx[Pn]) > maxPrimaryStep ? maxPrimaryStep / std::abs(dx[Pn]) : 1.0;
                // Same for the controlling voltages (tube grids and anodes).
                alignas(32) double dc[Qn];
#if defined(__AVX2__)
                {
                    // Four controls per AVX2 register, in the summation order of the scalar loop.
                    const __m256d tav = _mm256_set1_pd(tA), dpv = _mm256_set1_pd(dx[Pn]);
                    __m256d acc[Qn / 4];
                    for (int g = 0; g < Qn / 4; ++g) acc[g] = _mm256_mul_pd(_mm256_mul_pd(_mm256_loadu_pd(kfb_ + 4 * g), tav), dpv);
                    for (int k = 0; k < Pn; ++k) {
                        const __m256d xv = _mm256_set1_pd(dx[k]);
                        for (int g = 0; g < Qn / 4; ++g) acc[g] = _mm256_fmadd_pd(_mm256_load_pd(&KcT_[k][4 * g]), xv, acc[g]);
                    }
                    for (int g = 0; g < Qn / 4; ++g) _mm256_store_pd(dc + 4 * g, acc[g]);
                }
#else
                for (int q = 0; q < Qn; ++q) {
                    double s = kfb_[q] * tA * dx[Pn];
                    for (int k = 0; k < Pn; ++k) s += KcT_[k][q] * dx[k];
                    dc[q] = s;
                }
#endif
                double dcMax = 0.0;
#if defined(__AVX2__)
                {
                    const __m256d sgn = _mm256_set1_pd(-0.0);
                    __m256d mx = _mm256_setzero_pd();
                    for (int g = 0; g < Qn / 4; ++g) mx = _mm256_max_pd(mx, _mm256_andnot_pd(sgn, _mm256_load_pd(dc + 4 * g)));
                    alignas(32) double t[4];
                    _mm256_store_pd(t, mx);
                    dcMax = std::max(std::max(t[0], t[1]), std::max(t[2], t[3]));
                }
#else
                for (int q = 0; q < Qn; ++q) dcMax = std::max(dcMax, std::abs(dc[q]));
#endif
                if (dcMax * scale > maxControlStep) scale = maxControlStep / dcMax;
                for (int q = 0; q < Qn; ++q) c[q] -= scale * dc[q];
                double step = 0.0;
                for (int p = 0; p < Pn; ++p) { x[p] -= scale * dx[p]; step = std::max(step, std::abs(dx[p])); }
                x[Pn] -= scale * dx[Pn];
                if (step < tolCurrent && std::abs(dx[Pn]) < tolPrimary) return true;
                // A full step that contracts by r against the previous one leaves an error of
                // at most step r / (1 - r) for a contracting iteration: accept when that bound is
                // inside the tolerances, which saves the iteration that would only confirm it.
                if (scale == 1.0 && it > 0 && step < 0.5 * prevStep && std::abs(dx[Pn]) < 0.5 * prevStepP) {
                    const double r = step / prevStep, rP = std::abs(dx[Pn]) / prevStepP;
                    if (step * r / (1.0 - r) < tolCurrent && std::abs(dx[Pn]) * rP / (1.0 - rP) < tolPrimary) return true;
                }
                // Refactor when the step was limited or the chord contracts slowly.
                if (scale < 1.0 || (it > 0 && (step > kChordContraction * prevStep
                                               || std::abs(dx[Pn]) > kChordContraction * prevStepP)))
                    matrix_.invalidate();
                prevStep = step; prevStepP = std::abs(dx[Pn]);
            }
            matrix_.invalidate();
            return false;
        };

        for (int p = 0; p < Pn; ++p) x[p] = guess[YPort + (o == 0 ? p : full[p])];
        x[Pn] = guess[YVaa];
        bool ok = newton(kMaxPrimaryStep, kMaxControlStep, level_ < kMaxLevel ? kCoarseIterations : last ? kMaxIterations : kFineIterations);
        if (!ok && last) {
            // Finest step: start again from the previous solution with small steps, which then always arrive.
            for (int p = 0; p < Pn; ++p) x[p] = y1[YPort + (o == 0 ? p : full[p])];
            x[Pn] = y1[YVaa];
            ga = ia1_; gb = ia2_;
            pairKnown_ = false;
            ok = newton(kRetryPrimaryStep, kRetryControlStep, kRetryIterations);
            if (!ok) ++failures_;
        }
        iterations_ += total;
        if (!ok && !last) return false;

        const double vaa = x[Pn], is = sA * vaa + sB;
        const double vsec = zsp * is + hsp;
        alignas(32) double vp[NP];
        for (int r = 0; r < NP; ++r) vp[r] = v0p[r] + rfbP_[r] * vsec;
#if defined(__AVX2__)
        for (int g = 0; g < NP / 4; ++g) {
            __m256d a = _mm256_load_pd(vp + 4 * g);
            for (int k = 0; k < Pn; ++k) a = _mm256_fmadd_pd(_mm256_load_pd(&RnT_[k][4 * g]), _mm256_set1_pd(x[k]), a);
            _mm256_store_pd(vp + 4 * g, a);
        }
#else
        for (int r = 0; r < N; ++r) for (int k = 0; k < Pn; ++k) vp[r] += RnT_[k][r] * x[k];
#endif
        for (int k = 0; k < NC; ++k) out.y[k] = (capA_[k] >= 0 ? vp[capA_[k]] : 0.0) - (capB_[k] >= 0 ? vp[capB_[k]] : 0.0);
        out.y[YLam] = hL + vaa / gL; out.y[YVaa] = vaa; out.y[YIs] = is; out.y[YSec] = vsec;
        for (int m = 0; m < VoiceCoil::kSections; ++m) out.y[YCoil + m] = coilGain[m] * is + coilHist[m];
        for (int p = 0; p < Pn; ++p) out.y[YPort + (o == 0 ? p : full[p])] = x[p];
        for (int q = 0; q < Qn; ++q) out.y[YCtrl + full[q]] = c[q];
        for (int r = 0; r < N; ++r) vNew_[r] = vp[r];
        vaNew_ = va; vbNew_ = vb;
        return true;
    }

    /// Weights of the parabola through three states at time t.
    static void parabola(double t, double t0, double t1, double t2, double (&w)[3]) noexcept {
        w[0] = (t - t1) * (t - t2) / ((t0 - t1) * (t0 - t2));
        w[1] = (t - t0) * (t - t2) / ((t1 - t0) * (t1 - t2));
        w[2] = (t - t0) * (t - t1) / ((t2 - t0) * (t2 - t1));
    }

    /// Cubic through the four samples around position p (samples after the last group end).
    double sampleAt(const double* u, double p) const noexcept {
        const double x = p + 2.0;
        const int i = std::clamp(static_cast<int>(x) - 1, 0, group_ - 1);
        const double s = x - i;
        return u[i] * (s - 1.0) * (s - 2.0) * (s - 3.0) / -6.0 + u[i + 1] * s * (s - 2.0) * (s - 3.0) / 2.0
             + u[i + 2] * s * (s - 1.0) * (s - 3.0) / -2.0 + u[i + 3] * s * (s - 1.0) * (s - 2.0) / 6.0;
    }

    /// One base step (group_ input samples) in as many steps as the local error asks for.
    void processGroup() noexcept {
        rails_ = supply_.processSample(lastLoads_);
        envelope_ *= kEnvelopeFall;
        trem_.setSupplyVoltage(rails_.screen);
        if (trem_.tick()) gXStep_ = (trem_.getNodeXConductance() - gX_) / trem_.getDecimation();
        gX_ += gXStep_;     // ramp between the tremolo's sub-rate steps
        reverb_.setSupplyVoltage(rails_.screen);
        double vTank = reverb_.tankOutput();
        if (!reverbOn_) vTank = 0.0;
        vTank_ = vTank;
        iterations_ = 0;
        chooseIdle();

        for (State& st : state_) st.t -= 1.0;   // the new group covers (0, 1]; the last state is at 0
        state_[head_].t = 0.0;
        double t = 0.0;
        while (t < 1.0) {
            const State &s0 = state_[head_], &s1 = state_[(head_ + 2) % 3], &s2 = state_[(head_ + 1) % 3];
            const double h = 1.0 / (1 << level_), tn = t + h;
            auto at = [&](const State& st, double time) { return std::abs(st.t - time) < 1.0e-9; };
            // past: dy/dt = fs (a0 y - past). BDF3 in a run of base steps, BDF2 (which damps the
            // ringing after a switching edge) everywhere else.
            const bool third = level_ == 0 && at(s1, t - h) && at(s2, t - 2.0 * h);
            Net& net = nets_[third ? kLevels : level_];   // of the channels in use
            if (!net.valid) build(net, baseRate_ * (1 << level_), third ? 11.0 / 6.0 : 1.5);
            alignas(32) double past[YCount], guess[YCount];
            double w[3];
            if (third) { w[0] = 3.0; w[1] = -1.5; w[2] = 1.0 / 3.0; }
            else {
                parabola(t - h, s0.t, s1.t, s2.t, w);   // y[n-2] of this step size, exact after equal steps
                for (double& q : w) q *= -0.5;
                w[0] += 2.0;
            }
            for (int k = 0; k < YSec; ++k) past[k] = w[0] * s0.y[k] + w[1] * s1.y[k] + w[2] * s2.y[k];
            parabola(tn, s0.t, s1.t, s2.t, w);
            for (int k = 0; k < YCount; ++k) guess[k] = w[0] * s0.y[k] + w[1] * s1.y[k] + w[2] * s2.y[k];

            std::array<double, N> b{};
            addSources(b, sampleAt(in_, tn * group_), rails_.preamp, rails_.phaseInverter);
            for (int c = 0; c < NC; ++c) {
                const double J = capC_[c] * net.fs * past[c];
                if (capA_[c] >= 0) b[capA_[c]] += J;
                if (capB_[c] >= 0) b[capB_[c]] -= J;
            }
            const bool last = level_ == kRescueLevel;
            State& next = state_[3];
            const double emf = sampleAt(emf_, tn * group_);
            bool ok = false;
            if (idle_ < 0) ok = solveStep<P, Q>(net, net.matrix, b, s0.y, past, guess, vTank, emf, last, next);
            else {
                // Rest currents of the idle stages from the extrapolated state, then from the solution.
                const int i0 = idleIndex(idle_, 0), i2 = idleIndex(idle_, 2);
                auto controls = [&](const double* y, double (&c)[4]) { c[0] = y[YCtrl + i0]; c[1] = y[YCtrl + i0 + 1]; c[2] = y[YCtrl + i2]; c[3] = y[YCtrl + i2 + 1]; };
                double c[4], rest[4] = {}, f[4];
                controls(guess, c);
                for (int k = 0; k < 4; ++k) f[k] = guess[YPort + idleIndex(idle_, k)];
                const double tolerance = kNewtonCurrent * newtonSize();
                bool settled = false;
                for (int pass = 0; pass < kIdleTries && !settled; ++pass) {
                    for (int k = 0; k < 4; ++k) {
                        const double now = f[k] - (k % 2 == 0 ? idleLinear(c, k / 2) : 0.0), step = now - rest[k];
                        rest[k] = now;
                        const int p = idleIndex(idle_, k);
                        b[kPortA[p]] -= step; b[kPortB[p]] += step;
                    }
                    ok = solveStep<PI, QI>(net, net.idleMatrix, b, s0.y, past, pass == 0 ? guess : next.y, vTank, emf, last, next);
                    if (!ok) break;
                    for (int k = 0; k < 4; ++k) { const int q = idleIndex(idle_, k); c[k] = nodeV(vNew_, kCtrlA[q]) - nodeV(vNew_, kCtrlB[q]); next.y[YCtrl + q] = c[k]; }
                    idleCurrents(c, f);
                    settled = true;
                    for (int k = 0; k < 4; ++k) {
                        next.y[YPort + idleIndex(idle_, k)] = f[k];
                        settled = settled && std::abs(f[k] - (k % 2 == 0 ? idleLinear(c, k / 2) : 0.0) - rest[k]) < tolerance;
                    }
                }
                if (ok && !settled) {
                    // Not idle after all: solve both channels for a while.
                    idleHold_ = static_cast<int>(kIdleHold * baseRate_);
                    setIdle(-1);
                    continue;
                }
            }
            double err = 1.0e9;
            if (ok) {
                // The solution against the parabola through the last three states: h^3 times the
                // third derivative, of which BDF2 commits 2/9 as its local error.
                err = std::abs(next.y[YVaa] - guess[YVaa]) / kTolPrimary;
                for (int q = 0; q < Q; ++q)
                    err = std::max(err, std::abs(next.y[YCtrl + q] - guess[YCtrl + q]) / controlTolerance(q));
            }
            if (ok ? err > 1.0 && level_ < kMaxLevel : !last) {
                level_ = level_ < kMaxLevel ? std::min(kMaxLevel, level_ + (err > 64.0 ? 2 : 1)) : level_ + 1;
                equal_ = 0;
                continue;
            }
            next.t = tn;
            for (int j = static_cast<int>(t * group_) + 1; j <= group_ && j <= tn * group_ + 1.0e-9; ++j) {
                const double tj = static_cast<double>(j) / group_;
                parabola(tj, tn, s0.t, s1.t, w);
                out_[j - 1] = w[0] * next.y[YSec] + w[1] * s0.y[YSec] + w[2] * s1.y[YSec];
            }
            v_ = vNew_;
            ia1_ = vaNew_.ia; ia2_ = vbNew_.ia; ig21_ = vaNew_.ig2; ig22_ = vbNew_.ig2; va1_ = vaNew_.va; va2_ = vbNew_.va;
            head_ = (head_ + 1) % 3;
            state_[head_] = next;
            t = tn;
            envelope_ = std::max(envelope_, std::abs(next.y[YVaa]));
            ++equal_;
            if (level_ > 0 && equal_ >= 2 && (err < kGrow || level_ > kMaxLevel)) {
                const double steps = t * (1 << (level_ - 1));
                if (steps == std::floor(steps)) { --level_; equal_ = 0; }
            }
        }
        secondary_ = state_[head_].y[YSec];
        reverb_.commit(v_[SG]);
        lastLoads_ = currentLoads(rails_);
    }

    /// DC operating point of network and output valves at the given rails.
    void solveDc(const Supply::Rails& rails) noexcept {
        trem_.setSupplyVoltage(rails.screen);
        trem_.reset();
        gX_ = trem_.getNodeXConductance();
        gXStep_ = 0.0;
        reverb_.reset(rails.screen);
        Net& net = nets_[kLevels + 1];
        build(net, 0.0, 0.0);
        std::array<double, N> b{};
        addSources(b, 0.0, rails.preamp, rails.phaseInverter);
        std::array<double, N> v0{};
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += net.R[c][r] * b[c]; v0[r] = s; }
        double c0[Q], Kc_[Q][P];
        for (int q = 0; q < Q; ++q) { c0[q] = nodeV(v0, kCtrlA[q]) - nodeV(v0, kCtrlB[q]); for (int p = 0; p < P; ++p) Kc_[q][p] = net.Kc[p][q]; }
        double x[P] = {0.8e-3, 0, 0.8e-3, 0, 1.2e-3, 0, 1.2e-3, 0, 1.2e-3, 1.2e-3, 0,
                       2.2e-3, 0, 2.2e-3, 0, 0, 0, 0, 0};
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
        for (int r = 0; r < N; ++r) { double s = v0[r]; for (int k = 0; k < P; ++k) s += net.Rn[k][r] * x[k]; v_[r] = s; }
        for (int p = 0; p < P; ++p) ports_[p] = x[p];
        // Output valves at idle (no primary voltage); screen current through 470 R by iteration.
        double ig2 = 0.002, ia = 0.02;
        Valve a{};
        for (int k = 0; k < 30; ++k) {
            a = valve(v_[U1], rails.screen - kScreenResistor * ig2, rails.plate, ia);
            ig2 = a.ig2; ia = a.ia;
        }
        pairKnown_ = false;
        ia1_ = ia2_ = a.ia; ig21_ = ig22_ = a.ig2; va1_ = va2_ = a.va;
    }

    /// In-place LU with partial pivoting; the multipliers stay below the diagonal.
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

    static constexpr int kMaxIterations = 40, kCoarseIterations = 5, kFineIterations = 15;   // rescue, below kMaxLevel, from kMaxLevel
    // Second attempt (about one sample in a thousand at full drive): V, V, iterations.
    static constexpr double kRetryPrimaryStep = 60.0, kRetryControlStep = 5.0;
    static constexpr int kRetryIterations = 400;
    static constexpr double kChordContraction = 0.25;

    const wdf::TriodeTableC1* tube_;
    wdf::TriodeKorenSmooth pi_;
    double rate_ = 192000.0, knee_ = 1.0, n_ = 22.36;
    double volume_[2] = {0.3, 0.3}, treble_[2] = {0.5, 0.5}, middle_[2] = {0.5, 0.5}, bass_[2] = {0.5, 0.5};
    bool bright_[2] = {false, false};
    double reverbPot_ = 0.0, gX_ = 1.0 / 50.0e3, gXStep_ = 0.0;
    int channel_ = 0;
    int idle_ = -1, idleHold_ = 0;                  // channel kept out of the joint solve, groups until it may be
    bool jointOnly_ = false;
    double idleGm_[2] = {}, idleGp_[2] = {};
    bool reverbOn_ = true;
    Supply supply_;
    preamps::AB763Tremolo trem_;
    reverb::ReverbDriverTank reverb_;
    Supply::Rails rails_{460.0, 458.0, 450.0, 410.0}, idleRails_{460.0, 458.0, 450.0, 410.0};
    Supply::Loads lastLoads_{};
    double vTank_ = 0.0;

    std::array<std::array<double, N>, N> G_{};
    double work_[NF][2 * NF] = {};
    int capA_[NC] = {}, capB_[NC] = {};
    double capC_[NC] = {};
    std::array<double, N> v_{}, vNew_{};
    std::array<double, P> ports_{};
    Valve vaNew_{}, vbNew_{};
    poweramps::ScreenLoadedValve pair_[2];   // last solution of the output valves, at pairAt_ = grid, supply side of each
    double pairAt_[4] = {};
    bool pairKnown_ = false;
    // One network per level, [kLevels]: base step with BDF3, [kLevels + 1]: DC. On the heap
    // (about 0.3 MB), allocated once with the amplifier.
    std::unique_ptr<std::array<Net, kLevels + 2>> netStore_ = std::make_unique<std::array<Net, kLevels + 2>>();
    std::array<Net, kLevels + 2>& nets_ = *netStore_;
    State state_[4];        // ring of the last three accepted states, [3] the candidate
    int head_ = 0, level_ = 0, equal_ = 0, count_ = 0, group_ = 4;
    double baseRate_ = 48000.0, envelope_ = 0.0;
    double in_[8] = {}, emf_[8] = {}, out_[5] = {};

    double re_ = 3.25, le_ = 0.25e-3;
    double secondary_ = 0.0;
    double ia1_ = 0.02, ia2_ = 0.02, ig21_ = 0.001, ig22_ = 0.001, va1_ = 460.0, va2_ = 460.0;
    double quiescentPlate_ = 0.0, quiescentScreen_ = 0.0;
    unsigned failures_ = 0;
    int iterations_ = 0;
};

} // namespace dsp::circuits
