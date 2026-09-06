#pragma once

#include "dsp/wdf/WDFNode.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Dallas-Arbiter Fuzz Face.
 * 
 * Physical topology:
 *  - Classic 2-transistor (Q1/Q2) shunt-feedback amplifier with Germanium/Silicon saturation.
 *  - Input coupling cap Cin = 2.2uF, feedback resistor Rf = 100k from Q2 emitter to Q1 base.
 *  - Fuzz control controls AC bypass of Q2 emitter resistor (1k pot + 20uF cap),
 *    varying open-loop gain from +20 dB (clean/crunch) up to +55 dB (heavy fuzz sustain).
 *  - Dynamic emitter bias tracking (time-domain duty cycle / bias modulation).
 *  - Output Volume control (500k pot).
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline.
 */
class FuzzFace {
public:
    FuzzFace() noexcept {
        updateParameters();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateParameters();
        reset();
    }

    void reset() noexcept {
        dcBlock_s1_ = 0.0f;
        biasState_ = 0.0f;
        lp_s1_ = 0.0f;
    }

    /**
     * @brief Set Fuzz parameter [0.0 .. 1.0].
     */
    inline void setFuzz(float fuzz) noexcept {
        fuzz_ = std::clamp(fuzz, 0.0f, 1.0f);
        updateParameters();
    }

    /**
     * @brief Set Volume parameter [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getFuzz() const noexcept { return fuzz_; }
    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }

    /**
     * @brief Output impedance seen looking into the 500k volume potentiometer wiper (Ohms).
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        const float r = std::clamp(volume_ * (0.50f + 0.85f * volume_), 0.0f, 1.0f);
        return 500000.0f * r * (1.0f - r);
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Input DC Blocking / High-Pass filter (Cin = 2.2uF, Rin = 8.2k -> fc ~ 8.8 Hz)
        const float vAc = dc_b0_ * vIn + dcBlock_s1_;
        dcBlock_s1_ = dc_b1_ * vIn - dc_a1_ * vAc;

        // 2. Transistor stage input with dynamic bias shift from emitter capacitor (20uF)
        const float driveSignal = gain_ * vAc - biasState_;

        // 3. Asymmetric Germanium BJT soft-saturation curve:
        // Positive swing clips smoothly at ~+0.9V (collector saturation)
        // Negative swing clips sharply at ~-0.45V (transistor cutoff)
        float vSat = 0.0f;
        if (driveSignal >= 0.0f) {
            vSat = 0.9f * std::tanh(driveSignal * (1.0f / 0.9f));
        } else {
            vSat = 0.45f * std::tanh(driveSignal * (1.0f / 0.45f));
        }

        // 4. Dynamic bias update: emitter capacitor charging / rectifying under heavy drive
        const float biasTarget = 0.15f * vSat;
        biasState_ += biasAlpha_ * (biasTarget - biasState_);

        // 5. High-frequency smoothing lowpass (collector stray capacitance & miller effect ~ 12 kHz)
        const float vOut = lp_b0_ * vSat + lp_s1_;
        lp_s1_ = lp_b1_ * vSat - lp_a1_ * vOut;

        // 6. Volume potentiometer (authentic 9V Germanium collector swing ~1.22V peak)
        const float volumeScale = volume_ * (0.50f + 0.85f * volume_);
        return vOut * volumeScale;
    }

private:
    void updateParameters() noexcept {
        // Gain scales exponentially with Fuzz pot from ~8x (+18 dB) to ~450x (+53 dB)
        const double fz = static_cast<double>(fuzz_);
        gain_ = static_cast<float>(8.0 + 442.0 * std::pow(fz, 2.5));

        // Bias adaptation time constant ~ 25 ms (20uF emitter cap)
        const double tauBias = 0.025;
        biasAlpha_ = static_cast<float>(1.0 - std::exp(-1.0 / (tauBias * sampleRate_)));

        // DC blocking filter: fc = 10 Hz
        {
            const double fc = 10.0;
            const double omega = 2.0 * std::numbers::pi * fc;
            const double K = 2.0 * sampleRate_;
            const double a0 = K + omega;
            const double invA0 = 1.0 / a0;

            dc_b0_ = static_cast<float>(K * invA0);
            dc_b1_ = static_cast<float>(-K * invA0);
            dc_a1_ = static_cast<float>((omega - K) * invA0);
        }

        // Post-clipping lowpass filter: fc = 12000 Hz
        {
            const double fc = std::min(12000.0, sampleRate_ * 0.45);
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
    float fuzz_ = 0.7f;
    float volume_ = 0.5f;
    float gain_ = 50.0f;
    float biasAlpha_ = 0.001f;

    // Dynamic state
    float biasState_ = 0.0f;
    float dcBlock_s1_ = 0.0f;
    float lp_s1_ = 0.0f;

    // DC Block coefficients
    float dc_b0_ = 1.0f;
    float dc_b1_ = -1.0f;
    float dc_a1_ = 0.0f;

    // Lowpass coefficients
    float lp_b0_ = 1.0f;
    float lp_b1_ = 0.0f;
    float lp_a1_ = 0.0f;
};

} // namespace dsp::circuits::pedals
