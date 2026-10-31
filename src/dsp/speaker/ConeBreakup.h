#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::speaker {

/**
 * @brief Modal resonator parameter definition for paper cone partial vibration.
 */
struct ConeModeConfig {
    float frequency; // Mode resonance frequency [Hz]
    float q;         // Quality factor Q [4..12]
    float gain;      // Modal contribution weight
};

/**
 * @brief Modal synthesis / resonance filter bank simulating guitar loudspeaker paper cone breakup.
 * 
 * Simulates high-frequency modal flexing and edge breakup (1.2 kHz - 5.0 kHz) of vintage guitar cones
 * (e.g. Celestion Vintage 30 / Greenback) under heavy electromagnetic drive.
 * 
 * Features:
 *   - 5 parallel resonant modes with customizable Q (4-12)
 *   - Non-linear soft-saturation per mode (paper compression & bite)
 *   - Direct Form II Transposed Biquad resonators (Zero-Heap, noexcept, inline)
 */
class ConeBreakup {
public:
    static constexpr size_t kNumModes = 5;

    explicit ConeBreakup(float drive = 2.0f, float amount = 0.5f) noexcept
        : drive_(drive), amount_(amount) {
        // Classic 12-inch guitar speaker breakup modes
        modes_[0] = { 1350.0f, 5.5f, 0.35f }; // Mode 1: First radial cone flex
        modes_[1] = { 2200.0f, 7.0f, 0.45f }; // Mode 2: Primary upper-mid cone presence
        modes_[2] = { 3100.0f, 8.5f, 0.40f }; // Mode 3: Paper bite & edge breakup
        modes_[3] = { 4200.0f, 6.0f, 0.30f }; // Mode 4: High-frequency cone breakup
        modes_[4] = { 4800.0f, 4.5f, 0.20f }; // Mode 5: Dust cap & apex transition

        updateCoefficients();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateCoefficients();
        reset();
    }

    void reset() noexcept {
        for (auto& state : states_) {
            state.s1 = 0.0f;
            state.s2 = 0.0f;
        }
    }

    /**
     * @brief Set non-linear overdrive intensity of the cone breakup modes.
     */
    inline void setDrive(float drive) noexcept {
        drive_ = std::max(0.1f, drive);
    }

    /**
     * @brief Set wet breakup modal mix amount [0.0 to 1.0].
     */
    inline void setAmount(float amount) noexcept {
        amount_ = std::clamp(amount, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getDrive() const noexcept { return drive_; }
    [[nodiscard]] inline float getAmount() const noexcept { return amount_; }

    /**
     * @brief Set custom mode parameters.
     */
    void setMode(size_t index, const ConeModeConfig& config) noexcept {
        if (index < kNumModes) {
            modes_[index] = config;
            updateModeCoefficients(index);
        }
    }

    /**
     * @brief Process a single audio sample (Zero-Heap, noexcept, inline).
     */
    [[nodiscard]] inline float processSample(float in) noexcept {
        if (amount_ == 0.f) return in; // response-only cabinets have no added modal distortion
        float modalSum = 0.0f;

        for (size_t i = 0; i < kNumModes; ++i) {
            const auto& coeff = coeffs_[i];
            auto& state = states_[i];

            // Direct Form II Transposed Bandpass Filter
            const float modeOut = coeff.b0 * in + state.s1;
            state.s1 = -coeff.a1 * modeOut + state.s2;
            state.s2 = coeff.b2 * in - coeff.a2 * modeOut;

            // Non-linear modal saturation (paper flexing compression / bite)
            const float driven = modeOut * drive_;
            const float saturated = std::tanh(driven);

            modalSum += saturated * modes_[i].gain;
        }

        // Blend dry signal with non-linear paper breakup modes
        const float dryGain = 1.0f - 0.5f * amount_;
        const float wetGain = amount_;

        return dryGain * in + wetGain * modalSum;
    }

private:
    struct BiquadCoeffs {
        float b0 = 0.0f;
        float b2 = 0.0f;
        float a1 = 0.0f;
        float a2 = 0.0f;
    };

    struct FilterState {
        float s1 = 0.0f;
        float s2 = 0.0f;
    };

    void updateModeCoefficients(size_t i) noexcept {
        const double nyquist = sampleRate_ * 0.5;
        const double freq = std::clamp(static_cast<double>(modes_[i].frequency), 20.0, nyquist - 100.0);
        const double q = std::max(0.1, static_cast<double>(modes_[i].q));

        const double w0 = 2.0 * std::numbers::pi * freq / sampleRate_;
        const double cosW0 = std::cos(w0);
        const double sinW0 = std::sin(w0);
        const double alpha = sinW0 / (2.0 * q);

        const double a0 = 1.0 + alpha;
        const double invA0 = (std::abs(a0) > 1.0e-15) ? (1.0 / a0) : 1.0;

        coeffs_[i].b0 = static_cast<float>(alpha * invA0);
        coeffs_[i].b2 = static_cast<float>(-alpha * invA0);
        coeffs_[i].a1 = static_cast<float>(-2.0 * cosW0 * invA0);
        coeffs_[i].a2 = static_cast<float>((1.0 - alpha) * invA0);
    }

    void updateCoefficients() noexcept {
        for (size_t i = 0; i < kNumModes; ++i) {
            updateModeCoefficients(i);
        }
    }

    double sampleRate_ = 48000.0;
    float drive_ = 2.0f;
    float amount_ = 0.5f;

    std::array<ConeModeConfig, kNumModes> modes_{};
    std::array<BiquadCoeffs, kNumModes> coeffs_{};
    std::array<FilterState, kNumModes> states_{};
};

} // namespace dsp::speaker
