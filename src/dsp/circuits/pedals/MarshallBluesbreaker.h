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
 * Authentic physical circuit simulation based on component-level nodal analysis:
 * 
 * 1. Stage 1 (IC1A Non-Inverting Pre-Gain):
 *    - Dual parallel reactive ground legs:
 *      - Branch 2: R2 (33k) in series with C2 (10nF)
 *      - Branch 3: R3 (27k) in series with C3 (10nF)
 *      Discretized via discrete companion branches with trapezoidal integration (states sC2, sC3)
 *      to compute the summated ground return current iz = i2 + i3.
 *    - Dual-gang Drive pot: Wiper connected to IC1A output -> Rfb1 = drive * 100k (0 .. 100k).
 *    - Op-amp output with 9V rail saturation (+/- 4.0V).
 * 
 * 2. Stage 2 (IC1B Inverting Soft-Clipper):
 *    - AC coupling C6 = 0.1uF and series input resistance Rin2 = (1 - drive) * 100k + R8 (10k).
 *      Trapezoidal companion model with state sC6 driving virtual ground node v- = 0.
 *    - Feedback loop:
 *      - Parallel resistor R9 = 220k
 *      - Miller capacitor C7 = 100pF (Norton companion RCc, Ieq_Cc)
 *      - Series diode branch: R10 = 6.8k in series with symmetrical 4-diode clipper (2+2 1N4148 antiparallel)
 *    - Coupled KCL equation system at IC1B virtual ground solved via Newton-Raphson.
 *    - Op-amp rail saturation (+/- 4.0V) with charge tracking on C7.
 * 
 * 3. Stage 3 (Passive Tone Ladder):
 *    - Exact continuous transfer function H(s) derived directly from the physical 4-component ladder:
 *      Tone potentiometer P = 25k (linear), R12 = 6.8k, C8 = 10nF, C9 = 10nF.
 *    - Discretized via bilinear transform into Direct Form II Transposed filter.
 * 
 * 4. Stage 4 (Volume & Output Buffer):
 *    - Commercial 100k audio log potentiometer (10A taper).
 *    - Authentic output impedance calculation.
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline.
 */
