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
 * Authentic physical two-stage topology:
 *  - Stage 1 (IC1A): Non-inverting pre-gain stage
 *      Feedback: R15 (100k Linear Drive pot) + R8 (10k)
 *      Ground network: R2 (33k) + C2 (10nF) in parallel with R3 (27k) + C3 (10nF)
 *      Gain ranges from Av = 1.0 (min drive) up to Av ≈ 8.0 (+18 dB at peak mids/highs)
 *  - Stage 2 (IC1B): Inverting soft-clipper stage
 *      Input resistor: R8_in (10k) + C6 (0.1uF)
 *      Feedback loop: R10 (220k) || R11 (6.8k) + Symmetrical 4-diode clipper (2+2 antiparallel 1N4148 diodes)
 *      Gain ceiling into clipping: Av2 ≈ 22x (220k / 10k), pushing diodes hard into authentic Marshall warm overdrive!
 *  - Stage 3: Passive tone network (Tone pot 25k, C8 = 10nF, R12 = 6.8k, C9 = 10nF)
 *  - Stage 4: Output Level / Volume pot (100k log).
 * 
 * Zero-Heap in audio path, unconditionally stable Direct Form II Transposed filters, noexcept, inline.
 */
class MarshallBluesbreaker {
public:
    MarshallBluesbreaker() noexcept {
        clipper_.setDiodeConfiguration(2, 2); // 2 forward, 2 reverse (~1.2V threshold)
        clipper_.setPortResistance(6596.13f); // R10 || R11 = 220k || 6.8k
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
        dc1_s1_ = 0.0f;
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
        // --- Stage 1: IC1A Non-Inverting Variable Gain Stage ---
        // Dual high-pass feedback ground branches:
        // Branch 1: R3 (27k) + C3 (10nF)
        const float a1 = hp1_b0_ * vIn + hp1_s1_;
        hp1_s1_ = hp1_b1_ * vIn - hp1_a1_ * a1;

        // Branch 2: R2 (33k) + C2 (10nF)
        const float a2 = hp2_b0_ * vIn + hp2_s1_;
        hp2_s1_ = hp2_b1_ * vIn - hp2_a1_ * a2;

        const float vStage1 = vIn + a1 + a2;

        // AC coupling between stages: C6 = 0.1uF, R8 = 10k (fc = 159.15 Hz)
        const float vAc = dc1_b0_ * vStage1 + dc1_s1_;
        dc1_s1_ = dc1_b1_ * vStage1 - dc1_a1_ * vAc;

        // --- Stage 2: IC1B Inverting Soft-Clipper Stage ---
        // Input resistor: R8 = 10k into inverting virtual ground
        // Linear feedback path: R10 = 220k
        // Non-linear diode feedback path: R11 (6.8k) + 4 diodes (2+2 1N4148 antiparallel)
        // Thévenin port driving the clipping diodes:
        // vThev = - (R10 / R8) * vAc = -22.0 * vAc
        // RThev = R10 || R11 = (220k * 6.8k) / (220k + 6.8k) = 6596.1 Ohm
        const float vThev = -22.0f * vAc;
        const float vClip = clipper_.solveVoltage(vThev);

        // --- Stage 3: Passive Tone Control ---
        // Tone pot R16 (25k), R12 (6.8k), C8 (10nF), C9 (10nF)
        const float vTone = tone_b0_ * vClip + tone_s1_;
        tone_s1_ = tone_b1_ * vClip - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vClip - tone_a2_ * vTone;

        // --- Stage 4: Output Volume Potentiometer (100k Log / Audio A-taper) ---
        // Commercial A100k audio pot: ~2.3% at 9 o'clock, ~14.4% at 12 o'clock, unity boost around 2:30 o'clock (~0.75)
        const float vAudioTaper = volume_ * volume_ * (0.15f + 0.85f * volume_);
        return vTone * vAudioTaper;
    }

private:
    void updateParameters() noexcept {
        // --- Stage 1: IC1A Feedback Resistance ---
        // Pure physical potentiometer: R15 (100k linear, 0 to 100k)
        const float rFeedback = drive_ * 100000.0f;
        clipper_.setPortResistance(6596.13f); // R10 || R11 = 220k || 6.8k

        // Branch 1: R3 = 27k, C3 = 10nF -> H1(s) = (s * Rfb * C3) / (1 + s * R3 * C3)
        {
            const double C3 = 10.0e-9;
            const double R3 = 27000.0;
            const double Rfb = static_cast<double>(rFeedback);
            const double tau1 = R3 * C3;
            const double gain1 = Rfb * C3;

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

        // Interstage Highpass: C6 = 0.1uF, R8 = 10k -> tau = 0.001 s (fc = 159.15 Hz)
        {
            const double tauDc = 10000.0 * 0.1e-6;
            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tauDc;
            const double invA0 = 1.0 / a0;

            dc1_b0_ = static_cast<float>((K * tauDc) * invA0);
            dc1_b1_ = static_cast<float>((-K * tauDc) * invA0);
            dc1_a1_ = static_cast<float>((1.0 - K * tauDc) * invA0);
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

    // Interstage DC coupling coefficients & state
    float dc1_b0_ = 1.0f;
    float dc1_b1_ = -1.0f;
    float dc1_a1_ = 0.0f;
    float dc1_s1_ = 0.0f;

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
