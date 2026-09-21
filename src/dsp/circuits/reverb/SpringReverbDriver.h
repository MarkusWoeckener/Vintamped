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
        updateDwellFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        // 12AT7 twin-triode stage:
        // Transformer primary: DC copper resistance Rdc ~ 1.5k, reflected AC impedance Rac = 22.8k.
        // We configure driverStage_ with Rac = 22.8k, Rk = 1100, Ck = 44uF, Rg = 1M, Vb = 410V, Cout = 100nF, RL = 22.8k.
        driverStage_.prepare(sampleRate_);
        updateTransformerFilter();
        updateDwellFilter();
        reset();
    }

    void reset() noexcept {
        driverStage_.reset();
        lp_s1_ = 0.0;
        lp_s2_ = 0.0;
        hp_s1_ = 0.0f;
        coreFlux_ = 0.0f;
    }

    /**
     * @brief Set Reverb Dwell drive [0.0 .. 1.0] (Nominal sweet-spot: 0.50).
     */
    inline void setDwell(float dwell) noexcept {
        dwell_ = std::clamp(dwell, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getDwell() const noexcept { return dwell_; }
    [[nodiscard]] inline const wdf::TriodeStage& getDriverStage() const noexcept { return driverStage_; }

    /**
     * @brief Process a single input voltage sample from preamp.
     * @param vIn Input voltage in Volts (typically 5V - 25V peak from preamp).
     * @return Secondary coil drive voltage in Volts (scaled to 8-Ohm tank input).
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Dwell 500pF / 1M Input Highpass (fc ~ 318 Hz) + Dwell Potentiometer Attenuation:
        // Fixed 500pF into 1M pot track, wiper scales grid drive proportionally without altering cutoff
        const float vHp = hp_b0_ * vIn + hp_s1_;
        hp_s1_ = hp_b1_ * vIn - hp_a1_ * vHp;
        const float gridDrive = vHp * (dwell_ * 0.15f);

        // 2. 12AT7 Twin-Triode Driver Stage (Non-linear WDF Triode Stage)
        const float vPlateAc = driverStage_.processSample(gridDrive);

        // 3. Fender 125A20B Step-down Transformer (turns ratio N = sqrt(22800 / 8) ~ 53.39)
        constexpr float kTurnsRatio = 53.385f;
        const float vSecRaw = vPlateAc / kTurnsRatio;

        // 4. Low-frequency core saturation (< 150 Hz):
        // Leaky integrator for core magnetizing flux with sampling-rate invariant time constant
        coreFlux_ = coreFlux_ * kFluxLeak_ + vSecRaw * (1.0f - kFluxLeak_);
        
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

    /**
     * @brief Process driver from coupled AB763 Send port (voltage across 1M post-500pF cap).
     * @param vSend Send port voltage in Volts (already incorporates authentic 500pF/1M network).
     * @return Secondary coil drive voltage in Volts.
     */
    [[nodiscard]] inline float processDriverSample(float vSend) noexcept {
        // Authentic AB763: Send port voltage directly drives 12AT7 grids (Vgrid / Vsend = 1.0, Rg = 0)
        const float vPlateAc = driverStage_.processSample(vSend);

        // Fender 125A20B Step-down Transformer
        constexpr float kTurnsRatio = 53.385f;
        const float vSecRaw = vPlateAc / kTurnsRatio;

        // Core saturation
        coreFlux_ = coreFlux_ * kFluxLeak_ + vSecRaw * (1.0f - kFluxLeak_);
        constexpr float kSatLevel = 1.25f;
        const float vCombined = vSecRaw - 0.35f * coreFlux_;
        const float vSaturated = std::tanh(vCombined / kSatLevel) * kSatLevel;

        // Butterworth 6.5 kHz lowpass
        const double x = static_cast<double>(vSaturated);
        const double y = lp_b0_ * x + lp_s1_;
        lp_s1_ = lp_b1_ * x - lp_a1_ * y + lp_s2_;
        lp_s2_ = lp_b2_ * x - lp_a2_ * y;

        return static_cast<float>(y);
    }

private:
    void updateDwellFilter() noexcept {
        // Physical Fender AB763 input network:
        // Fixed 500pF coupling capacitor into 1M Dwell potentiometer track (fc ~ 318.3 Hz).
        // The Dwell pot wiper acts as a linear voltage divider without shifting cutoff frequency.
        constexpr double R = 1000000.0;
        constexpr double C = 500.0e-12;
        constexpr double tau = R * C;
        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tau;
        const double invA0 = (std::abs(a0) > 1.0e-12) ? (1.0 / a0) : 1.0;

        hp_b0_ = static_cast<float>((K * tau) * invA0);
        hp_b1_ = static_cast<float>((-K * tau) * invA0);
        hp_a1_ = static_cast<float>((1.0 - K * tau) * invA0);
    }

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

        // Sampling-rate invariant leaky integrator factor for ~150 Hz magnetizing cutoff
        kFluxLeak_ = static_cast<float>(std::exp(-2.0 * std::numbers::pi * 150.0 / sampleRate_));
    }

    double sampleRate_ = 48000.0;
    float dwell_ = 0.50f;

    // 12AT7 Twin-Triode Stage:
    // Ra (dynamic AC load) = 22.8k, Rk = 1100 Ohm, Ck = 44uF, Rg = 0.0f (direct grid drive, 1M grid leak is in AB763CoupledSystem),
    // Vb = 410V, Cout = 100nF, RL = 22.8k,
    // Rdc (transformer primary DC copper resistance) = 1500 Ohm (Vp0 ~ 402V, Ia0 ~ 5.36mA).
    wdf::TriodeStage driverStage_{22800.0f, 1100.0f, 44.0e-6f, 0.0f, 410.0f, 100.0e-9f, 22800.0f,
                                  wdf::make12AT7ParallelParams(), 1500.0f};

    float coreFlux_ = 0.0f;
    float kFluxLeak_ = 0.9806f;

    // Dwell 500pF / 1M input highpass filter state & coefficients
    float hp_b0_ = 1.0f, hp_b1_ = -1.0f, hp_a1_ = 0.0f, hp_s1_ = 0.0f;

    // 2nd-order lowpass filter state & coefficients
    double lp_b0_ = 1.0, lp_b1_ = 0.0, lp_b2_ = 0.0;
    double lp_a1_ = 0.0, lp_a2_ = 0.0;
    double lp_s1_ = 0.0, lp_s2_ = 0.0;
};

} // namespace dsp::circuits::reverb
