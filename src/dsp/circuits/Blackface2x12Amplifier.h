#pragma once
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/circuits/poweramps/Blackface2x12PowerSupply.h"
#include "dsp/circuits/poweramps/OutputTransformerFluxCore.h"
#include "dsp/circuits/poweramps/PhaseInverterAB763.h"
#include "dsp/circuits/poweramps/Tube6L6GC.h"
#include "dsp/circuits/preamps/AB763Tremolo.h"
#include "dsp/circuits/reverb/ReverbDriverTank.h"
#include "dsp/wdf/DataSheet12AX7Table.h"
#include "dsp/wdf/TriodeKorenSmooth.h"
#include "dsp/wdf/TriodeTableC1.h"

#include <algorithm>
#include <array>
#include <cmath>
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
 * Main network (41 nodes, linear part inverted once per control change, 19 ports):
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
 * flux-core saturation), speaker voice coils Re/Le solved here, motional back-EMF from the
 * plugin's speaker model.
 *
 * The network's port currents, the anode-to-anode primary voltage and the speaker current
 * are ONE Newton solve: the 820 R feedback into the phase-inverter tail has no unit delay.
 * The supply rails use the stage currents of the previous sample (fastest supply time
 * constant 1k x 20u = 20 ms), the screens the previous sample's screen current through
 * 470 R, the tremolo its LDR conductance from its own sub-rate solve.
 *
 * Capacitors, primary capacitance and core flux use BDF2 (issue #117). Under the
 * trapezoidal rule every switching edge on full drive left a ringing at Nyquist in the
 * network; it doubled the Newton iterations without being part of the circuit. BDF2 damps it;
 * the deviation from a time-step-converged solution (16 substeps) is the same as before.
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
    static constexpr double kMaxPrimaryStep = 60.0;               // V per Newton step
    static constexpr double kMaxControlStep = 20.0;               // V per Newton step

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
    void setInputChannel(int c) noexcept { channel_ = std::clamp(c, 0, 4); }
    void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(re, 0.05); le_ = std::max(le, 0.0); }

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
            const int steps = static_cast<int>(rate_ * (pass == 0 ? 1.5 : 0.5));
            const int avgFrom = steps - static_cast<int>(rate_ / 60.0);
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
        vaa_ = vaaPrev_ = lam_ = lamPrev_ = is_ = secondary_ = 0.0;
        quiescentPlate_ = 0.5 * (ia1_ + ia2_);
        quiescentScreen_ = 0.5 * (ig21_ + ig22_);
        lastLoads_ = currentLoads(rails_);
        failures_ = 0;
        lu_.valid = false;
    }

    /**
     * @param input   input-jack voltage (V, after the plugin's input coupling)
     * @param backEMF speaker motional EMF (V) from the plugin's speaker model
     * @return speaker terminal voltage (V)
     */
    float processSample(float input, float backEMF) noexcept {
        rails_ = supply_.processSample(lastLoads_);
        trem_.setSupplyVoltage(rails_.screen);
        if (trem_.tick()) gXStep_ = (trem_.getNodeXConductance() - gX_) / trem_.getDecimation();
        gX_ += gXStep_;     // per-sample ramp between the tremolo's sub-rate steps
        reverb_.setSupplyVoltage(rails_.screen);
        double vTank = reverb_.tankOutput();
        if (!reverbOn_) vTank = 0.0;
        vTank_ = vTank;

        std::array<double, N> b{};
        addSources(b, static_cast<double>(input), rails_.preamp, rails_.phaseInverter);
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
        lastLoads_ = currentLoads(rails_);
        return static_cast<float>(secondary_);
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
    /// Current of ONE valve on side 0 (PI 82k plate) or side 1 (100k plate).
    double getPlateCurrent(int side) const noexcept { return side == 0 ? ia1_ : ia2_; }
    double getScreenCurrent(int side) const noexcept { return side == 0 ? ig21_ : ig22_; }
    double getPlateVoltage(int side) const noexcept { return side == 0 ? va1_ : va2_; }
    double getScreenVoltage(int side) const noexcept { return rails_.screen - kScreenResistor * (side == 0 ? ig21_ : ig22_); }
    double getQuiescentPlateCurrent() const noexcept { return quiescentPlate_; }
    double getQuiescentScreenCurrent() const noexcept { return quiescentScreen_; }
    double getPrimaryVoltage() const noexcept { return vaa_; }
    double getFluxLinkage() const noexcept { return lam_; }
    double getKneeFluxLinkage() const noexcept { return knee_; }
    double getSpeakerCurrent() const noexcept { return is_; }
    double getSecondary() const noexcept { return secondary_; }
    double getNodeXConductance() const noexcept { return gX_; }
    unsigned getFailures() const noexcept { return failures_; }
    int getIterations() const noexcept { return iterations_; }

private:
    static constexpr int P = 19;   // ports
    static constexpr int Q = 20;   // controlling voltages
    static constexpr int NC = 36;  // capacitors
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

    struct Valve { double ia = 0, ig2 = 0, va = 0, dIaE = 0, dIaB = 0; };

    /// One 6L6GC behind its share of the primary copper (two valves per half: va = vBase -
    /// Rcu * 2 ia), cathode grounded, screen at vs.
    static Valve valve(double vg, double vs, double vBase, double guess) noexcept {
        Valve r;
        double ik, dik;
        T6::SpaceTable::instance().eval(vg + vs / T6::kMu, ik, dik);
        if (!(ik > 0.0)) { r.va = vBase; return r; }
        constexpr double rc = 2.0 * kCopperHalf;
        double ia = std::max(guess, 0.0), a = 0.0, da = 0.0, den = 1.0;
        for (int it = 0; it < 30; ++it) {
            T6::anodeFactor(vBase - rc * ia, vs, a, da);
            den = 1.0 + rc * ik * da;
            const double step = (ia - ik * a) / den;
            ia -= step;
            if (ia < 0.0) ia = 0.0;
            if (std::abs(step) < 1.0e-10) break;
        }
        r.ia = ia;
        r.va = vBase - rc * ia;
        r.ig2 = ik - ia / (1.0 + r.va / (T6::kKl * vs));
        r.dIaE = dik * a / den;
        r.dIaB = ik * da / den;
        return r;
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
        build(false);
    }
    void setSwitch(bool& slot, bool on) noexcept {
        if (on == slot) return;
        slot = on;
        build(false);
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

    void build(bool dc) noexcept {
        lu_.valid = false;
        for (auto& row : G_) row.fill(0.0);
        auto stamp = [&](int a, int bn, double g) {
            if (a >= 0) G_[a][a] += g;
            if (bn >= 0) G_[bn][bn] += g;
            if (a >= 0 && bn >= 0) { G_[a][bn] -= g; G_[bn][a] -= g; }
        };
        auto clampPot = [](double x) { return std::clamp(x, 1.0e-4, 1.0 - 1.0e-4); };
        const int chG[2] = {G1n, G1v}, chK[2] = {K1n, K1v}, chP[2] = {P1n, P1v}, chTT[2] = {TTn, TTv},
                  chTW[2] = {TWn, TWv}, chBT[2] = {BTn, BTv}, chA[2] = {An, Av}, chMD[2] = {MDn, MDv},
                  chVW[2] = {VWn, VWv};
        for (int c = 0; c < 2; ++c) {
            const double t = clampPot(pedals::taper::audio(treble_[c]));
            const double bs = clampPot(pedals::taper::audio(bass_[c]));
            const double md = clampPot(pedals::taper::audio(middle_[c]));
            const double vol = clampPot(pedals::taper::audio(volume_[c]));
            stamp(chG[c], -1, 1.0 / kRin);
            stamp(chK[c], -1, 1.0 / 1500.0);
            stamp(chP[c], -1, 1.0 / kRa);                       // to D (Norton)
            stamp(chTT[c], chTW[c], 1.0 / ((1.0 - t) * 250.0e3));
            stamp(chTW[c], chBT[c], 1.0 / (t * 250.0e3));
            stamp(chP[c], chA[c], 1.0 / 100.0e3);
            stamp(chBT[c], chMD[c], 1.0 / (bs * 250.0e3));
            stamp(chMD[c], -1, 1.0 / (md * 10.0e3));
            stamp(chTW[c], chVW[c], 1.0 / ((1.0 - vol) * 1.0e6));
            stamp(chVW[c], -1, 1.0 / (vol * 1.0e6));
        }
        const double rv = clampPot(reverbPot_);
        stamp(KA, -1, 1.0 / 820.0);
        stamp(PBn, -1, 1.0 / kRa);
        stamp(N1, Y, 1.0 / 220.0e3);
        stamp(PBv, -1, 1.0 / kRa);
        stamp(D2, G4, 1.0 / 3.3e6);
        stamp(SG, -1, 1.0 / 1.0e6);
        stamp(G4, -1, 1.0 / 220.0e3);
        stamp(KE, -1, 1.0 / 820.0);
        stamp(P4A, -1, 1.0 / kRa);
        stamp(RT, RW, 1.0 / ((1.0 - rv) * 100.0e3));
        stamp(RW, -1, 1.0 / (rv * 100.0e3));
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
        const double brN = bright_[0] ? 120.0e-12 : 0.0, brV = bright_[1] ? 120.0e-12 : 0.0;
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
        const double C[NC] = {kCk, 250.0e-12, 0.1e-6, 0.047e-6, brN,
                              kCk, 250.0e-12, 0.1e-6, 0.047e-6, brV,
                              kCk, 0.047e-6, 0.02e-6, 10.0e-12, 500.0e-12, kCk, 0.003e-6, 0.1e-6, 0.001e-6, 0.1e-6, 0.1e-6, 0.1e-6,
                              1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12, 1.6e-12, 1.7e-12,
                              2.2e-12, 1.5e-12, 2.2e-12, 1.5e-12};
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
        for (int r = 0; r < N; ++r) {
            for (int c = 0; c < N; ++c) RT_[c][r] = R_[r][c];
            for (int p = 0; p < P; ++p) RnT_[p][r] = Rn_[r][p];
            rfbP_[r] = rfb_[r];
        }
        for (int q = 0; q < Q; ++q) {
            for (int p = 0; p < P; ++p) {
                Kc_[q][p] = (kCtrlA[q] >= 0 ? Rn_[kCtrlA[q]][p] : 0.0) - (kCtrlB[q] >= 0 ? Rn_[kCtrlB[q]][p] : 0.0);
                KcT_[p][q] = Kc_[q][p];
            }
            kfb_[q] = (kCtrlA[q] >= 0 ? rfb_[kCtrlA[q]] : 0.0) - (kCtrlB[q] >= 0 ? rfb_[kCtrlB[q]] : 0.0);
        }
    }

    /// Port currents and their nonzero derivatives d[p][0..1] with respect to the port's
    /// controls (anode ports: g-k, p-k; grid ports: their one control).
    void portCurrents(const double c[Q], double f[P], double d[P][2]) noexcept {
        // {anode port, grid port or -1, g-k control, p-k control, 12AT7?}
        static constexpr int stage[8][5] = {{0, 1, 0, 1, 0}, {2, 3, 2, 3, 0}, {4, 5, 4, 5, 0}, {6, 7, 6, 7, 0},
                                            {8, -1, 8, 9, 0}, {9, 10, 10, 11, 0}, {11, 12, 12, 13, 1}, {13, 14, 14, 15, 1}};
        // The six 12AX7 stages in two groups of four table lanes (the last two lanes repeat stage 5).
        double ia6[8], gm6[8], gp6[8];
        {
            double vg[8], vp[8];
            for (int i = 0; i < 8; ++i) { const int k = i < 6 ? i : 5; vg[i] = c[stage[k][2]]; vp[i] = c[stage[k][3]]; }
            tube_->eval4(vg, vp, ia6, gm6, gp6);
            tube_->eval4(vg + 4, vp + 4, ia6 + 4, gm6 + 4, gp6 + 4);
        }
        for (int i = 0; i < 8; ++i) {
            const auto& s = stage[i];
            const int p = s[0], gp = s[1], g = s[2], a = s[3];
            double ia, gm, gpl;
            if (s[4]) pi_.eval(c[g], c[a], ia, gm, gpl);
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
        reverb_.gridCurrent(c[16], ig, dig);
        f[15] = ig; d[15][0] = dig; d[15][1] = 0.0;
        for (int k = 0; k < 2; ++k) {
            double g, dg;
            stopperGrid(c[17 + k], g, dg);
            // Two valves per side, each kGridK g^2 behind its own stopper.
            f[16 + k] = g > 0.0 ? 2.0 * kGridK * g * g : 0.0;
            d[16 + k][0] = g > 0.0 ? 4.0 * kGridK * g * dg : 0.0;
            d[16 + k][1] = 0.0;
        }
        f[18] = gX_ * c[19]; d[18][0] = gX_; d[18][1] = 0.0;
    }

    /// Joint Newton: port currents and the anode-to-anode primary voltage. The speaker
    /// current is linear in the primary voltage (secondary loop) and is eliminated.
    void solveSample(const std::array<double, N>& b, double vTank, double emf) noexcept {
        const double fs = rate_;
        const double B1 = rails_.plate;
        const double sA_ = rails_.screen - kScreenResistor * ig21_, sB_ = rails_.screen - kScreenResistor * ig22_;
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
        double c0[Q];
        for (int q = 0; q < Q; ++q) c0[q] = nodeV(v0, kCtrlA[q]) - nodeV(v0, kCtrlB[q]) + kfb_[q] * tB;
        c0[8] += vTank;

        constexpr int NV = P + 1;    // ports + primary voltage
        double x[NV];
        Valve va{}, vb{};
        double ga = ia1_, gb = ia2_;
        int total = 0;

        // One Newton solve over all ports and the primary voltage (issue #117). The former
        // block Gauss-Seidel (input triodes V1A/V2A, then the rest) oscillated on full drive:
        // with V2B in grid conduction the loading of the tone stack moved V1A/V2A every pass.
        double c[Q];
        auto newton = [&]() -> bool {
            for (int q = 0; q < Q; ++q) {
                double s = c0[q] + kfb_[q] * tA * x[P];
                for (int k = 0; k < P; ++k) s += Kc_[q][k] * x[k];
                c[q] = s;
            }
            double prevStep = 0.0, prevStepP = 0.0;
            for (int it = 0; it < kMaxIterations; ++it) {
                ++total;
                const double vaa = x[P];
                double f[P], d[P][2];
                portCurrents(c, f, d);
                double F[NV];
                for (int p = 0; p < P; ++p) F[p] = x[p] - f[p];
                double gAi, gBi, dgA, dgB;
                stopperGrid(c[17], gAi, dgA);
                stopperGrid(c[18], gBi, dgB);
                va = valve(gAi, sA_, B1 - 0.5 * vaa, ga);
                vb = valve(gBi, sB_, B1 + 0.5 * vaa, gb);
                ga = va.ia; gb = vb.ia;
                const double lam = hL + vaa / gL;
                const double x8 = poweramps::OutputTransformerFluxCore::pow8(lam / knee_);
                const double iM = lam * (1.0 + x8) / kPrimaryInductance;
                const double diM = (1.0 + 9.0 * x8) / kPrimaryInductance / gL;
                // Side currents are two valves each.
                F[P] = (va.ia - vb.ia) - iM - (gCw * vaa - jCw) - gCore * vaa - (sA * vaa + sB) / n_;

                // Active set: a grid port that does not conduct (f = 0, slope 0) has the row
                // dx = F; its column is folded into the right-hand side.
                int idx[NV], m = 0;
                bool act[NV] = {};
                for (int p = 0; p < P; ++p) {
                    act[p] = kAlwaysActive[p] || d[p][0] != 0.0 || f[p] != 0.0;
                    if (act[p]) idx[m++] = p;
                }
                act[P] = true; idx[m++] = P;
                // Inactive ports with a nonzero step (their columns go to the right-hand side).
                int fold[NV], nf = 0;
                for (int p = 0; p < P; ++p) if (!act[p] && F[p] != 0.0) fold[nf++] = p;
                const double eA = va.dIaE * dgA, eB = vb.dIaE * dgB;
                // Chord Newton: the factored Jacobian is kept across iterations and samples
                // while the active set is unchanged and the steps contract well; otherwise it
                // is assembled and factored afresh.
                bool reuse = lu_.valid && lu_.m == m;
                for (int a = 0; reuse && a < m; ++a) reuse = lu_.idx[a] == idx[a];
                double (&Am)[NV][NV] = lu_.a;
                double rhs[NV];
                for (int a = 0; a < m; ++a) {
                    const int r = idx[a];
                    double s = F[r];
                    if (r < P) {
                        const int q0 = kPortCtrl[r][0], q1 = kPortCtrl[r][1];
                        const double d0 = d[r][0], d1 = q1 >= 0 ? d[r][1] : 0.0;
                        const double* k0 = Kc_[q0];
                        const double* k1 = Kc_[q1 >= 0 ? q1 : q0];
                        if (!reuse) {
                            for (int cc = 0; cc < m; ++cc) {
                                const int k = idx[cc];
                                Am[a][cc] = k < P ? -(d0 * k0[k] + d1 * k1[k]) : 0.0;
                            }
                            Am[a][a] += 1.0;
                            Am[a][m - 1] = -(d0 * kfb_[q0] + d1 * kfb_[q1 >= 0 ? q1 : q0]) * tA;
                        }
                        for (int j = 0; j < nf; ++j) s += (d0 * k0[fold[j]] + d1 * k1[fold[j]]) * F[fold[j]];
                    } else {
                        const double* kA = Kc_[17];
                        const double* kB = Kc_[18];
                        if (!reuse) {
                            for (int cc = 0; cc < m - 1; ++cc) { const int k = idx[cc]; Am[a][cc] = eA * kA[k] - eB * kB[k]; }
                            Am[a][m - 1] = -0.5 * (va.dIaB + vb.dIaB) - diM - gCw - gCore - sA / n_
                                         + (eA * kfb_[17] - eB * kfb_[18]) * tA;
                        }
                        for (int j = 0; j < nf; ++j) s -= (eA * kA[fold[j]] - eB * kB[fold[j]]) * F[fold[j]];
                    }
                    rhs[a] = s;
                }
                if (!reuse) {
                    lu_.valid = false;
                    if (!factorDense(Am, lu_.piv, m)) return false;
                    lu_.valid = true; lu_.m = m;
                    for (int a = 0; a < m; ++a) lu_.idx[a] = idx[a];
                }
                double xa[NV];
                solveFactored(Am, lu_.piv, rhs, xa, m);
                double dx[NV] = {};
                for (int r = 0; r < P; ++r) dx[r] = F[r];
                for (int a = 0; a < m; ++a) dx[idx[a]] = xa[a];
                // Limit the primary-voltage step and scale the whole step with it.
                double scale = std::abs(dx[P]) > kMaxPrimaryStep ? kMaxPrimaryStep / std::abs(dx[P]) : 1.0;
                // Same for the controlling voltages (tube grids and anodes).
                alignas(32) double dc[Q];
#if defined(__AVX2__)
                {
                    // Four controls per AVX2 register, in the summation order of the scalar loop.
                    const __m256d tav = _mm256_set1_pd(tA), dpv = _mm256_set1_pd(dx[P]);
                    __m256d acc[Q / 4];
                    for (int g = 0; g < Q / 4; ++g) acc[g] = _mm256_mul_pd(_mm256_mul_pd(_mm256_loadu_pd(kfb_ + 4 * g), tav), dpv);
                    for (int k = 0; k < P; ++k) {
                        const __m256d xv = _mm256_set1_pd(dx[k]);
                        for (int g = 0; g < Q / 4; ++g) acc[g] = _mm256_add_pd(acc[g], _mm256_mul_pd(_mm256_load_pd(&KcT_[k][4 * g]), xv));
                    }
                    for (int g = 0; g < Q / 4; ++g) _mm256_store_pd(dc + 4 * g, acc[g]);
                }
#else
                for (int q = 0; q < Q; ++q) {
                    double s = kfb_[q] * tA * dx[P];
                    for (int k = 0; k < P; ++k) s += Kc_[q][k] * dx[k];
                    dc[q] = s;
                }
#endif
                for (int q = 0; q < Q; ++q) {
                    const double s = dc[q];
                    if (std::abs(s) * scale > kMaxControlStep) scale = kMaxControlStep / std::abs(s);
                }
                for (int q = 0; q < Q; ++q) c[q] -= scale * dc[q];
                double step = 0.0;
                for (int p = 0; p < P; ++p) { x[p] -= scale * dx[p]; step = std::max(step, std::abs(dx[p])); }
                x[P] -= scale * dx[P];
                if (step < 1.0e-9 && std::abs(dx[P]) < 1.0e-3) return true;
                // A full step that contracts by r against the previous one leaves an error of
                // at most step r / (1 - r) for a contracting iteration: accept when that bound is
                // inside the tolerances, which saves the iteration that would only confirm it.
                if (scale == 1.0 && it > 0 && step < 0.5 * prevStep && std::abs(dx[P]) < 0.5 * prevStepP) {
                    const double r = step / prevStep, rP = std::abs(dx[P]) / prevStepP;
                    if (step * r / (1.0 - r) < 1.0e-9 && std::abs(dx[P]) * rP / (1.0 - rP) < 1.0e-3) return true;
                }
                // Refactor when the step was limited or the chord contracts slowly.
                if (scale < 1.0 || (it > 0 && (step > kChordContraction * prevStep
                                               || std::abs(dx[P]) > kChordContraction * prevStepP)))
                    lu_.valid = false;
                prevStep = step; prevStepP = std::abs(dx[P]);
            }
            lu_.valid = false;
            return false;
        };

        bool ok = false;
        // First attempt from the extrapolated point; if that does not converge, start again
        // from the previous sample's solution.
        for (int attempt = 0; attempt < 2 && !ok; ++attempt) {
            const double ext = attempt == 0 ? 1.0 : 0.0;
            for (int p = 0; p < P; ++p) x[p] = ports_[p] + ext * (ports_[p] - portsPrev_[p]);
            x[P] = vaa_ + ext * (vaa_ - vaaPrev_);
            ga = ia1_; gb = ia2_;
            ok = newton();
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

    /// DC operating point of network and output valves at the given rails.
    void solveDc(const Supply::Rails& rails) noexcept {
        trem_.setSupplyVoltage(rails.screen);
        trem_.reset();
        gX_ = trem_.getNodeXConductance();
        gXStep_ = 0.0;
        reverb_.reset(rails.screen);
        build(true);
        std::array<double, N> b{};
        addSources(b, 0.0, rails.preamp, rails.phaseInverter);
        std::array<double, N> v0{};
        for (int r = 0; r < N; ++r) { double s = 0; for (int c = 0; c < N; ++c) s += R_[r][c] * b[c]; v0[r] = s; }
        double c0[Q];
        for (int q = 0; q < Q; ++q) c0[q] = nodeV(v0, kCtrlA[q]) - nodeV(v0, kCtrlB[q]);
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
        for (int r = 0; r < N; ++r) { double s = v0[r]; for (int k = 0; k < P; ++k) s += Rn_[r][k] * x[k]; v_[r] = s; }
        for (int p = 0; p < P; ++p) ports_[p] = portsPrev_[p] = x[p];
        // Output valves at idle (no primary voltage); screen current through 470 R by iteration.
        double ig2 = 0.002, ia = 0.02;
        Valve a{};
        for (int k = 0; k < 30; ++k) {
            a = valve(v_[U1], rails.screen - kScreenResistor * ig2, rails.plate, ia);
            ig2 = a.ig2; ia = a.ia;
        }
        ia1_ = ia2_ = a.ia; ig21_ = ig22_ = a.ig2; va1_ = va2_ = a.va;
        build(false);
        for (int c = 0; c < NC; ++c) { capV_[c] = capV2_[c] = nodeV(v_, capA_[c]) - nodeV(v_, capB_[c]); }
    }

    /// In-place LU with partial pivoting; the multipliers stay below the diagonal.
    template <int M>
    static bool factorDense(double (&Am)[M][M], int* piv, int m) noexcept {
        for (int c = 0; c < m; ++c) {
            int p = c; for (int r = c + 1; r < m; ++r) if (std::abs(Am[r][c]) > std::abs(Am[p][c])) p = r;
            if (!(std::abs(Am[p][c]) > 1.0e-300)) return false;
            piv[c] = p;
            if (p != c) for (int k = 0; k < m; ++k) std::swap(Am[c][k], Am[p][k]);
            const double inv = 1.0 / Am[c][c];
            for (int r = c + 1; r < m; ++r) {
                const double f = Am[r][c] * inv;
                Am[r][c] = f;
                if (f == 0.0) continue;
                for (int k = c + 1; k < m; ++k) Am[r][k] -= f * Am[c][k];
            }
        }
        return true;
    }

    template <int M>
    static void solveFactored(const double (&Am)[M][M], const int* piv, double (&b)[M], double (&x)[M], int m) noexcept {
        for (int c = 0; c < m; ++c) if (piv[c] != c) std::swap(b[c], b[piv[c]]);
        for (int c = 0; c < m; ++c) {
            const double bc = b[c];
            if (bc != 0.0) for (int r = c + 1; r < m; ++r) b[r] -= Am[r][c] * bc;
        }
        for (int r = m - 1; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < m; ++k) s -= Am[r][k] * x[k]; x[r] = s / Am[r][r]; }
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
    static constexpr double kChordContraction = 0.25;

    const wdf::TriodeTableC1* tube_;
    wdf::TriodeKorenSmooth pi_;
    double rate_ = 192000.0, knee_ = 1.0, n_ = 22.36;
    double volume_[2] = {0.3, 0.3}, treble_[2] = {0.5, 0.5}, middle_[2] = {0.5, 0.5}, bass_[2] = {0.5, 0.5};
    bool bright_[2] = {false, false};
    double reverbPot_ = 0.0, gX_ = 1.0 / 50.0e3, gXStep_ = 0.0;
    int channel_ = 0;
    bool reverbOn_ = true;
    Supply supply_;
    preamps::AB763Tremolo trem_;
    reverb::ReverbDriverTank reverb_;
    Supply::Rails rails_{460.0, 458.0, 450.0, 410.0}, idleRails_{460.0, 458.0, 450.0, 410.0};
    Supply::Loads lastLoads_{};
    double vTank_ = 0.0;

    std::array<std::array<double, N>, N> G_{};
    double work_[N][2 * N] = {};
    double R_[N][N] = {};
    double Rn_[N][P] = {};
    double rfb_[N] = {};
    // Transposed copies padded to whole AVX2 lane groups for the per-sample products.
    static constexpr int NP = (N + 3) / 4 * 4;
    alignas(32) double RT_[N][NP] = {};
    alignas(32) double RnT_[P][NP] = {};
    alignas(32) double rfbP_[NP] = {};
    double Kc_[Q][P] = {};
    alignas(32) double KcT_[P][Q] = {};
    double kfb_[Q] = {};
    int capA_[NC] = {}, capB_[NC] = {};
    double gc_[NC] = {}, capC_[NC] = {}, capV_[NC] = {}, capV2_[NC] = {};
    std::array<double, N> v_{};
    std::array<double, P> ports_{}, portsPrev_{};

    double re_ = 3.25, le_ = 0.25e-3;
    double vaa_ = 0.0, vaaPrev_ = 0.0, lam_ = 0.0, lamPrev_ = 0.0, is_ = 0.0, secondary_ = 0.0;
    double ia1_ = 0.02, ia2_ = 0.02, ig21_ = 0.001, ig22_ = 0.001, va1_ = 460.0, va2_ = 460.0;
    double quiescentPlate_ = 0.0, quiescentScreen_ = 0.0;
    unsigned failures_ = 0;
    int iterations_ = 0;
    struct FactoredJacobian {
        double a[P + 1][P + 1];
        int piv[P + 1];
        int idx[P + 1];
        int m = 0;
        bool valid = false;
    } lu_{};
};

} // namespace dsp::circuits
