#pragma once

#include "PowerampBase.h"
#include "wdf/Triode12AX7.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Authentic Marshall JTM45 / Model 1962 Long-Tailed Pair (LTP) Phase Inverter.
 * 
 * Schematic Reference:
 *  - Marshall Amplification Ltd., JTM45 / Model 1962 "Tremolo 50W" (1962/1965, Sheet 1, Issue 1).
 *  - Fender Tweed Bassman 5F6-A (1958/1960, Sheet 1).
 *  - Architecture & Real-Time Boundaries: docs/adr/0007-jtm45-phase-inverter-and-kt66-coupling.md.
 * 
 * Physical Circuit Topology & Component Mapping:
 *  - Tube: 12AX7 / ECC83 dual triode (V3A inverting/input, V3B non-inverting/feedback).
 *  - Anode Resistors: Ra1 = 82 kOhm (Pin 1), Ra2 = 100 kOhm (Pin 6).
 *    (82k vs 100k plate asymmetry compensates for cathode-drive loss in V3B, ensuring balanced push-pull drive).
 *  - Common Cathode Resistor: Rk = 470 Ohm (Pins 3 & 8 to tail tap node T).
 *  - Long Tail Resistor: Rtail = 10 kOhm (Tail tap node T to NFB injection node F).
 *  - NFB / Presence Node F: Rfb = 27 kOhm from OT secondary into Rpres = 5 kOhm || Cpres = 0.1 uF.
 *  - Grid Reference: 2x 1 MOhm grid leak resistors return to tail tap node T.
 *  - Inverting Grid AC Coupling: Cg2 = 0.1 uF capacitor connects V3B grid (pin 7) directly to NFB node F!
 *    With Rg2 = 1 MOhm, time constant tau = 100 ms (fc = 1.5915 Hz). Blocks DC, dynamic AC feedback.
 *  - Output AC Coupling to KT66 Grids: Cc1 = Cc2 = 0.1 uF into Rg1 = Rg2 = 220 kOhm KT66 grid leaks.
 *    High-pass cutoff: fc = 1 / (2 * pi * 220k * 0.1uF) = 7.2343 Hz.
 *  - B+ Supply: Vb ~ 390V - 400V (tracks power supply sag dynamically).
 * 
 * Model Boundaries & Preserved Real-Time Approximations (ADR 0007):
 *  - KT66 positive grid current conduction is compressed at the KT66 grid stage.
 *    Forward loading of KT66 220k grid leak resistors is integrated into PI effective plate loads (Ra1_eff, Ra2_eff).
 *    Back-reaction of KT66 grid current onto PI coupling caps is a documented real-time DSP boundary.
 *  - Dynamic Miller capacitances (~41 pF) back to tone stack are treated as high impedance (standard real-time boundary).
 *  - Non-linear triode equations solved analytically via 12AX7 Koren LUT with grid current conduction.
 *  - Zero heap allocations, deterministic real-time execution.
 */
class PhaseInverterJTM45 {
public:
    PhaseInverterJTM45() noexcept {
        computeOperatingPoint(390.0f);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);

        // Authentic 0.1 uF into 220k KT66 grid leak high-pass filter
        // fc = 1 / (2 * pi * 220k * 0.1uF) = 7.2343 Hz
        constexpr double fc = 1.0 / (2.0 * std::numbers::pi * 220000.0 * 100.0e-9);
        const double omega = 2.0 * std::numbers::pi * fc / sampleRate_;
        hpCoeff_ = static_cast<float>(1.0 / (1.0 + omega));

        // Cg2 (0.1 uF) AC coupling from NFB node F to V3B grid (pin 7), referenced via Rg2 (1 MOhm) to tail node T
        // tau = 1 MOhm * 0.1 uF = 0.1 s -> fc = 1.5915 Hz
        alphaCg2_ = std::exp(-10.0f / static_cast<float>(sampleRate_));

