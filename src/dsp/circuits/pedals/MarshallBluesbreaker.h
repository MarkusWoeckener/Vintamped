#pragma once

#include "dsp/wdf/WDFNode.h"
#include "dsp/wdf/WDFNonlinear.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Marshall Bluesbreaker Overdrive (1991 / 1992).
 * 
 * Physical topology:
 *  - Non-inverting OpAmp gain stage with dual high-pass feedback ground network:
 *      Z1: R3 (27k) + C3 (10nF)
 *      Z2: R2 (33k) + C2 (10nF)
 *  - Symmetrical 4-diode feedback clipping (2+2 antiparallel 1N4148 diodes -> ~1.2V threshold).
 *  - Variable Drive pot (100k) + R4 (10k).
 *  - Active Tone filter stage with variable lowpass/shelf (25k pot + 10nF + 6.8k + 10nF).
 *  - Output Level / Volume pot (100k).
 * 
 * Zero-Heap in audio path, unconditionally stable Direct Form II Transposed filters, noexcept, inline.
 */
class MarshallBluesbreaker {
public:
    MarshallBluesbreaker() noexcept {
        clipper_.setDiodeConfiguration(2, 2); // 2 forward, 2 reverse (1.2V threshold)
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
        hp1_s1_ = 0.0f;
        hp2_s1_ = 0.0f;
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
     * @brief Set Volume / Level parameter [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getDrive() const noexcept { return drive_; }
    [[nodiscard]] inline float getTone() const noexcept { return tone_; }
    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. Dual high-pass branch currents driving feedback loop
        // Branch 1: R3 (27k) + C3 (10nF)
        const float a1 = hp1_b0_ * vIn + hp1_s1_;
        hp1_s1_ = hp1_b1_ * vIn - hp1_a1_ * a1;

        // Branch 2: R2 (33k) + C2 (10nF)
        const float a2 = hp2_b0_ * vIn + hp2_s1_;
        hp2_s1_ = hp2_b1_ * vIn - hp2_a1_ * a2;

        const float aTotal = a1 + a2;

        // 2. Non-linear WDF Diode Clipper (2+2 diodes -> ~1.2V soft-knee clipping)
        const float vFeedback = clipper_.solveVoltage(aTotal);
        const float vOpAmp = vIn + vFeedback;

        // 3. Tone filter stage (Direct Form II Transposed biquad)
        const float vTone = tone_b0_ * vOpAmp + tone_s1_;
        tone_s1_ = tone_b1_ * vOpAmp - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vOpAmp - tone_a2_ * vTone;

        // 4. Output Volume control with authentic boost headroom (+12..+14 dB at max)
        const float volumeScale = volume_ * (0.5f + 3.5f * volume_);
        return vTone * volumeScale;
    }

private:
    void updateParameters() noexcept {
        // --- OpAmp Gain & Clipping Stage ---
        // Av ≈ 1.5 at drive = 0.0; Av ≈ 11.0 at drive = 1.0 (voltage swing up to ±3V on 4 diodes)
        const float rFeedback = 10000.0f + drive_ * 100000.0f;
        clipper_.setPortResistance(rFeedback);

        // Branch 1: R3 = 27k, C3 = 10nF -> H1(s) = (s * Rfb * C3) / (1 + s * R3 * C3)
        {
            const double C3 = 10.0e-9;
            const double R3 = 27000.0;
            const double Rfb = static_cast<double>(rFeedback);
            const double tau1 = R3 * C3;
            const double gain1 = Rfb * C3;

            // Bilinear transform: s <- 2*fs * (1 - z^-1)/(1 + z^-1)
            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tau1;
            const double invA0 = 1.0 / a0;

            hp1_b0_ = static_cast<float>((K * gain1) * invA0);
            hp1_b1_ = static_cast<float>((-K * gain1) * invA0);
            hp1_a1_ = static_cast<float>((1.0 - K * tau1) * invA0);
        }

        // Branch 2: R2 = 33k, C2 = 10nF -> H2(s) = (s * Rfb * C2) / (1 + s * R2 * C2)
        {
            const double C2 = 10.0e-9;
            const double R2 = 33000.0;
            const double Rfb = static_cast<double>(rFeedback);
            const double tau2 = R2 * C2;
            const double gain2 = Rfb * C2;

            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tau2;
            const double invA0 = 1.0 / a0;

            hp2_b0_ = static_cast<float>((K * gain2) * invA0);
            hp2_b1_ = static_cast<float>((-K * gain2) * invA0);
            hp2_a1_ = static_cast<float>((1.0 - K * tau2) * invA0);
        }

        // --- Tone Stage ---
        // Active tilt/shelving tone control around 2 kHz (Tone pot 25k, C6 = 10nF, R9 = 6.8k, C7 = 10nF)
        // Tone = 0: -8 dB treble cut; Tone = 0.5: flat; Tone = 1: +8 dB treble boost
        {
            const double gainDb = (static_cast<double>(tone_) - 0.5) * 16.0; // -8 dB to +8 dB
            const double A = std::pow(10.0, gainDb / 40.0);
            const double fCenter = 2000.0;
            const double omega = 2.0 * std::numbers::pi * fCenter / sampleRate_;
            const double sinW = std::sin(omega);
            const double cosW = std::cos(omega);
            const double alpha = sinW / (2.0 * 0.707);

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
    float volume_ = 0.7f;

    wdf::DiodeClipper clipper_{2, 2}; // 2 forward, 2 reverse (1.2V threshold)

    // Highpass 1 coefficients & state
    float hp1_b0_ = 0.0f;
    float hp1_b1_ = 0.0f;
    float hp1_a1_ = 0.0f;
    float hp1_s1_ = 0.0f;

    // Highpass 2 coefficients & state
    float hp2_b0_ = 0.0f;
    float hp2_b1_ = 0.0f;
    float hp2_a1_ = 0.0f;
    float hp2_s1_ = 0.0f;

    // Tone biquad coefficients & state
    float tone_b0_ = 1.0f;
    float tone_b1_ = 0.0f;
    float tone_b2_ = 0.0f;
    float tone_a1_ = 0.0f;
    float tone_a2_ = 0.0f;
    float tone_s1_ = 0.0f;
    float tone_s2_ = 0.0f;
};

} // namespace dsp::circuits::pedals
