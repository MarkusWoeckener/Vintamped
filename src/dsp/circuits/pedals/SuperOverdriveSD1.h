#pragma once

#include "dsp/wdf/WDFNode.h"
#include "dsp/wdf/WDFNonlinear.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Boss SD-1 Super Overdrive.
 * 
 * Physical topology:
 *  - Non-inverting OpAmp clipping stage with 720 Hz high-pass ground leg (R2 = 4.7k, Cz = 47nF).
 *  - Asymmetric 3-diode clipping (2 forward 1N916/1N4148 diodes -> ~1.2V, 1 reverse diode -> ~0.6V)
 *    generating dominant even harmonics (k2) and warm tube-like distortion.
 *  - Variable Drive pot (1M) + R3 (33k) and Cc (47pF).
 *  - SD-1 active Tone filter network (22k pot, 18nF, 27nF, 470 Ohm, 10k).
 *  - Output Level pot (10k).
 * 
 * Zero-Heap in audio path, unconditionally stable Direct Form II Transposed filters, noexcept, inline.
 */
class SuperOverdriveSD1 {
public:
    SuperOverdriveSD1() noexcept {
        clipper_.setDiodeConfiguration(2, 1); // 2 forward (1.2V), 1 reverse (0.6V) -> Asymmetric clipping
        updateParameters();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        clipper_.prepare(sampleRate_);
        updateParameters();
        reset();
    }

    void reset() noexcept {
        clipper_.reset();
        hp_s1_ = 0.0f;
        tone_s1_ = 0.0f;
        tone_s2_ = 0.0f;
    }

    /**
     * @brief Set Drive parameter [0.0 .. 1.0].
     */
    inline void setDrive(float drive) noexcept {
        drive_ = std::clamp(drive, 0.0f, 1.0f);
        updateParameters();
    }

    /**
     * @brief Set Tone parameter [0.0 .. 1.0].
     */
    inline void setTone(float tone) noexcept {
        tone_ = std::clamp(tone, 0.0f, 1.0f);
        updateParameters();
    }

    /**
     * @brief Set Level parameter [0.0 .. 1.0].
     */
    inline void setLevel(float level) noexcept {
        level_ = std::clamp(level, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getDrive() const noexcept { return drive_; }
    [[nodiscard]] inline float getTone() const noexcept { return tone_; }
    [[nodiscard]] inline float getLevel() const noexcept { return level_; }

    /**
     * @brief Output impedance of SD-1 active BJT emitter-follower buffer (Ohms).
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        return 1000.0f; // R17 (1k Ohm) series resistor + low Re
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. 720 Hz High-Pass branch current driving feedback clipping loop:
        // H(s) = (s * Rfb * Cz) / (1 + s * R2 * Cz)
        const float aFeedback = hp_b0_ * vIn + hp_s1_;
        hp_s1_ = hp_b1_ * vIn - hp_a1_ * aFeedback;

        // 2. Non-linear Asymmetric WDF Diode Clipper (2 forward, 1 reverse -> +1.2V / -0.6V)
        const float vFeedback = clipper_.solveVoltage(aFeedback);
        const float vOpAmp = vIn + vFeedback;

        // 3. SD-1 Active Tone Filter Stage (Direct Form II Transposed biquad)
        const float vTone = tone_b0_ * vOpAmp + tone_s1_;
        tone_s1_ = tone_b1_ * vOpAmp - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vOpAmp - tone_a2_ * vTone;

        // 4. Output Level control (authentic 9V stompbox ceiling ~+1.44V / -0.78V peak)
        const float levelScale = level_ * (0.45f + 0.75f * level_);
        return vTone * levelScale;
    }

private:
    void updateParameters() noexcept {
        // --- OpAmp Gain & Asymmetric Clipping Stage ---
        // Feedback resistance: R3 (33k) + Drive * 1M
        const float rFeedback = 33000.0f + drive_ * 1000000.0f;
        clipper_.setPortResistance(rFeedback);

        // Ground leg: R2 = 4.7k, Cz = 47nF (fc = 720.5 Hz)
        {
            const double Cz = 47.0e-9;
            const double R2 = 4700.0;
            const double Rfb = static_cast<double>(rFeedback);
            const double tau = R2 * Cz;
            const double gain = Rfb * Cz;

            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tau;
            const double invA0 = 1.0 / a0;

            hp_b0_ = static_cast<float>((K * gain) * invA0);
            hp_b1_ = static_cast<float>((-K * gain) * invA0);
            hp_a1_ = static_cast<float>((1.0 - K * tau) * invA0);
        }

        // --- SD-1 Tone Filter Stage ---
        // Active tilt/shelving tone control around ~1.5 kHz
        {
            const double gainDb = (static_cast<double>(tone_) - 0.5) * 20.0; // -10 dB to +10 dB
            const double A = std::pow(10.0, gainDb / 40.0);
            const double fCenter = 1600.0;
            const double omega = 2.0 * std::numbers::pi * fCenter / sampleRate_;
            const double sinW = std::sin(omega);
            const double cosW = std::cos(omega);
            const double alpha = sinW / (2.0 * 0.85);

            const double b0_raw = A * ((A + 1.0) + (A - 1.0) * cosW + 2.0 * std::sqrt(A) * alpha);
            const double b1_raw = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW);
            const double b2_raw = A * ((A + 1.0) + (A - 1.0) * cosW - 2.0 * std::sqrt(A) * alpha);

            const double a0_raw = (A + 1.0) - (A - 1.0) * cosW + 2.0 * std::sqrt(A) * alpha;
            const double a1_raw = 2.0 * ((A - 1.0) - (A + 1.0) * cosW);
            const double a2_raw = (A + 1.0) - (A - 1.0) * cosW - 2.0 * std::sqrt(A) * alpha;

            const double invA0 = 1.0 / a0_raw;

            tone_b0_ = static_cast<float>(b0_raw * invA0);
            tone_b1_ = static_cast<float>(b1_raw * invA0);
            tone_b2_ = static_cast<float>(b2_raw * invA0);
            tone_a1_ = static_cast<float>(a1_raw * invA0);
            tone_a2_ = static_cast<float>(a2_raw * invA0);
        }
    }

    double sampleRate_ = 48000.0;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float level_ = 0.7f;

    wdf::DiodeClipper clipper_{2, 1}; // 2 forward, 1 reverse -> Asymmetric (+1.2V / -0.6V)

    // 720 Hz Highpass state
    float hp_b0_ = 0.0f;
    float hp_b1_ = 0.0f;
    float hp_a1_ = 0.0f;
    float hp_s1_ = 0.0f;

    // Active Tone filter state
    float tone_b0_ = 1.0f;
    float tone_b1_ = 0.0f;
    float tone_b2_ = 0.0f;
    float tone_a1_ = 0.0f;
    float tone_a2_ = 0.0f;
    float tone_s1_ = 0.0f;
    float tone_s2_ = 0.0f;
};

} // namespace dsp::circuits::pedals
