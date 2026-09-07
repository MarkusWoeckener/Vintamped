#pragma once

#include "dsp/wdf/WDFNode.h"
#include "dsp/wdf/WDFNonlinear.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Ibanez TS9 Tube Screamer Overdrive.
 * 
 * Physical topology:
 *  - Non-inverting OpAmp clipping amplifier with 720 Hz high-pass ground leg (R2 = 4.7k, Cz = 47nF).
 *  - Symmetrical 1N4148 antiparallel diode pair (0.6V threshold) in feedback loop.
 *  - Variable Drive pot (500k) + R3 (51k) and Cc (51pF) feedback capacitor.
 *  - Pre-tone passive lowpass (R5 = 1k, C4 = 220nF -> 723 Hz).
 *  - Active OpAmp Tone circuit (10k pot + 220nF + 220 Ohm + 1k Ohm).
 *  - Output Level pot (100k).
 * 
 * Zero-Heap in audio path, unconditionally stable Direct Form II Transposed filters, noexcept, inline.
 */
class TubeScreamerTS9 {
public:
    TubeScreamerTS9() noexcept {
        clipper_.setDiodeConfiguration(1, 1); // 1 forward, 1 reverse (0.6V threshold)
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
        preLp_s1_ = 0.0f;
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

    /**
     * @brief Set Clean Mod state (true = 4.7k R3, false = 51k stock R3).
     */
    inline void setCleanMod(bool enabled) noexcept {
        if (cleanMod_ != enabled) {
            cleanMod_ = enabled;
            updateParameters();
        }
    }

    [[nodiscard]] inline bool getCleanMod() const noexcept { return cleanMod_; }
    [[nodiscard]] inline float getDrive() const noexcept { return drive_; }
    [[nodiscard]] inline float getTone() const noexcept { return tone_; }
    [[nodiscard]] inline float getLevel() const noexcept { return level_; }

    /**
     * @brief Output impedance of TS9 active BJT emitter-follower buffer (Ohms).
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        return 100.0f; // R14 (100 Ohm) series resistor + low Re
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

        // 2. Non-linear WDF Diode Clipper (1+1 1N4148 diodes -> ~0.6V threshold)
        const float vFeedback = clipper_.solveVoltage(aFeedback);
        const float vOpAmp = vIn + vFeedback;

        // 3. Pre-Tone 723 Hz Lowpass (R5 = 1k, C4 = 220nF)
        const float vPreTone = preLp_b0_ * vOpAmp + preLp_s1_;
        preLp_s1_ = preLp_b1_ * vOpAmp - preLp_a1_ * vPreTone;

        // 4. Active Tone Filter Stage (Direct Form II Transposed biquad)
        const float vTone = tone_b0_ * vPreTone + tone_s1_;
        tone_s1_ = tone_b1_ * vPreTone - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vPreTone - tone_a2_ * vTone;

        // 5. Output Level control (authentic 9V stompbox ceiling ~1.15V peak)
        const float levelScale = level_ * (0.55f + 1.10f * level_);
        return vTone * levelScale;
    }

private:
    void updateParameters() noexcept {
        // --- OpAmp Gain & Clipping Stage ---
        // Feedback resistance: R3 (51k stock or 4.7k clean mod) + Drive * 500k
        const float rMin = cleanMod_ ? 4700.0f : 51000.0f;
        const float rFeedback = rMin + drive_ * 500000.0f;
        clipper_.setPortResistance(rFeedback);

        // Ground leg: R2 = 4.7k, Cz = 47nF (fc = 720.5 Hz)
        // Transfer function for feedback driving wave:
        // H(s) = (s * Rfb * Cz) / (1 + s * R2 * Cz)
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

        // --- Pre-Tone Lowpass ---
        // R5 = 1k, C4 = 220nF -> fc = 1 / (2*pi*1k*220nF) = 723.4 Hz
        {
            const double tauLp = 1000.0 * 220.0e-9;
            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tauLp;
            const double invA0 = 1.0 / a0;

            preLp_b0_ = static_cast<float>(1.0 * invA0);
            preLp_b1_ = static_cast<float>(1.0 * invA0);
            preLp_a1_ = static_cast<float>((1.0 - K * tauLp) * invA0);
        }

        // --- Active Tone Stage ---
        // Active boost/cut around 1 kHz - 4 kHz
        // Tone = 0: -9 dB treble cut; Tone = 0.5: flat; Tone = 1: +9 dB treble boost
        {
            const double gainDb = (static_cast<double>(tone_) - 0.5) * 18.0; // -9 dB to +9 dB
            const double A = std::pow(10.0, gainDb / 40.0);
            const double fCenter = 2000.0;
            const double omega = 2.0 * std::numbers::pi * fCenter / sampleRate_;
            const double sinW = std::sin(omega);
            const double cosW = std::cos(omega);
            const double alpha = sinW / (2.0 * 0.707);

            // High-shelf peaking/shelving filter
            const double b0_raw = A * ((A + 1.0) + (A - 1.0) * cosW + 2.0 * std::sqrt(A) * alpha);
            const double b1_raw = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW);
            const double b2_raw = A * ((A + 1.0) + (A - 1.0) * cosW - 2.0 * std::sqrt(A) * alpha);

            const double a0_raw = (A + 1.0) - (A - 1.0) * cosW + 2.0 * std::sqrt(A) * alpha;
            const double a1_raw = 2.0 * ((A - 1.0) - (A + 1.0) * cosW);
            const double a2_raw = (A + 1.0) - (A - 1.0) * cosW - 2.0 * std::sqrt(A) * alpha;

            const double invA0 = 1.0 / a0_raw;
            const double compGain = 1.6; // Compensates for pre-tone RC loss at 1 kHz

            tone_b0_ = static_cast<float>(b0_raw * invA0 * compGain);
            tone_b1_ = static_cast<float>(b1_raw * invA0 * compGain);
            tone_b2_ = static_cast<float>(b2_raw * invA0 * compGain);
            tone_a1_ = static_cast<float>(a1_raw * invA0);
            tone_a2_ = static_cast<float>(a2_raw * invA0);
        }
    }

    double sampleRate_ = 48000.0;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float level_ = 0.7f;
    bool cleanMod_ = false;

    wdf::DiodeClipper clipper_{1, 1}; // 1 forward, 1 reverse (0.6V threshold)

    // 720 Hz Highpass state
    float hp_b0_ = 0.0f;
    float hp_b1_ = 0.0f;
    float hp_a1_ = 0.0f;
    float hp_s1_ = 0.0f;

    // Pre-Tone Lowpass state
    float preLp_b0_ = 1.0f;
    float preLp_b1_ = 0.0f;
    float preLp_a1_ = 0.0f;
    float preLp_s1_ = 0.0f;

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
