#pragma once

#include "PowerampBase.h"
#include "PhaseInverterJCM800.h"
#include "NFBNetworkJCM800.h"
#include "OutputTransformerFluxCore.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Marshall JCM800 Model 2203 100W Push-Pull Power Amp (4x EL34 Pentodes).
 * 
 * Physical topology:
 *  - Long-Tailed Pair (LTP) 12AX7 Phase Inverter.
 *  - 4x EL34 Power Pentodes in Class AB push-pull (2 tubes in parallel per branch).
 *  - Silicon Diode Rectifier: Stiff power supply with low sag (~4%), punchy transient attack.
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
        sag_.setNominalVoltage(460.0f);
        sag_.setMaxSagRatio(0.04f); // 4% stiff diode rectifier sag
        sag_.setTimeConstants(0.005f, 0.050f); // 5ms attack, 50ms release
        // Authentic 2203 NFB & Presence network per Drawing 2 (nominal ~0.02622 at DC)
        nfb_.setPresence(0.5f);
        nfb_.setResonance(0.0f); // Authentic stock 2203 has no Resonance / Depth control
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        sag_.prepare(sampleRate_);
        transformer_.prepare(sampleRate_);
        nfb_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        phaseInverter_.reset();
        sag_.reset();
        transformer_.reset();
        nfb_.reset();
        prevSecOut_ = 0.0f;
        prevPIReturnCurrent_ = 0.0f;
        prevVnfb_ = 0.0f;
        warmVAk1_ = 420.83f;
        warmVSk1_ = 448.33f;
        warmVAk2_ = 420.83f;
        warmVSk2_ = 448.33f;
        lastBranch1_ = {};
        lastBranch2_ = {};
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
    [[nodiscard]] inline float getSupplyVoltage() const noexcept { return sag_.getSupplyVoltage(); }
    [[nodiscard]] inline float getSagVoltage() const noexcept { return sag_.getSagVoltage(); }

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

        // 3. Instantaneous B+ voltage from stiff power supply model
        const float vSupply = sag_.getSupplyVoltage();

        // In 2203, Phase Inverter node X is fed through 10k dropper from B+ (nominal 400V from 460V)
        const float vSupplyPI = vSupply * (400.0f / 460.0f);

        // Screen rail is fed through choke T1 from main B+ (nominal 455V from 460V)
        const float vScreenRail = vSupply * (455.0f / 460.0f);

        // 4. JCM800 2203 12AX7 Long-Tailed Pair Phase Inverter
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb, vSupplyPI);

        // 5. Update PI return current into Node F for next sample
        prevPIReturnCurrent_ = mutateNoPIReturnForTest_ ? 0.0f : phaseInverter_.getReturnCurrentToNodeF(vNfb);

        // 6. 100W EL34 Push-Pull Anode and Screen Currents (4x EL34, 2 tubes per branch)
        const auto b1 = solveBranch(drive.drivePos, vSupply, vScreenRail, warmVAk1_, warmVSk1_, mutateNoScreenFeedbackForTest_, &cache1_);
        const auto b2 = solveBranch(drive.driveNeg, vSupply, vScreenRail, warmVAk2_, warmVSk2_, mutateNoScreenFeedbackForTest_, &cache2_);

        warmVAk1_ = b1.vAk;
        warmVSk1_ = b1.vSk;
        warmVAk2_ = b2.vAk;
        warmVSk2_ = b2.vSk;

        lastBranch1_ = b1;
        lastBranch2_ = b2;

        const float ip1 = b1.iAnodeBranch;
        const float ip2 = b2.iAnodeBranch;

        // Current demand for stiff power supply: includes anode and screen currents (205.76mA quiescent total for 4 tubes)
        constexpr float kQuiescentTotal = 4.0f * (0.04477f + 0.00667f);
        const float totalCurrent = b1.iAnodeBranch + b2.iAnodeBranch + b1.iScreenBranch + b2.iScreenBranch;
        const float currentDemand = std::max(0.0f, (totalCurrent - kQuiescentTotal) / 0.400f);
        sag_.update(currentDemand);

        // 7. Output Transformer with flux-dependent core saturation (#29)
        const float vThev = transformer_.processSample(ip1, ip2);

        // 8. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High impedance at resonance reduces coil current, lifting terminal voltage
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.40f;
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
    [[nodiscard]] const PhaseInverterJCM800& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] PhaseInverterJCM800& getPhaseInverter() noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformerFluxCore& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetworkJCM800& getNFB() const noexcept { return nfb_; }
    [[nodiscard]] NFBNetworkJCM800& getNFB() noexcept { return nfb_; }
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

    float warmVAk1_ = 420.83f;
    float warmVSk1_ = 448.33f;
    float warmVAk2_ = 420.83f;
    float warmVSk2_ = 448.33f;
    EL34BranchResult lastBranch1_{};
    EL34BranchResult lastBranch2_{};
    EL34BranchCache cache1_{};
    EL34BranchCache cache2_{};

    PhaseInverterJCM800 phaseInverter_;
    PowerSupplySag sag_{460.0f, 0.04f, 0.005f, 0.050f};
    OutputTransformerFluxCore transformer_{kPrimaryImpedance, 8.0f, kPrimaryInductance, coreKneeFluxLinkage()};
    NFBNetworkJCM800 nfb_;
};

} // namespace dsp::circuits::poweramps

