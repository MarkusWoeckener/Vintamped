#pragma once

#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::reverb {

/**
 * @brief Fender AB763 12AT7 (ECC81) Reverb Driver Stage & 125A20B Transformer Model.
 * 
 * Physical topology:
 *  - Both triode sections of 12AT7 wired in parallel:
 *      Rk = 1.1k (2.2k || 2.2k), Ck = 44uF (22uF || 22uF), Vb = 410V, Ra = 22.8k (transformer primary impedance).
 *  - Reverb Dwell potentiometer: Attenuates/boosts signal feeding the 12AT7 grid.
 *  - Fender 125A20B Step-down Transformer (22.8k : 8 Ohm, turns ratio ~53.39):
 *      - Low-frequency magnetic core saturation below 150 Hz.
 *      - High-frequency leakage inductance roll-off above 6.5 kHz (2nd-order Butterworth lowpass).
 * 
 * Hard real-time safe, zero heap allocations, noexcept, inline.
 */
class SpringReverbDriver {
public:
    SpringReverbDriver() noexcept {
        updateTransformerFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        // 12AT7 twin-triode stage: Ra = 22.8k, Rk = 1100, Ck = 44uF, Rg = 1M, Vb = 410V, Cout = 100nF, RL = 22.8k
        driverStage_.prepare(sampleRate_);
        updateTransformerFilter();
        reset();
    }

    void reset() noexcept {
        driverStage_.reset();
        lp_s1_ = 0.0;
        lp_s2_ = 0.0;
        coreFlux_ = 0.0f;
    }

    /**
     * @brief Set Reverb Dwell drive [0.0 .. 1.0] (Nominal sweet-spot: 0.50).
     */
    inline void setDwell(float dwell) noexcept {
        dwell_ = std::clamp(dwell, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getDwell() const noexcept { return dwell_; }

    /**
     * @brief Process a single input voltage sample from preamp.
     * @param vIn Input voltage in Volts (typically 5V - 25V peak from preamp).
     * @return Secondary coil drive voltage in Volts (scaled to 8-Ohm tank input).
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Dwell Potentiometer Scaling:
        // Nominal input level into 12AT7 grid is attenuated via 500pF cap & dwell pot
        const float gridDrive = vIn * (dwell_ * 0.15f);

        // 2. 12AT7 Twin-Triode Driver Stage (Non-linear WDF Triode Stage)
        const float vPlateAc = driverStage_.processSample(gridDrive);

        // 3. Fender 125A20B Step-down Transformer (turns ratio N = sqrt(22800 / 8) ~ 53.39)
        constexpr float kTurnsRatio = 53.385f;
        const float vSecRaw = vPlateAc / kTurnsRatio;

        // 4. Low-frequency core saturation (< 150 Hz):
        // Flux accumulation saturates the small laminated iron core on high-energy transients
        constexpr float kFluxLeak = 0.965f; // Leaky integrator for core magnetizing flux
        coreFlux_ = coreFlux_ * kFluxLeak + vSecRaw * (1.0f - kFluxLeak);
        
        // Soft saturation curve modeling magnetic B-H hysteresis compression modulated by core flux
        constexpr float kSatLevel = 1.25f;
        const float vCombined = vSecRaw - 0.35f * coreFlux_;
        const float vSaturated = std::tanh(vCombined / kSatLevel) * kSatLevel;

        // 5. Transformer 2nd-order Butterworth lowpass filter (fc = 6.5 kHz)
        const double x = static_cast<double>(vSaturated);
        const double y = lp_b0_ * x + lp_s1_;
        lp_s1_ = lp_b1_ * x - lp_a1_ * y + lp_s2_;
        lp_s2_ = lp_b2_ * x - lp_a2_ * y;

        return static_cast<float>(y);
    }

private:
    void updateTransformerFilter() noexcept {
        constexpr double fc = 6500.0;
        const double w0 = 2.0 * std::numbers::pi * fc / sampleRate_;
        const double cosw0 = std::cos(w0);
        const double sinw0 = std::sin(w0);
        constexpr double q = 0.7071067811865475; // Butterworth Q
        const double alpha = sinw0 / (2.0 * q);

        const double a0 = 1.0 + alpha;
        const double invA0 = 1.0 / a0;

        lp_b0_ = ((1.0 - cosw0) * 0.5) * invA0;
        lp_b1_ = (1.0 - cosw0) * invA0;
        lp_b2_ = ((1.0 - cosw0) * 0.5) * invA0;
        lp_a1_ = (-2.0 * cosw0) * invA0;
        lp_a2_ = (1.0 - alpha) * invA0;
    }

    double sampleRate_ = 48000.0;
    float dwell_ = 0.50f;

    // 12AT7 Twin-Triode Stage: Ra = 22.8k, Rk = 1100 Ohm, Ck = 44uF, Rg = 1M, Vb = 410V, Cout = 100nF, RL = 22.8k
    wdf::TriodeStage driverStage_{22800.0f, 1100.0f, 44.0e-6f, 1000000.0f, 410.0f, 100.0e-9f, 22800.0f,
                                  wdf::make12AT7ParallelParams()};

    float coreFlux_ = 0.0f;

    // 2nd-order lowpass filter state & coefficients
    double lp_b0_ = 1.0, lp_b1_ = 0.0, lp_b2_ = 0.0;
    double lp_a1_ = 0.0, lp_a2_ = 0.0;
    double lp_s1_ = 0.0, lp_s2_ = 0.0;
};

} // namespace dsp::circuits::reverb
