#pragma once

#include "PowerampBase.h"
#include "PhaseInverterBritKT66.h"
#include "OutputTransformerFluxCore.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Marshall JTM45 / 1962 Bluesbreaker 30W Push-Pull Power Amp (2x KT66).
 * 
 * Schematic Reference:
 *  - Marshall Amplification Ltd., JTM45 / Model 1962 "Tremolo 50W", Title: "BASIC SCHEMATIC FOR MARSHALL TREM AMPS TYPES 1961, 1962, 1987/T" (PI is V4).
 *  - Architecture & Coupling Specification: docs/adr/0007-brit-kt66-phase-inverter-and-output-coupling.md.
 * 
 * Physical topology:
 *  - Circuit-accurate 12AX7 Long-Tailed Pair (LTP) Phase Inverter with 82k/100k plate asymmetry,
 *    full DC return path (Rtail_total_DC = 14688.75 Ohm), dynamic Cg2 (0.1uF) AC feedback coupling to NFB node,
 *    dynamic 0.1uF output coupling caps into 220k KT66 grid leaks (fc = 7.234 Hz) with stored charge,
 *    blocking distortion, exponential recovery (tau = 22 ms), and plate load back-reaction.
 *  - 2x KT66 Beam Tetrodes in Class AB push-pull with Kinkless Tetrode transfer.
 *  - GZ34 Tube Rectifier Sag: up to 15% voltage sag under sustained overdrive.
 *  - Drake 784-103 Output Transformer (8k primary [AG][TAD], 8 Ohm tap) with
 *    flux-dependent core saturation (OutputTransformerFluxCore, issue #57).
 *    The former OutputTransformer limited the anode-to-anode voltage to 380 V at
 *    every frequency and capped the stage at ~10 W into 8 Ohm; the KT66 stage
 *    itself delivers ~31 W (JTM45: 30 W class).
 *    No Drake 784-103 datasheet with core data exists. The core data (primary
 *    inductance, rating) are those of its drop-in replacement Hammond 1750Q
 *    ("Marshall JTM 45", 7371 CT, 50 W, 70 Hz - 15 kHz, < 1 % distortion at
 *    70 Hz, Lp 38.0 H at 1 kHz 1 V OC) [HM]. The knee is placed at 1 % core THD
 *    at the 1750Q's own rated power/impedance and 70 Hz (as #29).
 *    [AG] ampgarage.com forum "Primary impedance of original jtm 45 ot?":
 *         RS Deluxe 6k6, later Drake 784-103 "8k primary to 8, 16 & 100V".
 *    [TAD] tubeampdoctor.com JTM45 2xKT66 OT (784-103 data): R A-A ca. 8 kOhm.
 *    [HM] Hammond 1750Q datasheet (tubeampdoctor.com/media/pdf/87/b3/de/1750q.pdf).
 * 
 * Controls:
 *  - Master Volume [0.0 .. 1.0]
 *  - Presence [0.0 .. 1.0]
 *  - Sag Amount [0.0 .. 1.0]
 * 
 * Zero-Heap in audio path, inline, noexcept.
 */
class PowerampKT66 {
public:
    PowerampKT66() noexcept {
        sag_.setNominalVoltage(400.0f);
        sag_.setMaxSagRatio(0.15f); // 15% GZ34 tube rectifier sag
        sag_.setTimeConstants(0.015f, 0.100f); // 15ms attack, 100ms release
        nfb_.setFeedbackFactor(0.156f); // Authentic JTM45 27k into 5k Presence pot (beta = 5 / 32 = 0.15625)
        nfb_.setPresence(0.5f);
        nfb_.setResonance(0.0f);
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
    }

    // --- Controls ---

    inline void setMaster(float master) noexcept {
        master_ = std::clamp(master, 0.0f, 1.0f);
    }

    inline void setPresence(float presence) noexcept {
        presence_ = std::clamp(presence, 0.0f, 1.0f);
        nfb_.setPresence(presence_);
    }

    inline void setSagAmount(float sag) noexcept {
        sagAmount_ = std::clamp(sag, 0.0f, 1.0f);
        sag_.setSagAmount(sagAmount_);
    }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
    [[nodiscard]] inline float getSagAmount() const noexcept { return sagAmount_; }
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

        // 2. Compute Negative Feedback voltage from previous sample's secondary output & Back-EMF
        const float vNfb = nfb_.processSample(prevSecOut_, backEMF);

        // 3. Instantaneous B+ voltage from Sag model (tracks supply sag)
        const float vSupply = sag_.getSupplyVoltage();

        // In JTM45, Phase Inverter is fed from decoupled Node C (nominal 390V from 400V B+ rail, 0.975x)
        const float vSupplyPI = vSupply * (390.0f / 400.0f);

        // 4. JTM45 12AX7 Long-Tailed Pair Phase Inverter (circuit-accurate differential stage)
        const auto drive = phaseInverter_.processSample(vInputMaster, vNfb, vSupplyPI);

        // 5. 2x KT66 Push-Pull Anode & Cathode Currents (Kinkless Beam Tetrode transfer)
        const auto tube1 = computeKT66Current(drive.drivePos, vSupply);
        const auto tube2 = computeKT66Current(drive.driveNeg, vSupply);

        // Current demand for GZ34 sag detector (total cathode current including screen grids)
        constexpr float kQuiescentTotal = 0.076f;
        const float currentDemand = std::max(0.0f, (tube1.iCathode + tube2.iCathode - kQuiescentTotal) / 0.100f);
        sag_.update(currentDemand);

        // 6. Output Transformer with flux-dependent core saturation (#57)
        const float vThev = transformer_.processSample(tube1.iPlate, tube2.iPlate);

        // 7. Dynamic voice-coil impedance loading (Thévenin terminal voltage)
        // High impedance at resonance reduces coil current, lifting terminal voltage
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;

        return vSec;
    }

    static constexpr float kLoadImpedance = 0.50f;

    // --- Output transformer (#57) ---
    static constexpr float kPrimaryImpedance = 8000.0f;          // Zaa, Drake 784-103 [AG][TAD]
    static constexpr double kPrimaryInductance = 38.0;           // H, Hammond 1750Q, 1 kHz 1 V OC [HM]
    static constexpr double kRatedPower = 50.0;                  // W, Hammond 1750Q [HM]
    static constexpr double kRatedPrimaryImpedance = 7371.0;     // Ohm CT, Hammond 1750Q [HM]
    static constexpr double kRatedDistortionFrequency = 70.0;    // Hz [HM]
    static constexpr double kRatedCoreDistortion = 0.01;         // "< 1 %" [HM]
    [[nodiscard]] static double coreKneeFluxLinkage() noexcept {
        return OutputTransformerFluxCore::kneeFromRating(kRatedPower, kRatedDistortionFrequency,
                                                         kRatedPrimaryImpedance, kPrimaryInductance,
                                                         kRatedCoreDistortion);
    }

    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    // Diagnostics / sub-component access
    [[nodiscard]] const PhaseInverterBritKT66& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] PhaseInverterBritKT66& getPhaseInverter() noexcept { return phaseInverter_; }
    [[nodiscard]] const PowerSupplySag& getSag() const noexcept { return sag_; }
    [[nodiscard]] const OutputTransformerFluxCore& getTransformer() const noexcept { return transformer_; }
    [[nodiscard]] const NFBNetwork& getNFB() const noexcept { return nfb_; }
    [[nodiscard]] inline float getPhaseInverterSupplyVoltage() const noexcept {
        return phaseInverter_.getCurrentSupplyVoltage();
    }

    struct KT66Output {
        float iPlate;
        float iCathode;
    };

    /**
     * @brief Physical KT66 Kinkless Beam Tetrode Anode & Cathode Current equation.
     * 
     * Child-Langmuir 3/2-power space charge: Ik = G * (Vg + Vs/mu_g)^(3/2) calculated
     * via E1 * sqrt(E1) with smooth Boltzmann thermal cutoff.
     * Beam-confinement-plates knee saturation solved along Drake 784-103 load line:
     *   f_knee(Va) = Va / sqrt(Va^2 + Vknee^2) with Vknee ~ 60V.
     * Ia = Ik * f_knee(Va_eff) * (1 - screen_partition).
     * 
     * Grid voltage is used directly from solved dynamic coupling stage without duplicate clipping.
     */
    [[nodiscard]] static inline KT66Output computeKT66Current(float vDrive, float vSupply) noexcept {
        constexpr float V_bias = -38.0f;          // JTM45 fixed bias voltage
        constexpr float mu_g = 8.0f;              // Genalex KT66 screen grid amplification factor
        constexpr float V_knee = 60.0f;           // 60V knee voltage (beam-forming plates)
        constexpr float R_L_prime = 2000.0f;      // 8.0k primary / 4 for push-pull class AB
        constexpr float screen_partition = 0.08f; // 8% screen grid current

        // 1. Control grid voltage directly from solved dynamic coupling stage (Vgk = vDrive + V_bias)
        const float vgk = vDrive + V_bias;

        // 2. Effective space charge acceleration potential: Veff = Vg + Vs / mu_g
        const float vEff = vgk + (vSupply / mu_g);

        // 3. Boltzmann thermal emission tail near cutoff for smooth C1 transition
        constexpr float Vt = 1.8f;
        float E1 = 0.0f;
        if (vEff > 3.0f * Vt) {
            E1 = vEff;
        } else if (vEff < -3.0f * Vt) {
            E1 = Vt * std::exp(vEff / Vt);
        } else {
            E1 = Vt * std::log1p(std::exp(vEff / Vt));
        }

        // 4. Child-Langmuir 3/2 space-charge law: Ik = G * E1 * sqrt(E1)
        constexpr float G = 0.00080f;
        const float iCathode = G * E1 * std::sqrt(E1);

        // 5. Dynamic plate voltage along load line & Kinkless Tetrode Knee Saturation
        // Va + Ia(Va) * R_L_prime = vSupply
        const float iSat = iCathode * (1.0f - screen_partition);
        float va = std::max(20.0f, vSupply - iSat * R_L_prime);
        if (va < 150.0f) {
            // Newton-Raphson refinement for high-drive knee region
            for (int it = 0; it < 2; ++it) {
                const float denom = std::sqrt(va * va + V_knee * V_knee);
                const float fK = va / denom;
                const float ia = iSat * fK;
                const float F = va + ia * R_L_prime - vSupply;
                const float dF = 1.0f + iSat * R_L_prime * (V_knee * V_knee) / (denom * denom * denom);
                va = std::max(5.0f, va - F / dF);
            }
        }
        const float fKnee = va / std::sqrt(va * va + V_knee * V_knee);

        // 6. Plate current and total cathode current with soft high-current saturation
        const float iPlate = 0.002f + (iSat * fKnee) / (1.0f + 0.12f * (iCathode / 0.250f));
        const float iTotalCathode = 0.002f + iCathode / (1.0f + 0.12f * (iCathode / 0.250f));

        return { iPlate, iTotalCathode };
    }

    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float presence_ = 0.5f;
    float sagAmount_ = 1.0f;
    float prevSecOut_ = 0.0f;

    PhaseInverterBritKT66 phaseInverter_;
    PowerSupplySag sag_{400.0f, 0.15f, 0.015f, 0.100f};
    OutputTransformerFluxCore transformer_{kPrimaryImpedance, 8.0f, kPrimaryInductance, coreKneeFluxLinkage()};
    NFBNetwork nfb_{0.075f, 0.25f};
};

} // namespace dsp::circuits::poweramps
