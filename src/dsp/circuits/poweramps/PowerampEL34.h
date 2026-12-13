#pragma once

#include "PowerampBase.h"
#include "PhaseInverterBritLead.h"
#include "NFBNetworkBritLead.h"
#include "OutputTransformerFluxCore.h"
#include "BritLeadPowerSupply.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Marshall JCM800 Model 2203 100W Push-Pull Power Amp (4x EL34 Pentodes).
 * 
 * Physical topology:
 *  - Long-Tailed Pair (LTP) 12AX7 Phase Inverter.
 *  - 4x EL34 Power Pentodes in Class AB push-pull (2 tubes in parallel per branch).
 *  - HT supply (#43): BritLeadPowerSupply, the drawn circuit (T4145 / Hammond 290HX
 *    mains transformer with winding resistance, 4x 1N4007 bridge, C23 100 uF, T3 choke
 *    5 H / 115 R, C22 100 uF, R29 10k / C21 50 uF node X, R8 10k / C21 50 uF). Sag,
 *    mains ripple and the screen/PI rail movement come from these parts; the former
 *    unsourced 4 % sag envelope is gone.
 *  - NFB loop with Presence (~5 kHz) and Resonance / Deep (~80 Hz) controls.
 *  - Dagnall C1998 / Drake 784-139 style Output Transformer (1.75k to 8 Ohm) with flux-dependent
 *    core saturation (#29): primary inductance 8.85 H and 100 W rating with < 1 % distortion at
 *    70 Hz from the Hammond 1750U datasheet (drop-in replacement for the JMP/JCM800 100 W OT,
 *    100 W 50 Hz - 12 kHz). The former frequency-independent 420 V primary limiter capped the
 *    stage at ~54 W and is gone. See OutputTransformerFluxCore.h.
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 *  - Presence [0.0 .. 1.0]
 *  - Resonance [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept, C++20.
 */
/**
 * @brief Solution state and currents for an EL34 push-pull branch (2 parallel tubes).
 */
struct EL34BranchResult {
    float iAnodeBranch = 0.0f;     // Total branch anode current (2x tubes)
    float iScreenBranch = 0.0f;    // Total branch screen current (2x tubes)
    float iAnodeSingle = 0.0f;     // Single tube anode current
    float iScreenSingle = 0.0f;    // Single tube screen current
    float vAk = 460.0f;            // Anode-to-cathode voltage
    float vSk = 455.0f;            // Screen pin-to-cathode voltage (at tube pin, after 1k drop)
    float screenDrop = 0.0f;       // Drop across 1k screen resistor = 1000 * iScreenSingle
    int iterations = 0;            // Number of Newton-Raphson iterations to converge
};

class PowerampEL34 {
public:
    PowerampEL34() noexcept {
        // Authentic 2203 NFB & Presence network per Drawing 2 (nominal ~0.02622 at DC)
        nfb_.setPresence(0.5f);
        nfb_.setResonance(0.0f); // Authentic stock 2203 has no Resonance / Depth control
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        // The HT supply (mains ripple, sag) runs at about 48 kHz; its rails are
        // interpolated linearly for the oversampled tube solve (one supply step delay).
        supplyDiv_ = std::max(1, static_cast<int>(std::lround(sampleRate_ / 48000.0)));
        transformer_.prepare(sampleRate_);
        nfb_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        // DC operating point of supply + PI + output valves (computed once, see
        // idleOperatingPoint()). The PI quiescent point follows the real node-X voltage.
        const IdlePoint& dc = idleOperatingPoint();
        vBias_ = dc.vBias;
        phaseInverter_.configureOutputTubes(2, vBias_);
        phaseInverter_.computeOperatingPoint(static_cast<float>(dc.xAverage));
        phaseInverter_.reset();
        transformer_.reset();
        nfb_.reset();
        supply_ = dc.supply;
        supply_.prepare(sampleRate_ / supplyDiv_);
        rails_ = railsPrev_ = railsNext_ = dc.supply.getRails();
        loadAcc_ = {};
        supplyPhase_ = 0;
        prevSecOut_ = 0.0f;
        prevPIReturnCurrent_ = 0.0f;
        prevVnfb_ = 0.0f;
        warmVAk1_ = warmVAk2_ = dc.branch.vAk;
        warmVSk1_ = warmVSk2_ = dc.branch.vSk;
        lastBranch1_ = lastBranch2_ = dc.branch;
        cache1_ = {};
        cache2_ = {};
    }

    // --- Controls ---

    inline void setMaster(float master) noexcept {
        master_ = std::clamp(master, 0.0f, 1.0f);
    }

    inline void setPresence(float presence) noexcept {
        presence_ = std::clamp(presence, 0.0f, 1.0f);
        nfb_.setPresence(presence_);
    }

    inline void setResonance(float resonance) noexcept {
        resonance_ = std::clamp(resonance, 0.0f, 1.0f);
        nfb_.setResonance(resonance_);
    }

    inline void setFeedbackFactor(float factor) noexcept {
        nfb_.setFeedbackFactor(factor);
    }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
    [[nodiscard]] inline float getResonance() const noexcept { return resonance_; }
    /// Anode supply (C23 node, OT centre tap), instantaneous incl. mains ripple.
    [[nodiscard]] inline float getSupplyVoltage() const noexcept { return static_cast<float>(rails_.raw); }
    /// Drop of the anode supply below its idle average.
    [[nodiscard]] inline float getSagVoltage() const noexcept {
        return static_cast<float>(idleOperatingPoint().rawAverage - rails_.raw);
    }
    [[nodiscard]] inline float getScreenNodeVoltage() const noexcept { return static_cast<float>(rails_.screen); }
    [[nodiscard]] const BritLeadPowerSupply::Rails& getRails() const noexcept { return rails_; }
    [[nodiscard]] const BritLeadPowerSupply& getSupply() const noexcept { return supply_; }
    /// Grid bias in use (bias pot set for kIdleAnodeCurrent at the idle rails).
    [[nodiscard]] inline float getBiasVoltage() const noexcept { return vBias_; }

    /**
     * @brief Process a single audio sample (Vin from preamp/master).
     * @param vIn Input signal voltage from preamp (typically -20V .. +20V peak).
     * @param backEMF Instantaneous Back-EMF from speaker voice coil (Volts).
     * @return Output secondary voltage across speaker (Volts).
     */
    [[nodiscard]] inline float processSample(float vIn, float backEMF = 0.0f) noexcept {
        // 1. Master volume scaling
        const float vInputMaster = vIn * master_;

        // 2. Compute Negative Feedback voltage from previous sample's secondary output,
        // previous sample's PI return current, and Back-EMF
        const float vNfb = nfb_.processSample(prevSecOut_, prevPIReturnCurrent_, backEMF);
        prevVnfb_ = vNfb;

        // 3. Rails of the HT supply (#43): C23 anode node, C22 screen node, node X (PI)
        const float vSupply = static_cast<float>(rails_.raw);
        const float vSupplyPI = static_cast<float>(rails_.x);
        const float vScreenRail = static_cast<float>(rails_.screen);

        // 4. JCM800 2203 12AX7 Long-Tailed Pair Phase Inverter
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb, vSupplyPI);

        // 5. Update PI return current into Node F for next sample
        prevPIReturnCurrent_ = mutateNoPIReturnForTest_ ? 0.0f : phaseInverter_.getReturnCurrentToNodeF(vNfb);

        // 6. 100W EL34 Push-Pull Anode and Screen Currents (4x EL34, 2 tubes per branch)
        const auto b1 = solveBranchLoaded(drive.drivePos, vSupply, vScreenRail, warmVAk1_, warmVSk1_,
                                          kRLTube, vBias_, 2, mutateNoScreenFeedbackForTest_, &cache1_);
        const auto b2 = solveBranchLoaded(drive.driveNeg, vSupply, vScreenRail, warmVAk2_, warmVSk2_,
                                          kRLTube, vBias_, 2, mutateNoScreenFeedbackForTest_, &cache2_);

        warmVAk1_ = b1.vAk;
        warmVSk1_ = b1.vSk;
        warmVAk2_ = b2.vAk;
        warmVSk2_ = b2.vSk;

        lastBranch1_ = b1;
        lastBranch2_ = b2;

        const float ip1 = b1.iAnodeBranch;
        const float ip2 = b2.iAnodeBranch;

        // HT supply loads: anode currents on C23, screen currents on C22, PI + V2 on X, V1 on C21b
        stepSupply({static_cast<double>(b1.iAnodeBranch) + b2.iAnodeBranch,
                    static_cast<double>(b1.iScreenBranch) + b2.iScreenBranch,
                    phaseInverterSupplyCurrent(vSupplyPI) + kPreampXCurrent,
                    kPreampV1Current});

        // 7. Output Transformer with flux-dependent core saturation (#29)
        const float vThev = transformer_.processSample(ip1, ip2);

        // 8. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High impedance at resonance reduces coil current, lifting terminal voltage
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.40f;

    // --- HT supply loads of the preamp (#43) ---
    // DC currents of the BritLeadPreamp operating point with the 2203 supply nodes of the
    // 1981 voltage table (node 6 290 V, node 5 280 V): V2a (R12 100k, 169.6 V plate)
    // 1.20 mA + V2b cathode follower (R13 100k, 169.9 V cathode) 1.70 mA on node X;
    // first stage (214.4 V) 0.66 mA + cold clipper (253.8 V) 0.26 mA on the C21b node.
    // Constant loads (< 4 % of the idle supply current); the preamp nodes themselves are
    // not coupled to the supply.
    static constexpr double kPreampXCurrent = 2.90e-3;
    static constexpr double kPreampV1Current = 0.92e-3;

    /// Current drawn by the V3 long-tailed pair from node X (plate resistors R18 82k, R21 100k).
    [[nodiscard]] double phaseInverterSupplyCurrent(float vX) const noexcept {
        return (static_cast<double>(vX) - phaseInverter_.getVp1()) / 82000.0
             + (static_cast<double>(vX) - phaseInverter_.getVp2()) / 100000.0;
    }

    /// Idle anode current per EL34. The bias is adjustable (RV1 22k on the drawing), so
    /// the idle current, not a voltage, defines it. 44.77 mA is the idle current the
    /// 2203 model had before #43 (Vg1 = -38 V at the former fixed 460 V / 455 V rails);
    /// it is kept so that #43 changes the supply only. With the drawn supply the rails
    /// are higher (~477 V), so the bias pot is re-set to this current.
    static constexpr double kIdleAnodeCurrent = 0.04477;

    struct IdlePoint {
        float vBias = kVBias;       // Vg1 giving kIdleAnodeCurrent at the idle rails
        BritLeadPowerSupply supply;   // periodic steady state at 48 kHz, end of a settle run
        EL34BranchResult branch;    // one push-pull side at idle
        double rawAverage = 0.0;    // C23 node, averaged over one mains period
        double screenAverage = 0.0;
        double xAverage = 0.0;
    };

    /**
     * @brief Idle operating point of supply, PI and output valves, iterated to
     *        consistency. Depends only on circuit constants, so it is computed once
     *        per process (about 30 ms, not real-time) and copied by reset().
     */
    [[nodiscard]] static const IdlePoint& idleOperatingPoint() noexcept {
        static const IdlePoint point = [] {
            IdlePoint p;
            p.supply.prepare(48000.0);
            PhaseInverterBritLead pi;
            double raw = 477.0, screen = 473.0, x = 398.0;
            for (int round = 0; round < 5; ++round) {
                pi.computeOperatingPoint(static_cast<float>(x));
                const double iPi = (x - pi.getVp1DC()) / 82000.0 + (x - pi.getVp2DC()) / 100000.0;
                // bias pot set for the idle current at the current rails (secant on Vg1)
                auto idleAt = [&](float vb) {
                    return solveBranchLoaded(0.0f, static_cast<float>(raw), static_cast<float>(screen),
                                             static_cast<float>(raw) - 40.0f, static_cast<float>(screen) - 5.0f,
                                             kRLTube, vb, 2);
                };
                float b0 = p.vBias, b1 = p.vBias - 1.0f;
                double e0 = idleAt(b0).iAnodeSingle - kIdleAnodeCurrent;
                for (int k = 0; k < 30; ++k) {
                    const double e1 = idleAt(b1).iAnodeSingle - kIdleAnodeCurrent;
                    if (std::abs(e1) < 1.0e-9 || e1 == e0) { break; }
                    const float b2 = b1 - static_cast<float>(e1 * (b1 - b0) / (e1 - e0));
                    b0 = b1; e0 = e1; b1 = b2;
                }
                p.vBias = b1;
                p.branch = idleAt(p.vBias);
                const BritLeadPowerSupply::Loads loads{2.0 * p.branch.iAnodeBranch, 2.0 * p.branch.iScreenBranch,
                                                     iPi + kPreampXCurrent, kPreampV1Current};
                p.supply.settle(loads, round == 0 ? 1.5 : 0.5);
                // average over one mains period (960 steps at 48 kHz, 50 Hz)
                double sr = 0.0, ss = 0.0, sx = 0.0;
                constexpr int kPeriod = 960;
                for (int i = 0; i < kPeriod; ++i) {
                    const auto r = p.supply.process(loads);
                    sr += r.raw; ss += r.screen; sx += r.x;
                }
                raw = sr / kPeriod; screen = ss / kPeriod; x = sx / kPeriod;
            }
            p.rawAverage = raw; p.screenAverage = screen; p.xAverage = x;
            return p;
        }();
        return point;
    }
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // --- Output transformer (#29) ---
    static constexpr float kPrimaryImpedance = 1750.0f;     // Zaa, 100 W Dagnall/Drake primary
    static constexpr double kPrimaryInductance = 8.85;      // H, Hammond 1750U @ 1 kHz, 1 V OC
    static constexpr double kRatedPower = 100.0;            // W, Hammond 1750U
    static constexpr double kRatedDistortionFrequency = 70.0; // Hz, "distortion < 1 % @ 70 Hz"
    static constexpr double kRatedCoreDistortion = 0.01;
    [[nodiscard]] static double coreKneeFluxLinkage() noexcept {
        return OutputTransformerFluxCore::kneeFromRating(kRatedPower, kRatedDistortionFrequency,
                                                         kPrimaryImpedance, kPrimaryInductance,
                                                         kRatedCoreDistortion);
    }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterBritLead& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] PhaseInverterBritLead& getPhaseInverter() noexcept { return phaseInverter_; }
    [[nodiscard]] const OutputTransformerFluxCore& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetworkBritLead& getNFB() const noexcept { return nfb_; }
    [[nodiscard]] NFBNetworkBritLead& getNFB() noexcept { return nfb_; }
    [[nodiscard]] inline float getPhaseInverterSupplyVoltage() const noexcept {
        return phaseInverter_.getCurrentSupplyVoltage();
    }
    [[nodiscard]] inline float getVnfb() const noexcept { return prevVnfb_; }
    [[nodiscard]] inline float getPIReturnCurrent() const noexcept { return prevPIReturnCurrent_; }
    void setMutateNoPIReturnForTest(bool mutate) noexcept { mutateNoPIReturnForTest_ = mutate; }

    [[nodiscard]] const EL34BranchResult& getLastBranch1() const noexcept { return lastBranch1_; }
    [[nodiscard]] const EL34BranchResult& getLastBranch2() const noexcept { return lastBranch2_; }
    [[nodiscard]] inline float getScreenVoltageBranch1() const noexcept { return lastBranch1_.vSk; }
    [[nodiscard]] inline float getScreenDropBranch1() const noexcept { return lastBranch1_.screenDrop; }
    void setMutateNoScreenFeedbackForTest(bool mutate) noexcept { mutateNoScreenFeedbackForTest_ = mutate; }
    [[nodiscard]] bool getMutateNoScreenFeedbackForTest() const noexcept { return mutateNoScreenFeedbackForTest_; }

    /**
     * @brief Physical 100W Model 2203 EL34 Power Pentode Push-Pull Branch Current simulation.
     * 
     * Tube law anchored on the Mullard EL34 Issue 2 characteristics table
     * (Sheet 256-1 p. 1: Va = Vg2 = 250 V, Vg1 = -13.5 V -> Ia = 100 mA,
     * Ig2 = 14.9 mA), the reference Markus chose on 2026-12-08 (issue #8).
     * Note: Mullard's own curve family (pages 6-8) gives only ~83 mA at that
     * point; with this anchor the model runs hotter than the curves at
     * moderate bias (e.g. 86.8 vs 66.4 mA at Vg1 = -15 V), see
     * tools/el34_reference_audit.cpp. The curve-family fit of 2026-10-18
     * (c76977a) is superseded.
     *  - 4x EL34 in Class AB push-pull (2 tubes in parallel per branch).
     *  - Cathodes and suppressors (pins 1 & 8) grounded.
     *  - Screen grids (pin 4): R35, R36, R37, R38 = 1000 Ohm 5W per tube.
     *  - Screen grid amplification factor: mu_g1g2 = 11.0 (Mullard Issue 2, Sheet 256-1 p. 1).
     *  - Cathode perveance: Gk = 0.008961 A/V^1.5.
     *  - Nominal screen current ratio: k_screen0 = 0.129678 (14.9 mA / 114.9 mA linear partition).
     *  - Knee voltage: V_knee = 38.0 V.
     *  - Space-charge deflection factor below knee: k_divert = 0.95.
     *  - Thermal Boltzmann subthreshold parameter: Vt = 4.0138 V.
     *  - Emission saturation factor: beta = 0.1375.
     *  - Output load per tube: R_L_tube = 875.0 Ohm (Zaa = 1750 Ohm / 2).
     * 
     * Solves the coupled 2D non-linear system via Newton-Raphson with analytical Jacobian:
     *   f1(vAk, vSk) = vAk + Ia(vAk, vSk) * R_L_tube - vSupply = 0
     *   f2(vAk, vSk) = vSk + Ig2(vAk, vSk) * rScreen - vScreenRail = 0
     */
    static constexpr float kMuG1G2 = 11.0f;
    static constexpr float kVKnee = 38.0f;
    static constexpr float kScreen0 = 0.129678f;
    static constexpr float kDivert = 0.95f;
    static constexpr float kVt = 4.0138f;
    static constexpr float kBeta = 0.1375f;
    static constexpr float kGk = 0.008961f;
    static constexpr float kRLTube = 875.0f;
    static constexpr float kVBias = -38.0f;

    struct EL34BranchCache {
        float vSk = -1.0e30f;
        float vGk = -1.0e30f;
        float Ik = 0.0f;
        float Ia_p = 0.0f;
        float dIk_dvsk = 0.0f;

        float vAk = -1.0e30f;
        float th = 0.0f;
        float dth_dvak = 0.0f;
    };

    static inline void updateScreenLawCache(float vSk, float vGk, EL34BranchCache& cache) noexcept {
        cache.vSk = vSk;
        cache.vGk = vGk;
        const float eRaw = vGk + vSk / kMuG1G2;
        const float z = eRaw / kVt;
        float E = 0.0f;
        float dE_dvsk = 0.0f;

        if (z > 20.0f) [[unlikely]] {
            E = eRaw;
            dE_dvsk = 1.0f / kMuG1G2;
        } else if (z < -20.0f) [[unlikely]] {
            const float expTerm = std::exp(z);
            E = kVt * expTerm;
            dE_dvsk = (1.0f / kMuG1G2) * expTerm;
        } else {
            const float expTerm = std::exp(z);
            E = kVt * std::log1p(expTerm);
            dE_dvsk = (1.0f / kMuG1G2) * (expTerm / (1.0f + expTerm));
        }

        const float sqrtE = std::sqrt(std::max(0.0f, E));
        const float denom = 1.0f + kBeta * E;
        cache.Ik = kGk * (E * sqrtE) / denom;
        cache.Ia_p = (1.0f - kScreen0) * cache.Ik;
        const float dIk_dE = kGk * sqrtE * (1.5f + 0.5f * kBeta * E) / (denom * denom);
        cache.dIk_dvsk = dIk_dE * dE_dvsk;
    }

    static inline void updateAnodeLawCache(float vAk, EL34BranchCache& cache) noexcept {
        cache.vAk = vAk;
        cache.th = std::tanh(vAk / kVKnee);
        cache.dth_dvak = (1.0f - cache.th * cache.th) / kVKnee;
    }

    static inline void evaluateTubeLaw(
        float vAk, float vSk, float vGk,
        float& outIa, float& outIg2,
        float* outDIaDVak = nullptr,
        float* outDIaDVsk = nullptr,
        float* outDIg2DVak = nullptr,
        float* outDIg2DVsk = nullptr) noexcept
    {
        EL34BranchCache c{};
        updateScreenLawCache(vSk, vGk, c);
        updateAnodeLawCache(vAk, c);
        outIa = c.Ia_p * c.th;
        outIg2 = kScreen0 * c.Ik + c.Ia_p * (1.0f - c.th) * kDivert;

        if (outDIaDVak && outDIaDVsk && outDIg2DVak && outDIg2DVsk) {
            *outDIaDVak = c.Ia_p * c.dth_dvak;
            *outDIaDVsk = (1.0f - kScreen0) * c.dIk_dvsk * c.th;
            *outDIg2DVak = -c.Ia_p * kDivert * c.dth_dvak;
            *outDIg2DVsk = (kScreen0 + (1.0f - kScreen0) * (1.0f - c.th) * kDivert) * c.dIk_dvsk;
        }
    }

    static inline void evaluatePinCurrents(
        float vAk, float vSk, float vGk,
        float& outIa, float& outIg2) noexcept
    {
        evaluateTubeLaw(vAk, vSk, vGk, outIa, outIg2);
    }

    [[nodiscard]] static inline EL34BranchResult solveBranch(
        float vDrive,
        float vSupply,
        float vScreenRail,
        float warmVak,
        float warmVsk,
        bool mutateNoScreenFeedback = false,
        EL34BranchCache* extCache = nullptr) noexcept
    {
        return solveBranchLoaded(vDrive, vSupply, vScreenRail, warmVak, warmVsk,
                                 kRLTube, kVBias, 2, mutateNoScreenFeedback, extCache);
    }

    /**
     * @brief Same EL34 branch solve with the per-tube load, bias and number of
     *        parallel tubes as parameters (2203: 875 Ohm, -38 V, 2 tubes;
     *        2204: see PowerampEL34_2204). Tube law and 1k screen resistor are
     *        shared; with the 2203 arguments the result is bit-identical to the
     *        former hard-coded solver.
     */
    [[nodiscard]] static inline EL34BranchResult solveBranchLoaded(
        float vDrive,
        float vSupply,
        float vScreenRail,
        float warmVak,
        float warmVsk,
        float rLoadTube,
        float vBias,
        int tubesPerBranch,
        bool mutateNoScreenFeedback = false,
        EL34BranchCache* extCache = nullptr) noexcept
    {
        const float rScreen = mutateNoScreenFeedback ? 0.0f : 1000.0f;
        const float vGk = vDrive + vBias;

        float vAk = std::clamp(warmVak, 1.0f, vSupply);
        float vSk = std::clamp(warmVsk, 1.0f, vScreenRail);

        EL34BranchCache localCache{};
        EL34BranchCache& cache = (extCache != nullptr) ? *extCache : localCache;

        EL34BranchResult res;
        float Ia = 0.0f, Ig2 = 0.0f;

        for (int it = 0; it < 6; ++it) {
            res.iterations = it + 1;

            if (vSk != cache.vSk || vGk != cache.vGk) {
                updateScreenLawCache(vSk, vGk, cache);
            }
            if (vAk != cache.vAk) {
                updateAnodeLawCache(vAk, cache);
            }

            const float Ik = cache.Ik;
            const float Ia_p = cache.Ia_p;
            const float dIk_dvsk = cache.dIk_dvsk;
            const float th = cache.th;
            const float dth_dvak = cache.dth_dvak;

            Ia = Ia_p * th;
            Ig2 = kScreen0 * Ik + Ia_p * (1.0f - th) * kDivert;

            const float dIa_dvak = Ia_p * dth_dvak;
            const float dIa_dvsk = (1.0f - kScreen0) * dIk_dvsk * th;
            const float dIg2_dvak = -Ia_p * kDivert * dth_dvak;
            const float dIg2_dvsk = (kScreen0 + (1.0f - kScreen0) * (1.0f - th) * kDivert) * dIk_dvsk;

            const float f1 = vAk + Ia * rLoadTube - vSupply;
            const float f2 = vSk + Ig2 * rScreen - vScreenRail;

            const float J11 = 1.0f + rLoadTube * dIa_dvak;
            const float J12 = rLoadTube * dIa_dvsk;
            const float J21 = rScreen * dIg2_dvak;
            const float J22 = 1.0f + rScreen * dIg2_dvsk;

            const float det = J11 * J22 - J12 * J21;
            const float invDet = (det > 1e-6f) ? (1.0f / det) : 1.0f;

            const float deltaAk = (J22 * f1 - J12 * f2) * invDet;
            const float deltaSk = (-J21 * f1 + J11 * f2) * invDet;

            vAk = std::clamp(vAk - deltaAk, 1.0f, vSupply);
            vSk = std::clamp(vSk - deltaSk, 1.0f, vScreenRail);

            if (std::max(std::abs(deltaAk), std::abs(deltaSk)) < 1e-4f) {
                break;
            }
        }

        if (vSk != cache.vSk || vAk != cache.vAk) {
            if (vSk != cache.vSk) {
                updateScreenLawCache(vSk, vGk, cache);
            }
            if (vAk != cache.vAk) {
                updateAnodeLawCache(vAk, cache);
            }
            Ia = cache.Ia_p * cache.th;
            Ig2 = kScreen0 * cache.Ik + cache.Ia_p * (1.0f - cache.th) * kDivert;
        }

        res.vAk = vAk;
        res.vSk = vSk;
        res.screenDrop = vScreenRail - vSk;
        res.iAnodeSingle = Ia;
        res.iScreenSingle = Ig2;
        const float nTubes = static_cast<float>(tubesPerBranch);
        res.iAnodeBranch = nTubes * Ia;
        res.iScreenBranch = nTubes * Ig2;

        return res;
    }

private:
    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float resonance_ = 0.0f; // Authentic stock 2203 has no Resonance / Depth control
    float prevSecOut_ = 0.0f;
    float prevPIReturnCurrent_ = 0.0f;
    float prevVnfb_ = 0.0f;
    bool mutateNoPIReturnForTest_ = false;
    bool mutateNoScreenFeedbackForTest_ = false;

    float vBias_ = kVBias;      // set by reset() from idleOperatingPoint()
    float warmVAk1_ = 420.83f;
    float warmVSk1_ = 448.33f;
    float warmVAk2_ = 420.83f;
    float warmVSk2_ = 448.33f;
    EL34BranchResult lastBranch1_{};
    EL34BranchResult lastBranch2_{};
    EL34BranchCache cache1_{};
    EL34BranchCache cache2_{};

    PhaseInverterBritLead phaseInverter_;
    BritLeadPowerSupply supply_;
    BritLeadPowerSupply::Rails rails_{}, railsPrev_{}, railsNext_{};
    BritLeadPowerSupply::Loads loadAcc_{};
    int supplyDiv_ = 1;
    int supplyPhase_ = 0;

    void stepSupply(const BritLeadPowerSupply::Loads& l) noexcept {
        loadAcc_.plate += l.plate; loadAcc_.screen += l.screen; loadAcc_.x += l.x; loadAcc_.v1 += l.v1;
        if (++supplyPhase_ >= supplyDiv_) {
            const double k = 1.0 / supplyDiv_;
            const BritLeadPowerSupply::Loads avg{loadAcc_.plate * k, loadAcc_.screen * k, loadAcc_.x * k, loadAcc_.v1 * k};
            railsPrev_ = railsNext_;
            railsNext_ = supply_.process(avg);
            loadAcc_ = {};
            supplyPhase_ = 0;
        }
        const double f = static_cast<double>(supplyPhase_ + 1) / supplyDiv_;
        auto lerp = [f](double a, double b) { return a + f * (b - a); };
        rails_.raw = lerp(railsPrev_.raw, railsNext_.raw);
        rails_.screen = lerp(railsPrev_.screen, railsNext_.screen);
        rails_.x = lerp(railsPrev_.x, railsNext_.x);
        rails_.v1 = lerp(railsPrev_.v1, railsNext_.v1);
        rails_.chokeCurrent = railsNext_.chokeCurrent;
        rails_.rectifierCurrent = railsNext_.rectifierCurrent;
    }
    OutputTransformerFluxCore transformer_{kPrimaryImpedance, 8.0f, kPrimaryInductance, coreKneeFluxLinkage()};
    NFBNetworkBritLead nfb_;
};

} // namespace dsp::circuits::poweramps

