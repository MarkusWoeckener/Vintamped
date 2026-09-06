#pragma once

#include "dsp/wdf/WDFNode.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Dallas Rangemaster Treble Booster.
 * 
 * Physical topology:
 *  - Classic Germanium OC44 transistor stage (Common Emitter).
 *  - Small 5 nF input coupling capacitor with ~2.4k input impedance creating a steep
 *    high-pass filter with cutoff at ~1.35 kHz (> 20 dB bass cut at 100 Hz vs 3 kHz).
 *  - High-gain mid/treble boost (up to +24 dB at 3 kHz).
 *  - Soft Germanium transistor saturation at high signal levels.
 *  - Single 'Boost' potentiometer control (0..1).
 * 
 * Zero-Heap in audio path, unconditionally stable Direct Form II Transposed filters, noexcept, inline.
 */
class TrebleBooster {
public:
    TrebleBooster() noexcept {
        updateParameters();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateParameters();
        reset();
    }

    void reset() noexcept {
        hp_s1_ = 0.0f;
        lp_s1_ = 0.0f;
    }

    /**
     * @brief Set Boost parameter [0.0 .. 1.0].
     */
    inline void setBoost(float boost) noexcept {
        boost_ = std::clamp(boost, 0.0f, 1.0f);
        updateParameters();
    }

    /**
     * @brief Set Level parameter [0.0 .. 1.0].
     */
    inline void setLevel(float level) noexcept {
        level_ = std::clamp(level, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getBoost() const noexcept { return boost_; }
    [[nodiscard]] inline float getLevel() const noexcept { return level_; }

    /**
     * @brief Output impedance seen looking into the 10k level potentiometer wiper (Ohms).
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        const float r = std::clamp(level_ * (0.40f + 0.60f * level_), 0.0f, 1.0f);
        return 10000.0f * r * (1.0f - r);
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Steep 5 nF Input High-Pass filter (fc ~ 1.35 kHz) with mid-treble gain
        const float vHp = hp_b0_ * vIn + hp_s1_;
        hp_s1_ = hp_b1_ * vIn - hp_a1_ * vHp;

        // 2. Germanium OC44 Transistor Stage Soft Saturation
        // Common emitter stage has natural inversion and soft clipping above ~1.5V peak
        float vSat = 0.0f;
        if (vHp >= 0.0f) {
            vSat = 1.6f * std::tanh(vHp * (1.0f / 1.6f));
        } else {
            vSat = 1.1f * std::tanh(vHp * (1.0f / 1.1f));
        }

        // 3. Output lowpass / collector roll-off (~16 kHz)
        const float vOut = lp_b0_ * vSat + lp_s1_;
        lp_s1_ = lp_b1_ * vSat - lp_a1_ * vOut;

        // 4. Output Level potentiometer (authentic 9V OC44 collector swing ~1.60V peak)
        const float levelScale = level_ * (0.40f + 0.60f * level_);
        return vOut * levelScale;
    }

private:
    void updateParameters() noexcept {
        // Boost potentiometer sets stage gain from 1.0 (0 dB) to ~16.0 (+24 dB at 3 kHz)
        const double b = static_cast<double>(boost_);
        const double gainLinear = 1.0 + 15.0 * b;

        // High-pass filter formed by Cin = 5nF and Rin = 2.4k -> fc = 1 / (2*pi*2400*5e-9) = 1326 Hz
        {
            const double fc = 1326.0;
            const double omega = 2.0 * std::numbers::pi * fc;
            const double K = 2.0 * sampleRate_;
            const double a0 = K + omega;
            const double invA0 = 1.0 / a0;

            // H(s) = Gain * s / (s + omega)
            hp_b0_ = static_cast<float>((gainLinear * K) * invA0);
            hp_b1_ = static_cast<float>((-gainLinear * K) * invA0);
            hp_a1_ = static_cast<float>((omega - K) * invA0);
        }

        // Post-stage collector roll-off lowpass (fc = 16 kHz)
        {
            const double fc = std::min(16000.0, sampleRate_ * 0.45);
            const double omega = 2.0 * std::numbers::pi * fc;
            const double K = 2.0 * sampleRate_;
            const double a0 = K + omega;
            const double invA0 = 1.0 / a0;

            lp_b0_ = static_cast<float>(omega * invA0);
            lp_b1_ = static_cast<float>(omega * invA0);
            lp_a1_ = static_cast<float>((omega - K) * invA0);
        }
    }

    double sampleRate_ = 48000.0;
    float boost_ = 0.8f;
    float level_ = 0.7f;

    // Highpass coefficients & state
    float hp_b0_ = 1.0f;
    float hp_b1_ = -1.0f;
    float hp_a1_ = 0.0f;
    float hp_s1_ = 0.0f;

    // Lowpass coefficients & state
    float lp_b0_ = 1.0f;
    float lp_b1_ = 0.0f;
    float lp_a1_ = 0.0f;
    float lp_s1_ = 0.0f;
};

} // namespace dsp::circuits::pedals
