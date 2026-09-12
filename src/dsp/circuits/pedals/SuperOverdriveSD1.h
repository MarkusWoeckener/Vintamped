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
 * Authentic physical circuit simulation based on component-level nodal analysis:
 * 
 * 1. Non-Inverting Op-Amp Clipping Stage (IC1A):
 *    - Ground branch: Series combination of R6 = 4.7k and C3 = 47nF (fc = 720.5 Hz).
 *      Discretized via trapezoidal companion model with state sCz.
 *    - Feedback branch: Parallel combination of:
 *      - Variable feedback resistance Rfb = R5 (33k) + Drive * 1M
 *      - Feedback capacitor Cc = 100 pF (limits HF gain & smooths diode switching)
 *      - Asymmetric 3-diode clipping (2 forward 1N4148 diodes -> ~1.3V, 1 reverse diode -> ~0.65V)
 *    - Solved via Newton-Raphson on the coupled Norton companion model.
 *    - Authentic 9V op-amp power rail saturation (+/- 4.0V).
 * 
 * 2. Pre-Tone Passive Low-Pass:
 *    - R7 = 10k, C5 = 18nF (fc = 884.2 Hz).
 * 
 * 3. Active Tone Filter Stage (IC1B):
 *    - Inverting active shelving tilt filter around ~1.6 kHz (+/- 10 dB range, 0 dB flat at center)
 *    - Discretized via bilinear transform into Direct Form II Transposed filter.
 * 
 * 4. Output Level & Buffer:
 *    - 10k audio log volume potentiometer.
 *    - Active BJT emitter-follower output buffer (1000 Ohm output impedance).
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline.
 */
