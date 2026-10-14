#pragma once

#include "PowerampBase.h"
#include "PhaseInverterJCM800.h"
#include "NFBNetworkJCM800.h"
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
 *  - Dagnall C1998 / Drake 784-139 style Output Transformer (1.75k to 8 Ohm) with aggressive British bite.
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
        transformer_.setPrimaryImpedance(1750.0f); // 100W 4x EL34 Dagnall/Drake primary (Zaa = 1750 Ohm)
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(420.0f);
        transformer_.setNominalSupplyVoltage(460.0f);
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
        const auto b1 = solveBranch(drive.drivePos, vSupply, vScreenRail, warmVAk1_, warmVSk1_, mutateNoScreenFeedbackForTest_);
        const auto b2 = solveBranch(drive.driveNeg, vSupply, vScreenRail, warmVAk2_, warmVSk2_, mutateNoScreenFeedbackForTest_);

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

        // 7. Output Transformer with core saturation
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 8. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High impedance at resonance reduces coil current, lifting terminal voltage
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.40f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterJCM800& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] PhaseInverterJCM800& getPhaseInverter() noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }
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
     * Derived from Mullard EL34 / Philips Data Handbook:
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
    static inline void evaluatePinCurrents(
        float vAk, float vSk, float vGk,
        float& outIa, float& outIg2) noexcept
    {
        constexpr float mu_g1g2 = 11.0f;
        constexpr float V_knee = 38.0f;
        constexpr float k_screen0 = 0.129678f;
        constexpr float k_divert = 0.95f;
        constexpr float Vt = 4.0138f;
        constexpr float beta = 0.1375f;
        constexpr float Gk = 0.008961f;

        const float eRaw = vGk + vSk / mu_g1g2;
        const float z = eRaw / Vt;
        float E = 0.0f;
        if (z > 20.0f) {
            E = eRaw;
        } else if (z < -20.0f) {
            E = Vt * std::exp(z);
        } else {
            E = Vt * std::log1p(std::exp(z));
        }

        const float sqrtE = std::sqrt(std::max(0.0f, E));
        const float denom = 1.0f + beta * E;
        const float Ik = Gk * (E * sqrtE) / denom;
        const float th = std::tanh(vAk / V_knee);
        const float Ia_p = (1.0f - k_screen0) * Ik;
        outIa = Ia_p * th;
        outIg2 = k_screen0 * Ik + Ia_p * (1.0f - th) * k_divert;
    }

    [[nodiscard]] static inline EL34BranchResult solveBranch(
        float vDrive,
        float vSupply,
        float vScreenRail,
        float warmVak,
        float warmVsk,
        bool mutateNoScreenFeedback = false) noexcept
    {
        constexpr float mu_g1g2 = 11.0f;
        constexpr float V_knee = 38.0f;
        constexpr float k_screen0 = 0.129678f;
        constexpr float k_divert = 0.95f;
        constexpr float Vt = 4.0138f;
        constexpr float beta = 0.1375f;
        constexpr float R_L_tube = 875.0f;
        constexpr float Gk = 0.008961f;
        constexpr float V_bias = -38.0f;

        const float rScreen = mutateNoScreenFeedback ? 0.0f : 1000.0f;
        const float vGk = vDrive + V_bias;

        float vAk = std::clamp(warmVak, 1.0f, vSupply);
        float vSk = std::clamp(warmVsk, 1.0f, vScreenRail);

        EL34BranchResult res;

        for (int it = 0; it < 6; ++it) {
            res.iterations = it + 1;
            vAk = std::clamp(vAk, 1.0f, vSupply);
            vSk = std::clamp(vSk, 1.0f, vScreenRail);

            const float eRaw = vGk + vSk / mu_g1g2;
            const float z = eRaw / Vt;
            float E = 0.0f;
            float dE_dvsk = 0.0f;

            if (z > 20.0f) {
                E = eRaw;
                dE_dvsk = 1.0f / mu_g1g2;
            } else if (z < -20.0f) {
                const float expTerm = std::exp(z);
                E = Vt * expTerm;
                dE_dvsk = (1.0f / mu_g1g2) * expTerm;
            } else {
                const float expTerm = std::exp(z);
                E = Vt * std::log1p(expTerm);
                dE_dvsk = (1.0f / mu_g1g2) * (expTerm / (1.0f + expTerm));
            }

            const float sqrtE = std::sqrt(std::max(0.0f, E));
            const float denom = 1.0f + beta * E;
            const float Ik = Gk * (E * sqrtE) / denom;
            const float dIk_dE = Gk * sqrtE * (1.5f + 0.5f * beta * E) / (denom * denom);
            const float dIk_dvsk = dIk_dE * dE_dvsk;

            const float th = std::tanh(vAk / V_knee);
            const float dth_dvak = (1.0f - th * th) / V_knee;

            const float Ia_p = (1.0f - k_screen0) * Ik;
            const float Ia = Ia_p * th;
            const float Ig2 = k_screen0 * Ik + Ia_p * (1.0f - th) * k_divert;

            const float f1 = vAk + Ia * R_L_tube - vSupply;
            const float f2 = vSk + Ig2 * rScreen - vScreenRail;

            const float dIa_dvak = Ia_p * dth_dvak;
            const float dIa_dvsk = (1.0f - k_screen0) * dIk_dvsk * th;

            const float dIg2_dvak = -Ia_p * k_divert * dth_dvak;
            const float dIg2_dvsk = (k_screen0 + (1.0f - k_screen0) * (1.0f - th) * k_divert) * dIk_dvsk;

            const float J11 = 1.0f + R_L_tube * dIa_dvak;
            const float J12 = R_L_tube * dIa_dvsk;
            const float J21 = rScreen * dIg2_dvak;
            const float J22 = 1.0f + rScreen * dIg2_dvsk;

            const float det = J11 * J22 - J12 * J21;
            const float invDet = (det > 1e-6f) ? (1.0f / det) : 1.0f;

            const float deltaAk = (J22 * f1 - J12 * f2) * invDet;
            const float deltaSk = (-J21 * f1 + J11 * f2) * invDet;

            vAk -= deltaAk;
            vSk -= deltaSk;

            if (std::max(std::abs(deltaAk), std::abs(deltaSk)) < 1e-4f) {
                break;
            }
        }

        vAk = std::clamp(vAk, 1.0f, vSupply);
        vSk = std::clamp(vSk, 1.0f, vScreenRail);

        // Final evaluation of currents at converged operating point
        const float eRaw = vGk + vSk / mu_g1g2;
        const float z = eRaw / Vt;
        float E = 0.0f;
        if (z > 20.0f) {
            E = eRaw;
        } else if (z < -20.0f) {
            E = Vt * std::exp(z);
        } else {
            E = Vt * std::log1p(std::exp(z));
        }

        const float sqrtE = std::sqrt(std::max(0.0f, E));
        const float denom = 1.0f + beta * E;
        const float Ik = Gk * (E * sqrtE) / denom;
        const float th = std::tanh(vAk / V_knee);
        const float Ia_p = (1.0f - k_screen0) * Ik;
        const float Ia = Ia_p * th;
        const float Ig2 = k_screen0 * Ik + Ia_p * (1.0f - th) * k_divert;

        res.vAk = vAk;
        res.vSk = vSk;
        res.screenDrop = vScreenRail - vSk;
        res.iAnodeSingle = Ia;
        res.iScreenSingle = Ig2;
        res.iAnodeBranch = 2.0f * Ia;
        res.iScreenBranch = 2.0f * Ig2;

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

    PhaseInverterJCM800 phaseInverter_;
    PowerSupplySag sag_{460.0f, 0.04f, 0.005f, 0.050f};
    OutputTransformer transformer_{1750.0f, 8.0f, 420.0f};
    NFBNetworkJCM800 nfb_;
};

} // namespace dsp::circuits::poweramps