        reset();
    }

    void reset() noexcept {
        vk_ = vk0_;
        vp1_ = vp10_;
        vp2_ = vp20_;
        vCg2_ = vt0_;
        hpPrevIn1_ = 0.0f;
        hpPrevOut1_ = 0.0f;
        hpPrevIn2_ = 0.0f;
        hpPrevOut2_ = 0.0f;
    }

    struct DrivePair {
        float drivePos; // Non-inverting drive signal (V3B plate) to KT66 grid 1 (Volts AC)
        float driveNeg; // Inverting drive signal (V3A plate) to KT66 grid 2 (Volts AC)
    };

    /**
     * @brief Compute quiescent operating point for JTM45 LTP Phase Inverter.
     */
    void computeOperatingPoint(float Vb) noexcept {
        vb_ = Vb;
        float vk = 27.0f;
        float vp1 = Vb - 110.0f;
        float vp2 = Vb - 120.0f;

        constexpr float Rtail_total = 10470.0f; // 470R + 10k
        constexpr float Rk = 470.0f;
        constexpr float Ra1 = 82000.0f;
        constexpr float Ra2 = 100000.0f;

        for (int iter = 0; iter < 20; ++iter) {
            const float itot = vk / Rtail_total;
            const float vgk = -Rk * itot;

            float ia1 = 0.0f, gm1 = 0.0f, gp1 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk, vp1 - vk, ia1, gm1, gp1);

            float ia2 = 0.0f, gm2 = 0.0f, gp2 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk, vp2 - vk, ia2, gm2, gp2);

            const float F1 = vk - Rtail_total * (ia1 + ia2);
            const float F2 = vp1 - (Vb - Ra1 * ia1);
            const float F3 = vp2 - (Vb - Ra2 * ia2);

            constexpr float d_vgk_dvk = -Rk / Rtail_total;
            const float dia1_dvk = gm1 * d_vgk_dvk - gp1;
            const float dia2_dvk = gm2 * d_vgk_dvk - gp2;

            const float J11 = 1.0f - Rtail_total * (dia1_dvk + dia2_dvk);
            const float J12 = -Rtail_total * gp1;
            const float J13 = -Rtail_total * gp2;

            const float J21 = Ra1 * dia1_dvk;
            const float J22 = 1.0f + Ra1 * gp1;

            const float J31 = Ra2 * dia2_dvk;
            const float J33 = 1.0f + Ra2 * gp2;

            const float invJ22 = 1.0f / J22;
            const float invJ33 = 1.0f / J33;

            const float denom = J11 - (J12 * J21) * invJ22 - (J13 * J31) * invJ33;
            const float invDenom = (std::abs(denom) > 1.0e-9f) ? (1.0f / denom) : 1.0f;

            const float rhs = -F1 + (J12 * invJ22) * F2 + (J13 * invJ33) * F3;
            const float dvk = rhs * invDenom;
            const float dvp1 = (-F2 - J21 * dvk) * invJ22;
            const float dvp2 = (-F3 - J31 * dvk) * invJ33;

            vk += std::clamp(dvk, -10.0f, 10.0f);
            vp1 += std::clamp(dvp1, -25.0f, 25.0f);
            vp2 += std::clamp(dvp2, -25.0f, 25.0f);

            if (std::abs(dvk) < 1.0e-5f && std::abs(dvp1) < 1.0e-5f && std::abs(dvp2) < 1.0e-5f) {
                break;
            }
        }

        vk0_ = vk;
        vp10_ = vp1;
        vp20_ = vp2;
        const float itot = vk / Rtail_total;
        vt0_ = 10000.0f * itot;
        vgk0_ = -Rk * itot;

        float dummy_gm = 0.0f, dummy_gp = 0.0f;
        lut_.lookupIaAndDerivatives(vgk0_, vp10_ - vk0_, ia10_, dummy_gm, dummy_gp);
        lut_.lookupIaAndDerivatives(vgk0_, vp20_ - vk0_, ia20_, dummy_gm, dummy_gp);

        vk_ = vk0_;
        vp1_ = vp10_;
        vp2_ = vp20_;
    }

    /**
     * @brief Process single audio sample through JTM45 LTP Phase Inverter.
     * @param vIn Input AC signal from preamp / master volume (Volts).
     * @param vNfb Instantaneous Negative Feedback voltage at tail bottom node (Volts).
     * @param vSupply Instantaneous B+ rail voltage (Volts).
     * @return Balanced anti-phase drive pair for KT66 push-pull grids.
     */
    [[nodiscard]] inline DrivePair processSample(float vIn, float vNfb, float vSupply = 390.0f) noexcept {
        constexpr float Rtail_total = 10470.0f; // 470R + 10k
        constexpr float Ra1_eff = 59735.1f;    // 82k || 220k
        constexpr float Ra2_eff = 68750.0f;    // 100k || 220k
        constexpr float Rg0 = 1000.0f;

        float vk = vk_;
        float vp1 = vp1_;
        float vp2 = vp2_;

        // Dynamic B+ sag tracking
        const float deltaVb = vSupply - vb_;
        const float vp1_target = vp10_ + deltaVb;
        const float vp2_target = vp20_ + deltaVb;

        // Grid potentials:
        // V3A grid is AC-driven relative to DC tail tap: Vg1 = vt0 + vIn
        // V3B grid is AC-coupled via Cg2 (0.1 uF) to NFB node F (top of presence): Vg2 = vCg2 + vNfb
        const float vg1 = vt0_ + vIn;
        const float vg2 = vCg2_ + vNfb;

        for (int iter = 0; iter < 4; ++iter) {
            const float vgk1 = vg1 - vk;
            const float vgk2 = vg2 - vk;
            const float vpk1 = vp1 - vk;
            const float vpk2 = vp2 - vk;

            float ia1 = 0.0f, gm1 = 0.0f, gp1 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk1, vpk1, ia1, gm1, gp1);
            const float ig1 = wdf::Triode2DLUT::computeGridCurrent(vgk1, Rg0);
            const float gg1 = wdf::Triode2DLUT::computeGridConductance(vgk1, Rg0);

            float ia2 = 0.0f, gm2 = 0.0f, gp2 = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2, vpk2, ia2, gm2, gp2);
            const float ig2 = wdf::Triode2DLUT::computeGridCurrent(vgk2, Rg0);
            const float gg2 = wdf::Triode2DLUT::computeGridConductance(vgk2, Rg0);

            const float ik1 = ia1 + ig1;
            const float ik2 = ia2 + ig2;

            const float F1 = (vk - vNfb) - Rtail_total * (ik1 + ik2);
            const float F2 = vp1 - (vp1_target - Ra1_eff * (ia1 - ia10_));
            const float F3 = vp2 - (vp2_target - Ra2_eff * (ia2 - ia20_));

            const float J11 = 1.0f + Rtail_total * (gm1 + gp1 + gg1 + gm2 + gp2 + gg2);
            const float J12 = -Rtail_total * gp1;
            const float J13 = -Rtail_total * gp2;

            const float J21 = -Ra1_eff * (gm1 + gp1);
            const float J22 = 1.0f + Ra1_eff * gp1;

            const float J31 = -Ra2_eff * (gm2 + gp2);
            const float J33 = 1.0f + Ra2_eff * gp2;

            const float invJ22 = 1.0f / J22;
            const float invJ33 = 1.0f / J33;

            const float denom = J11 - (J12 * J21) * invJ22 - (J13 * J31) * invJ33;
            const float invDenom = (std::abs(denom) > 1.0e-9f) ? (1.0f / denom) : 1.0f;

            const float rhs = -F1 + (J12 * invJ22) * F2 + (J13 * invJ33) * F3;
            const float dvk = rhs * invDenom;
            const float dvp1 = (-F2 - J21 * dvk) * invJ22;
            const float dvp2 = (-F3 - J31 * dvk) * invJ33;

            vk += std::clamp(dvk, -15.0f, 15.0f);
            vp1 += std::clamp(dvp1, -30.0f, 30.0f);
            vp2 += std::clamp(dvp2, -30.0f, 30.0f);

            if (std::abs(dvk) < 1.0e-4f && std::abs(dvp1) < 1.0e-4f && std::abs(dvp2) < 1.0e-4f) {
                break;
            }
        }

        vk_ = vk;
        vp1_ = vp1;
        vp2_ = vp2;

        // Dynamic Cg2 state update (tau = 1M * 0.1uF = 0.1s)
        const float itot = (vk - vNfb) / Rtail_total;
        const float vt = vk - 470.0f * itot;
        vCg2_ = alphaCg2_ * vCg2_ + (1.0f - alphaCg2_) * (vt - vNfb);

        // AC voltages at plates relative to DC operating point:
        // V3B (Plate 2) is non-inverting (in phase with input) -> drivePos
        // V3A (Plate 1) is inverting (anti-phase with input)   -> driveNeg
        const float acP2 = vp2 - vp2_target;
        const float acP1 = vp1 - vp1_target;

        // AC coupling high-pass (0.1 uF into 220k, fc = 7.234 Hz)
        const float drivePos = hpCoeff_ * (hpPrevOut1_ + acP2 - hpPrevIn1_);
        hpPrevIn1_ = acP2;
        hpPrevOut1_ = drivePos;

        const float driveNeg = hpCoeff_ * (hpPrevOut2_ + acP1 - hpPrevIn2_);
        hpPrevIn2_ = acP1;
        hpPrevOut2_ = driveNeg;

        return { drivePos, driveNeg };
    }

    // Diagnostics / Accessors
    [[nodiscard]] inline float getVkDC() const noexcept { return vk0_; }
    [[nodiscard]] inline float getVtDC() const noexcept { return vt0_; }
    [[nodiscard]] inline float getVp1DC() const noexcept { return vp10_; }
    [[nodiscard]] inline float getVp2DC() const noexcept { return vp20_; }
    [[nodiscard]] inline float getIa1DC() const noexcept { return ia10_; }
    [[nodiscard]] inline float getIa2DC() const noexcept { return ia20_; }
    [[nodiscard]] inline float getVk() const noexcept { return vk_; }
    [[nodiscard]] inline float getVp1() const noexcept { return vp1_; }
    [[nodiscard]] inline float getVp2() const noexcept { return vp2_; }
    [[nodiscard]] inline float getHpCutoff() const noexcept {
        if (sampleRate_ <= 0.0 || hpCoeff_ >= 1.0f || hpCoeff_ <= 0.0f) return 0.0f;
        return static_cast<float>((1.0f - hpCoeff_) * sampleRate_ / (2.0 * std::numbers::pi * hpCoeff_));
    }
    void setHpCoeffForTest(float coeff) noexcept { hpCoeff_ = coeff; }

private:
    wdf::Triode2DLUT lut_{wdf::TriodeKorenParameters{}};

    double sampleRate_ = 48000.0;
    float vb_ = 390.0f;
    float vk0_ = 31.55f;
    float vt0_ = 30.14f;
    float vgk0_ = -1.41f;
    float vp10_ = 258.1f;
    float vp20_ = 249.5f;
    float ia10_ = 0.00161f;
    float ia20_ = 0.00141f;

    float vk_ = 31.55f;
    float vp1_ = 258.1f;
    float vp2_ = 249.5f;
    float vCg2_ = 30.14f;
    float alphaCg2_ = 0.99979f;

    float hpCoeff_ = 0.999f;
    float hpPrevIn1_ = 0.0f;
    float hpPrevOut1_ = 0.0f;
    float hpPrevIn2_ = 0.0f;
    float hpPrevOut2_ = 0.0f;
};

} // namespace dsp::circuits::poweramps
