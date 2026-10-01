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

        // 4. JCM800 2203 12AX7 Long-Tailed Pair Phase Inverter
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb, vSupplyPI);

        // 5. Update PI return current into Node F for next sample
        prevPIReturnCurrent_ = mutateNoPIReturnForTest_ ? 0.0f : phaseInverter_.getReturnCurrentToNodeF(vNfb);

        // 6. 100W EL34 Push-Pull Anode Currents (4x EL34, 2 tubes per branch)
        const float ip1 = computeEL34Current(drive.drivePos, vSupply);
        const float ip2 = computeEL34Current(drive.driveNeg, vSupply);

        // Current demand for stiff power supply (100W: 140mA quiescent total)
        constexpr float kQuiescentTotal = 0.140f;
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.360f);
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

private:
    /**
     * @brief Physical 100W Model 2203 EL34 Power Pentode Push-Pull Branch Current simulation.
     * 
     * Circuit physics:
     *  - 2x EL34 in parallel per push-pull branch (4x EL34 total).
     *  - Quiescent bias V_bias = -36V with realistic cutoff V_cutoff = -58V to -60V (~24V dynamic headroom).
     *  - Child-Langmuir space charge acceleration with smooth Boltzmann thermal subthreshold tail.
     *  - Output load R_L = 437.5 Ohm (Zaa = 1750 Ohm / 4) per branch in Class AB.
     *  - Sharp pentode knee Vknee = 40V solved via Newton-Raphson load-line intersection.
     *  - Aggressive 3rd-harmonic (k3) odd-harmonic punch and authentic Marshall dynamic bite.
     */
    [[nodiscard]] static inline float computeEL34Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -38.0f; // Authentic 2203 fixed bias (-38V)
        constexpr float V_cutoff = -60.0f;
        constexpr float V_knee = 40.0f;
        constexpr float R_L = 437.5f;   // 1750 Ohm primary / 4 for 100W push-pull Class AB
        constexpr float Vt = 1.8f;
        constexpr float G = 3.0835e-5f; // Yields 70mA quiescent per branch (35mA per EL34) at Vbias=-38V, Vb=460V

        // Control grid voltage directly from solved dynamic coupling stage (Vgk = vDrive + V_bias)
        const float vgk = vDrive + V_bias;

        // Space charge acceleration potential relative to cutoff
        const float vx = vgk - V_cutoff;

        // Smooth thermal Boltzmann subthreshold emission tail (smooth C1/C2 transition)
        float vEff = 0.0f;
        if (vx > 3.0f * Vt) {
            vEff = vx;
        } else if (vx < -3.0f * Vt) {
            vEff = Vt * std::exp(vx / Vt);
        } else {
            vEff = Vt * std::log1p(std::exp(vx / Vt));
        }

        const float iCmd = G * (vEff * vEff * std::sqrt(vEff));

        // 3. Physical Pentode Knee Saturation:
        // Solve Vak = Vsupply - Ia * R_L, with Ia = iCmd * tanh(Vak / V_knee).
        // Let x = Vak / V_knee, x0 = Vsupply / V_knee, gamma = (iCmd * R_L) / V_knee.
        // System: x + gamma * tanh(x) = x0.
        const float invVknee = 1.0f / V_knee;
        const float x0 = vSupply * invVknee;
        const float gamma = (iCmd * R_L) * invVknee;

        // Fast initial guess based on linear vs saturated region
        float x = (gamma < x0 - 1.0f) ? (x0 - gamma) : (x0 / (1.0f + gamma));

        // 2 Newton-Raphson iterations (converges to <0.1% error)
        for (int iter = 0; iter < 2; ++iter) {
            const float th = std::tanh(x);
            const float f = x + gamma * th - x0;
            const float df = 1.0f + gamma * (1.0f - th * th);
            x -= f / df;
        }

        x = std::max(0.0f, x);
        const float vAk = x * V_knee;
        const float ia = std::max(0.0f, (vSupply - vAk) / R_L);

        return ia;
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float resonance_ = 0.0f; // Authentic stock 2203 has no Resonance / Depth control
    float prevSecOut_ = 0.0f;
    float prevPIReturnCurrent_ = 0.0f;
    float prevVnfb_ = 0.0f;
    bool mutateNoPIReturnForTest_ = false;

    PhaseInverterJCM800 phaseInverter_;
    PowerSupplySag sag_{460.0f, 0.04f, 0.005f, 0.050f};
    OutputTransformer transformer_{1750.0f, 8.0f, 420.0f};
    NFBNetworkJCM800 nfb_;
};

} // namespace dsp::circuits::poweramps