class MarshallBluesbreaker {
public:
    MarshallBluesbreaker() noexcept {
        clipper_.setDiodeConfiguration(2, 2); // Symmetrical 4-diode clipper (2 forward, 2 reverse 1N4148)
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
        sC2_ = 0.0f;
        sC3_ = 0.0f;
        sC6_ = 0.0f;
        Ieq_Cc_ = 0.0f;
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
     * @brief Output impedance seen looking into the volume potentiometer wiper (Ohms).
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        const float v2 = volume_ * volume_;
        const float r = v2 * (0.20f + 0.80f * v2);
        return 100000.0f * r * (1.0f - r) + 6800.0f * r;
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // --- Stage 1: IC1A Non-Inverting Variable Gain Stage ---
        // Dual parallel reactive ground legs:
        // Branch 2: R2 = 33k, C2 = 10nF
        const float i2 = (vIn - sC2_) * invRzEq2_;
        sC2_ += twoRC2_ * i2;

        // Branch 3: R3 = 27k, C3 = 10nF
        const float i3 = (vIn - sC3_) * invRzEq3_;
        sC3_ += twoRC3_ * i3;

        const float iz = i2 + i3;
        const float vStage1 = std::clamp(vIn + rFeedback1_ * iz, -4.0f, 4.0f);

        // --- Stage 2: IC1B Inverting Soft-Clipper Stage ---
        // Interstage AC coupling (C6 = 0.1uF) and series input resistance (Rin2)
        const float iIn = (vStage1 - sC6_) * invReqIn2_;
        sC6_ += twoRC6_ * iIn;

        // Coupled Norton/Thevenin feedback equivalent driving the diode branch:
        // KCL at virtual ground: iIn + Ieq_Cc = iR9 + iCc_lin + iDiodeBranch
        const float vThev = Rp_ * (iIn + Ieq_Cc_);
        const float vd = clipper_.solveVoltage(vThev);
        const float id = (vThev - vd) * invReff_;
        const float vf = vThev - Rp_ * id;

        // Inverting op-amp output with 9V rail saturation (+/- 4.0V)
        const float vOpAmp = std::clamp(-vf, -4.0f, 4.0f);

        // Charge tracking on Miller capacitor C7
        const float vfActual = -vOpAmp;
        Ieq_Cc_ = (2.0f * vfActual * invRCc_) - Ieq_Cc_;

        // --- Stage 3: Passive Tone Ladder (Direct Form II Transposed) ---
        const float vTone = tone_b0_ * vOpAmp + tone_s1_;
        tone_s1_ = tone_b1_ * vOpAmp - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vOpAmp - tone_a2_ * vTone;

        // --- Stage 4: Output Volume Potentiometer (100k Log / 10A Taper) ---
        const float v2 = volume_ * volume_;
        const float vAudioTaper = v2 * (0.20f + 0.80f * v2);
        return vTone * vAudioTaper;
    }

private:
    void updateParameters() noexcept {
        // --- Stage 1: IC1A Ground Branches & Dual-Gang Drive Potentiometer ---
        rFeedback1_ = drive_ * 100000.0f;

        constexpr double C2 = 10.0e-9;
        constexpr double R2 = 33000.0;
        const double RC2 = 1.0 / (2.0 * C2 * sampleRate_);
        twoRC2_ = static_cast<float>(2.0 * RC2);
        invRzEq2_ = static_cast<float>(1.0 / (R2 + RC2));

        constexpr double C3 = 10.0e-9;
        constexpr double R3 = 27000.0;
        const double RC3 = 1.0 / (2.0 * C3 * sampleRate_);
        twoRC3_ = static_cast<float>(2.0 * RC3);
        invRzEq3_ = static_cast<float>(1.0 / (R3 + RC3));

        // --- Stage 2: IC1B Input & Feedback Components ---
        // Series input resistance: (1 - drive) * 100k + R8 (10k)
        const double rSeries2 = static_cast<double>(1.0f - drive_) * 100000.0;
        const double rIn2 = rSeries2 + 10000.0;
        constexpr double C6 = 0.1e-6;
        const double RC6 = 1.0 / (2.0 * C6 * sampleRate_);
        twoRC6_ = static_cast<float>(2.0 * RC6);
        invReqIn2_ = static_cast<float>(1.0 / (rIn2 + RC6));

        // Feedback: R9 = 220k, C7 = 100pF, R10 = 6.8k + diodes
        constexpr double R9 = 220000.0;
        constexpr double C7 = 100.0e-12;
        const double RCc = 1.0 / (2.0 * C7 * sampleRate_);
        invRCc_ = static_cast<float>(1.0 / RCc);

        const double Rp = (R9 * RCc) / (R9 + RCc);
        Rp_ = static_cast<float>(Rp);

        constexpr double R10 = 6800.0;
        const double Reff = Rp + R10;
        invReff_ = static_cast<float>(1.0 / Reff);
        clipper_.setPortResistance(static_cast<float>(Reff));

        // --- Stage 3: Passive Tone Ladder ---
        // 4-component ladder: Tone pot P = 25k, R12 = 6.8k, C8 = 10nF, C9 = 10nF
        // Analytical transfer function:
        // H(s) = (1 + s * P2 * C8) / (1 + s * ((R12 + P1) * C9 + P * C8) + s^2 * ((R12 * P + P1 * P2) * C8 * C9))
        {
            constexpr double P = 25000.0;
            constexpr double R12 = 6800.0;
            constexpr double C8 = 10.0e-9;
            constexpr double C9 = 10.0e-9;

            const double w = static_cast<double>(tone_);
            const double P1 = (1.0 - w) * P;
            const double P2 = w * P;

            const double beta0 = 1.0;
            const double beta1 = P2 * C8;

            const double alpha0 = 1.0;
            const double alpha1 = (R12 + P1) * C9 + P * C8;
            const double alpha2 = (R12 * P + P1 * P2) * C8 * C9;

            const double K = 2.0 * sampleRate_;
            const double K2 = K * K;

            const double a0Raw = alpha0 + K * alpha1 + K2 * alpha2;
            const double invA0 = 1.0 / a0Raw;

            tone_b0_ = static_cast<float>((beta0 + K * beta1) * invA0);
            tone_b1_ = static_cast<float>((2.0 * beta0) * invA0);
            tone_b2_ = static_cast<float>((beta0 - K * beta1) * invA0);
            tone_a1_ = static_cast<float>((2.0 * alpha0 - 2.0 * K2 * alpha2) * invA0);
            tone_a2_ = static_cast<float>((alpha0 - K * alpha1 + K2 * alpha2) * invA0);
        }
    }

    double sampleRate_ = 48000.0;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float volume_ = 0.7f;

    // Stage 1 parameters & companion states
    float rFeedback1_ = 50000.0f;
    float twoRC2_ = 2083.33f;
    float invRzEq2_ = 2.93e-5f;
    float twoRC3_ = 2083.33f;
    float invRzEq3_ = 3.56e-5f;
    float sC2_ = 0.0f;
    float sC3_ = 0.0f;

    // Stage 2 parameters & companion states
    float twoRC6_ = 208.33f;
    float invReqIn2_ = 1.66e-5f;
    float sC6_ = 0.0f;
    float Rp_ = 50000.0f;
    float invRCc_ = 9.6e-6f;
    float invReff_ = 1.76e-5f;
    float Ieq_Cc_ = 0.0f;

    // Symmetrical 4-diode clipper (2 forward, 2 reverse 1N4148 diodes)
    wdf::DiodeClipper clipper_{2, 2};

    // Stage 3 Tone biquad coefficients & Direct Form II Transposed states
    float tone_b0_ = 1.0f;
    float tone_b1_ = 0.0f;
    float tone_b2_ = 0.0f;
    float tone_a1_ = 0.0f;
    float tone_a2_ = 0.0f;
    float tone_s1_ = 0.0f;
    float tone_s2_ = 0.0f;
};

} // namespace dsp::circuits::pedals
