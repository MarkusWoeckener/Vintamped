#pragma once

#include "PowerampBase.h"
#include "PhaseInverterBassman.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Fender 5F6-A Bassman Push-Pull Power Amp (2x 6L6GC / 5881).
 * 
 * Circuit topology and explicit remaining approximations:
 *  - PI/Presence/couplers are coupled nodal components with GE12AX7 curves.
 *  - Power tubes, screen loading, GZ34 supply and transformer below remain
 *    reduced models pending original5881/supply calibration.
 *  - Long-Tailed Pair (LTP) 12AX7 Phase Inverter:
 *      Ra1 = 82k, Ra2 = 100k plate load asymmetry, Rk = 470 Ohm, Rtail = 10k.
 *  - 2x 6L6GC Beam Power Tetrodes in Class AB Push-Pull:
 *      Child-Langmuir 3/2-law space charge (E*sqrt(E)) with knee voltage Vknee ~ 50V
 *      and screen grid saturation (no empirical polynomial powers).
 *  - GZ34 Tube Rectifier Dynamic Sag (~8% sag, 8ms attack, 80ms release).
 *  - Output Transformer: 4.0k primary to 2 Ohm secondary with magnetic core saturation.
 *  - Negative Feedback: 27k resistor fed from 2 Ohm secondary tap into a 5k presence pot with 0.1uF wiper-to-ground.
 * 
 * Controls:
 *  - Internal level multiplier (fixed at1 in Bassman UI; original amp has no master)
 *  - Presence [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept, C++20.
 */
class Poweramp6L6 {
public:
    Poweramp6L6() noexcept {
        sag_.setNominalVoltage(460.0f);
        sag_.setMaxSagRatio(0.08f); // 8% GZ34 tube rectifier sag
        sag_.setTimeConstants(0.008f, 0.080f); // 8ms attack, 80ms release

        transformer_.setPrimaryImpedance(4000.0f);
        transformer_.setSecondaryImpedance(2.0f);
        transformer_.setSaturationVoltage(450.0f);
        transformer_.setNominalSupplyVoltage(460.0f);

        phaseInverter_.setPresence(presence_);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        sag_.prepare(sampleRate_);
        transformer_.prepare(sampleRate_);
        phaseInverter_.setPresence(presence_);
        reset();
    }

    void reset() noexcept {
        phaseInverter_.reset();
        sag_.reset();
        transformer_.reset();
        prevSecOut_ = 0.0f;
    }

    // --- Controls ---

    inline void setMaster(float master) noexcept {
        master_ = std::clamp(master, 0.0f, 1.0f);
    }

    inline void setPresence(float presence) noexcept {
        presence_ = std::clamp(presence, 0.0f, 1.0f);
        phaseInverter_.setPresence(presence_);
    }

    inline void setSagAmount(float amount) noexcept {
        sag_.setSagAmount(amount);
    }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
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

        // Original two-triode PI, 27k secondary feedback, presence pot and
        // five coupling capacitors form one loaded network. The PI rail remains
        // a nominal385V boundary pending full power-supply network integration.
        const auto drive = phaseInverter_.processSample(vInputMaster,prevSecOut_,385.0f,-48.0f);

        return processGridDrive(drive.drivePos,drive.driveNeg,backEMF);
    }

    // A complete Bassman V1/V2/tone/PI solver supplies these already loaded
    // grid drives. No second PI or coupling-capacitor state is advanced here.
    float processGridDrive(float drivePos,float driveNeg,float backEMF=0) noexcept {
        // 4. Instantaneous B+ voltage from GZ34 Sag model
        const float vSupply = sag_.getSupplyVoltage();

        // 5. 2x 6L6GC Push-Pull Anode Currents (Beam Tetrode Knee & Space-Charge)
        const float ip1 = compute6L6Current(drivePos, vSupply);
        const float ip2 = compute6L6Current(driveNeg, vSupply);

        // Current demand for GZ34 sag detector (quiescent ~48 mA at -48V bias)
        constexpr float kQuiescentTotal = 0.048f;
        const float currentDemand = std::max(0.0f, (ip1 + ip2 - kQuiescentTotal) / 0.150f);
        sag_.update(currentDemand);

        // 6. Output Transformer (4.0k:2 Ohm with core saturation)
        const float vThev = transformer_.processSample(ip1, ip2, vSupply);

        // 7. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    float getSecondaryVoltage()const noexcept{return prevSecOut_;}

    static constexpr float kLoadImpedance = 0.28f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access. getPhaseInverter is the standalone
    // stage; full Bassman RigManager uses BassmanPreamp::getCoupledNetwork().
    [[nodiscard]] const PhaseInverterBassman& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformer& getTransformer() const noexcept { return transformer_; }

private:
    /**
     * @brief Physical 6L6GC Beam Power Tetrode Anode Current equation.
     * Replaces empirical power-law with Child-Langmuir 3/2-law space charge (E*sqrt(E))
     * and knee voltage (Vknee ~ 50V) screen grid saturation.
     */
    [[nodiscard]] static inline float compute6L6Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -48.0f; // 5F6-A fixed bias voltage
        constexpr float mu_g2 = 8.0f;    // 6L6GC screen grid amplification factor
        constexpr float V_knee = 50.0f;  // 50V knee voltage
        constexpr float R_L_prime = 1000.0f; // 4k primary / 4 for push-pull class AB

        // Control grid voltage
        float vgk = vDrive + V_bias;
        // Grid current and output-cap charge are solved by PhaseInverterBassman.
        // Do not apply a second empirical voltage clamp here.

        // Effective space charge acceleration potential (Vg1 + Vg2/mu_g2)
        const float vEff = vgk + (vSupply / mu_g2);

        // Boltzmann thermal emission tail near cutoff for smooth C1 transition
        constexpr float Vt = 1.5f;
        float E = 0.0f;
        if (vEff > 3.0f * Vt) {
            E = vEff;
        } else if (vEff < -3.0f * Vt) {
            E = Vt * std::exp(vEff / Vt);
        } else {
            E = Vt * std::log1p(std::exp(vEff / Vt));
        }

        // Child-Langmuir 3/2-power space charge current: I = G * E * sqrt(E)
        constexpr float G = 0.00075f; // Perveance scale yielding ~33mA quiescent at Vbias=-48V, Vb=460V
        const float iSpace = G * E * std::sqrt(E);

        // Dynamic plate voltage drop and Beam Tetrode Knee Saturation
        // Under high current, Va drops towards Vknee (~50V), where electrons divert to screen grid
        const float vPlate = std::max(vSupply - iSpace * R_L_prime, 1.0f);
        const float kneeFactor = vPlate / std::sqrt(vPlate * vPlate + V_knee * V_knee);

        // Total physical anode current with soft high-drive saturation
        return 0.0015f + iSpace * kneeFactor / (1.0f + 0.12f * (iSpace / 0.220f));
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float prevSecOut_ = 0.0f;

    PhaseInverterBassman phaseInverter_;
    PowerSupplySag sag_{460.0f, 0.08f, 0.008f, 0.080f};
    OutputTransformer transformer_{4000.0f, 2.0f, 450.0f}; // 4.0k:2 Ohm OT
};

} // namespace dsp::circuits::poweramps