class SuperOverdriveSD1 {
public:
    SuperOverdriveSD1() noexcept {
        clipper_.setDiodeConfiguration(2, 1); // 2 forward (~1.3V), 1 reverse (~0.65V) -> Asymmetric clipping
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
        sCz_ = 0.0f;
        Ieq_Cc_ = 0.0f;
        preLp_s1_ = 0.0f;
        tone_s1_ = 0.0f;
        c6_s1_ = 0.0f;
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
        // --- 1. Clipping Amplifier (IC1A) ---
        // Current through series ground leg (R6 = 4.7k, C3 = 47nF):
        const float iz = (vIn - sCz_) * invRzEq_;

        // Coupled Norton companion equivalent driving the diode/Cc/Rfb feedback loop:
        // KCL at node v-: iz = iRfb + iCc + iD
        // vThev = Rp * (iz - Ieq_Cc)
        const float vThev = Rp_ * (iz - Ieq_Cc_);

        // Solve non-linear asymmetric diode feedback voltage vFeedback = vOut - vIn
        const float vFeedback = clipper_.solveVoltage(vThev);

        // Op-amp output with 9V rail saturation (+/- 3.0V headroom for JRC4558)
        const float vOpAmp = std::clamp(vIn + vFeedback, -3.0f, 3.0f);
        const float vFeedbackActual = vOpAmp - vIn;

        // Update companion states (trapezoidal integration)
        Ieq_Cc_ = - (2.0f * vFeedbackActual * invRCc_ + Ieq_Cc_);
        sCz_ += twoRCz_ * iz;

        // --- 2. Pre-Tone Passive Low-Pass Filter (R7 = 10k, C5 = 18nF -> fc = 884.2 Hz) ---
        const float vPreTone = preLp_b0_ * vOpAmp + preLp_s1_;
        preLp_s1_ = preLp_b1_ * vOpAmp - preLp_a1_ * vPreTone;

        // --- 3. Active Tone Filter Stage (IC1B) ---
        // Authentic SD-1 active op-amp topology (Direct Form II Transposed)
        const float vTone = tone_b0_ * vPreTone + tone_s1_;
        tone_s1_ = tone_b1_ * vPreTone - tone_a1_ * vTone;

        // --- 4. Active Tone Low-Pass Filter (R9 = 10k || C6 = 10nF -> fc = 1591.5 Hz) ---
        const float vC6 = c6_b0_ * vTone + c6_s1_;
        c6_s1_ = c6_b1_ * vTone - c6_a1_ * vC6;

        // --- 5. Output Level & Buffer Stage ---
        // Authentic audio log taper (unity gain ~ 12 o'clock, +10 dB boost at max)
        const float levelScale = level_ * (0.38f + 1.14f * level_);
        return vC6 * levelScale;
    }

private:
    void updateParameters() noexcept {
        // --- 1. Clipping Stage Components ---
        // 1M Drive potentiometer with authentic reverse-log (C-Taper) curve
        const float driveTaper = 1.0f - std::pow(1.0f - drive_, 2.5f);
        const float rFeedback = 33000.0f + driveTaper * 1000000.0f;

        // Capacitor Cc = 100 pF companion resistance
        constexpr double Cc = 100.0e-12;
        const double RCc = 1.0 / (2.0 * Cc * sampleRate_);
        RCc_ = static_cast<float>(RCc);
        invRCc_ = static_cast<float>(1.0 / RCc);

        // Parallel combination Rp = Rfb || RCc
        const double Rp = (static_cast<double>(rFeedback) * RCc) / (static_cast<double>(rFeedback) + RCc);
        Rp_ = static_cast<float>(Rp);
        clipper_.setPortResistance(Rp_);

        // Ground leg: R6 = 4.7k, C3 = 47nF
        constexpr double Cz = 47.0e-9;
        constexpr double R6 = 4700.0;
        const double RCz = 1.0 / (2.0 * Cz * sampleRate_);
        twoRCz_ = static_cast<float>(2.0 * RCz);
        const double RzEq = R6 + RCz;
        invRzEq_ = static_cast<float>(1.0 / RzEq);

        // --- 2. Pre-Tone Passive Low-Pass (R7 = 10k, C5 = 18nF -> fc = 884.2 Hz) ---
        {
            constexpr double tauPre = 10000.0 * 18.0e-9;
            const double K = 2.0 * sampleRate_;
            const double a0Pre = 1.0 + K * tauPre;
            const double invA0Pre = 1.0 / a0Pre;

            preLp_b0_ = static_cast<float>(1.0 * invA0Pre);
            preLp_b1_ = static_cast<float>(1.0 * invA0Pre);
            preLp_a1_ = static_cast<float>((1.0 - K * tauPre) * invA0Pre);
        }

        // --- 3. Active Tone Stage (IC1B) ---
        // Circuit analysis of IC1B with 20k pot and authentic 18 nF tone capacitor:
        // H(s) = (1 + s * tau_z) / (1 + s * tau_p)
        {
            constexpr double P_tone = 20000.0;
            constexpr double R7 = 10000.0;
            constexpr double R8 = 470.0;
            constexpr double R9 = 10000.0;
            constexpr double C5 = 18.0e-9; // Authentic 18 nF tone capacitor

            // Progressive taper mapping centered at 0.5
            const double delta = static_cast<double>(tone_) - 0.5;
            const double sign = (delta >= 0.0) ? 1.0 : -1.0;
            const double w = std::clamp(0.5 + 0.5 * sign * std::pow(std::abs(2.0 * delta), 1.4), 0.02, 0.98);

            const double P1 = w * P_tone;
            const double P2 = (1.0 - w) * P_tone;

            const double tauZ = C5 * (R8 + (P1 * (P2 + R9)) / P_tone);
            const double tauP = C5 * (R8 + (P2 * (P1 + R7)) / P_tone);

            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tauP;
            const double invA0 = 1.0 / a0;

            tone_b0_ = static_cast<float>((1.0 + K * tauZ) * invA0);
            tone_b1_ = static_cast<float>((1.0 - K * tauZ) * invA0);
            tone_a1_ = static_cast<float>((1.0 - K * tauP) * invA0);
        }

        // --- 4. Active Tone Low-Pass Filter (R9 = 10k || C6 = 10nF -> fc = 1591.5 Hz) ---
        {
            constexpr double tauC6 = 10000.0 * 10.0e-9;
            const double K = 2.0 * sampleRate_;
            const double a0_c6 = 1.0 + K * tauC6;
            const double invA0_c6 = 1.0 / a0_c6;

            c6_b0_ = static_cast<float>(1.0 * invA0_c6);
            c6_b1_ = static_cast<float>(1.0 * invA0_c6);
            c6_a1_ = static_cast<float>((1.0 - K * tauC6) * invA0_c6);
        }
    }

    double sampleRate_ = 48000.0;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float level_ = 0.7f;

    // Asymmetric 3-diode clipper (2 forward, 1 reverse 1N4148 diodes)
    wdf::DiodeClipper clipper_{2, 1};

    // Clipping stage companion parameters & states
    float Rp_ = 50000.0f;
    float RCc_ = 104166.0f;
    float invRCc_ = 9.6e-6f;
    float invRzEq_ = 2.0e-4f;
    float twoRCz_ = 443.0f;
    float sCz_ = 0.0f;
    float Ieq_Cc_ = 0.0f;

    // Pre-Tone Lowpass filter state (Direct Form II Transposed)
    float preLp_b0_ = 1.0f;
    float preLp_b1_ = 0.0f;
    float preLp_a1_ = 0.0f;
    float preLp_s1_ = 0.0f;

    // Active Tone filter state (Direct Form II Transposed)
    float tone_b0_ = 1.0f;
    float tone_b1_ = 0.0f;
    float tone_a1_ = 0.0f;
    float tone_s1_ = 0.0f;

    // C6 Lowpass filter state (Direct Form II Transposed)
    float c6_b0_ = 1.0f;
    float c6_b1_ = 0.0f;
    float c6_a1_ = 0.0f;
    float c6_s1_ = 0.0f;
};

} // namespace dsp::circuits::pedals
