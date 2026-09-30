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
 * Authentic physical circuit simulation based on component-level nodal analysis
 * from Roland Corporation BOSS SD-1 Service Notes (March 3, 1981, Sheet 2):
 * 
 * 0. Input Coupling & Buffer Stage (Q5, 2SC732TM):
 *    - C1 = 47 nF with R1 = 10k stopper and R2 = 470k bias (fc = 7.05 Hz).
 *    - Q5 active emitter-follower input buffer (gain ~ 1.0, low Rout).
 *    - C2 = 18 nF coupling cap with R4 = 100k bias resistor to VB (fc = 88.42 Hz)
 *      providing signature pre-clipping bass roll-off before IC1A.
 * 
 * 1. Non-Inverting Op-Amp Clipping Stage (IC1A, 1/2 uPC4558C / JRC4558):
 *    - Ground branch: Series combination of R6 = 4.7k and C3 = 47nF (fc = 720.5 Hz).
 *      Discretized via trapezoidal companion model with state sCz.
 *    - Feedback branch: Parallel combination of:
 *      - Variable feedback resistance Rfb = R5 (33k) + Drive * 1M (linear B-taper VR1)
 *      - Asymmetric 3-diode clipping (D4 forward, D5+D6 series reverse 1S2473/1N4148 -> +1.3V / -0.65V)
 *      - Note: BOSS SD-1 schematic does NOT include a 100 pF clipping cap (unlike TS9);
 *        high-frequency roll-off is instead handled post-clipping by R7 (10k) and C4 (18nF).
 *    - Solved via Newton-Raphson on the non-linear Norton companion model.
 *    - Authentic 9V op-amp power rail saturation (+/- 3.0V headroom for JRC4558 biased at +4.5V).
 * 
 * 2. Pre-Tone Passive Low-Pass & Active Tone Filter Stage (IC1B):
 *    - R7 = 10k, C4 = 18nF pre-tone lowpass (fc = 884.2 Hz) directly coupled with
 *      active inverting shelving network: VR3 = 20k tone pot, R8 = 470, C5 = 27nF,
 *      R9 = 10k, C6 = 10nF.
 *    - Discretized via bilinear transform into Direct Form II Transposed 3rd-order filter.
 * 
 * 3. Output Level & Buffer Stage (VR2, Q1, Q6, C10, R16, R17):
 *    - C7 = 1 uF with R10 = 4.7k in series with VR2 = 10k linear level pot (divider = 10/14.7 = 0.6803).
 *    - C8 = 47 nF with R11 = 22k and R12 = 1M bias into Q6 active BJT emitter-follower buffer (2SC732).
 *    - Output coupling: R16 = 1k series stopper resistor, C10 = 1 uF DC-blocking cap,
 *      and R17 = 100k pull-down resistor loaded by connected guitar rig preamp load (1M default).
 *    - getOutputImpedance() = 1000 Ohm (matches physical R16 stopper).
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline.
 */
class SuperOverdriveSD1 {
public:
    struct HighPass1 {
        float b0 = 1.0f;
        float b1 = -1.0f;
        float a1 = 0.0f;
        float s1 = 0.0f;

        void setCutoff(double tau, double fs) noexcept {
            const double d = 1.0 + 2.0 * fs * tau;
            b0 = static_cast<float>((2.0 * fs * tau) / d);
            b1 = -b0;
            a1 = static_cast<float>((1.0 - 2.0 * fs * tau) / d);
        }

        void reset() noexcept { s1 = 0.0f; }

        [[nodiscard]] inline float process(float x) noexcept {
            const float y = b0 * x + s1;
            s1 = b1 * x - a1 * y;
            return y;
        }
    };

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
        c1_.reset();
        c2_.reset();
        clipper_.reset();
        sCz_ = 0.0f;
        tone_s1_ = 0.0f;
        tone_s2_ = 0.0f;
        tone_s3_ = 0.0f;
        c7_.reset();
        c8_.reset();
        c10_.reset();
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
     * @brief Set connected amplifier grid load impedance (Ohms).
     */
    inline void setLoadImpedance(float loadImpedance) noexcept {
        loadImpedance_ = std::max(loadImpedance, 1000.0f);
        updateParameters();
    }

    [[nodiscard]] inline float getDrive() const noexcept { return drive_; }
    [[nodiscard]] inline float getTone() const noexcept { return tone_; }
    [[nodiscard]] inline float getLevel() const noexcept { return level_; }
    [[nodiscard]] inline float getLoadImpedance() const noexcept { return loadImpedance_; }

    /**
     * @brief Output impedance of SD-1 active BJT emitter-follower buffer (Ohms).
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        return 1000.0f; // R16 (1k Ohm) series stopper resistor
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // --- 0. Input Coupling & Buffer (Q5) ---
        // C1 = 47 nF, Rin1 = 480k -> fc ~ 7.05 Hz
        const float vQ5 = c1_.process(vIn);
        // C2 = 18 nF, R4 = 100k -> fc ~ 88.4 Hz pre-clipper highpass
        const float vInClip = c2_.process(vQ5);

        // --- 1. Clipping Amplifier (IC1A) ---
        // Current through series ground leg (R6 = 4.7k, C3 = 47nF):
        const float iz = (vInClip - sCz_) * invRzEq_;

        // Inverting node KCL: iz = iRfb + iD
        const float vThev = rFeedback_ * iz;

        // Solve non-linear asymmetric diode feedback voltage vFeedback = vOut - vIn
        const float vFeedback = clipper_.solveVoltage(vThev);

        // Op-amp output with 9V rail saturation (+/- 3.0V headroom for JRC4558)
        const float vOpAmp = std::clamp(vInClip + vFeedback, -3.0f, 3.0f);

        // Update companion state for C3 ground leg (trapezoidal integration)
        sCz_ += twoRCz_ * iz;

        // --- 2. Joint Pre-Tone Low-Pass & Active Tone Stage (IC1B) ---
        // Authentic SD-1 joint coupled 3rd-order network (Roland 1981 Werksplan)
        const float vTone = tone_b0_ * vOpAmp + tone_s1_;
        tone_s1_ = tone_b1_ * vOpAmp - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vOpAmp - tone_a2_ * vTone + tone_s3_;
        tone_s3_ = tone_b3_ * vOpAmp - tone_a3_ * vTone;

        // --- 3. Output Level & Buffer Stage (VR2, Q1, Q6, C10, R16, R17) ---
        // C7 = 1 uF, R10 = 4.7k, VR2 = 10k Level pot (div7 = 10 / 14.7 = 0.6803)
        const float vVR2 = div7_ * c7_.process(vTone);
        const float vWiper = vVR2 * level_;

        // C8 = 47 nF, R11 = 22k, R12 = 1M into Q6 base (div8 = 1000 / 1022 = 0.9785)
        const float vQ6base = div8_ * c8_.process(vWiper);

        // Q6 emitter follower buffer -> R16 = 1k, C10 = 1 uF, R17 = 100k loaded by loadImpedance_
        const float vOut = div10_ * c10_.process(vQ6base);

        // Clean mute: return 0 after filter update to prevent frozen history on reopen
        if (level_ <= 1.0e-6f) [[unlikely]] return 0.0f;

        return vOut;
    }

private:
    void updateParameters() noexcept {
        // --- 0. Input Stage Coupling (Roland 1981 schematic sheet 2) ---
        // C1 = 47 nF, Rin1 = R1 (10k) + R2 (470k) = 480k
        constexpr double C1 = 47.0e-9;
        constexpr double Rin1 = 480000.0;
        c1_.setCutoff(Rin1 * C1, sampleRate_);

        // C2 = 18 nF, R4 = 100k to VB
        constexpr double C2 = 18.0e-9;
        constexpr double R4 = 100000.0;
        c2_.setCutoff(R4 * C2, sampleRate_);

        // --- 1. Clipping Stage Components ---
        // 1M Drive potentiometer with linear (B) taper: Rfb = R5 (33k) + Drive * 1M
        rFeedback_ = 33000.0f + drive_ * 1000000.0f;
        clipper_.setPortResistance(rFeedback_);

        // Ground leg: R6 = 4.7k, C3 = 47nF (fc = 720.5 Hz)
        constexpr double Cz = 47.0e-9;
        constexpr double R6 = 4700.0;
        const double RCz = 1.0 / (2.0 * Cz * sampleRate_);
        twoRCz_ = static_cast<float>(2.0 * RCz);
        invRzEq_ = static_cast<float>(1.0 / (R6 + RCz));

        // --- 2. Joint Pre-Tone Low-Pass & Active Tone Stage ---
        // R7 = 10k, C4 = 18nF, VR3 = 20k, R8 = 470, C5 = 27nF, R9 = 10k, C6 = 10nF
        {
            const double w = (tone_ <= 0.001f) ? 0.02 : ((tone_ >= 0.999f) ? 0.98 : (0.02 + 0.96 * static_cast<double>(tone_)));

            const double B2 = 2.7e-16*w*w*w - 5.4e-16*w*w + 2.63655e-16*w + 6.345e-18;
            const double B1 = 2.7e-12*w*w*w - 6.75e-12*w*w + 3.48655e-12*w + 5.6345e-13;
            const double B0 = 5.0e-9 * (1.0 - w);

            const double A3 = 4.86e-20*w*w*w - 9.72e-20*w*w + 4.74579e-20*w + 1.1421e-21;
            const double A2 = 7.56e-16*w*w*w - 1.377e-15*w*w + 3.78234e-16*w + 2.42766e-16;
            const double A1 = 2.7e-12*w*w*w - 4.05e-12*w*w - 1.46345e-12*w + 2.81345e-12;
            const double A0 = 5.0e-9 * (1.0 - w);

            const double K = 2.0 * sampleRate_;
            const double K2 = K * K;
            const double K3 = K2 * K;

            const double a0_raw = A3*K3 + A2*K2 + A1*K + A0;
            const double invA0 = (std::abs(a0_raw) > 1.0e-25) ? (1.0 / a0_raw) : 1.0;

            const double a1_raw = -3.0*A3*K3 - A2*K2 + A1*K + 3.0*A0;
            const double a2_raw = 3.0*A3*K3 - A2*K2 - A1*K + 3.0*A0;
            const double a3_raw = -A3*K3 + A2*K2 - A1*K + A0;

            const double b0_raw = B2*K2 + B1*K + B0;
            const double b1_raw = -B2*K2 + B1*K + 3.0*B0;
            const double b2_raw = -B2*K2 - B1*K + 3.0*B0;
            const double b3_raw = B2*K2 - B1*K + B0;

            tone_b0_ = static_cast<float>(b0_raw * invA0);
            tone_b1_ = static_cast<float>(b1_raw * invA0);
            tone_b2_ = static_cast<float>(b2_raw * invA0);
            tone_b3_ = static_cast<float>(b3_raw * invA0);

            tone_a1_ = static_cast<float>(a1_raw * invA0);
            tone_a2_ = static_cast<float>(a2_raw * invA0);
            tone_a3_ = static_cast<float>(a3_raw * invA0);
        }

        // --- 3. Output Level & Coupling Networks ---
        // C7 = 1 uF, R10 = 4.7k, VR2 = 10k
        constexpr double C7 = 1.0e-6;
        constexpr double R10 = 4700.0;
        constexpr double VR2 = 10000.0;
        constexpr double R7tot = R10 + VR2;
        div7_ = static_cast<float>(VR2 / R7tot);
        c7_.setCutoff(R7tot * C7, sampleRate_);

        // C8 = 47 nF, R11 = 22k, R12 = 1M
        constexpr double C8 = 47.0e-9;
        constexpr double R11 = 22000.0;
        constexpr double R12 = 1000000.0;
        constexpr double R8tot = R11 + R12;
        div8_ = static_cast<float>(R12 / R8tot);
        c8_.setCutoff(R8tot * C8, sampleRate_);

        // Q6 Buffer -> C10 (1 uF), R16 (1k stopper), R17 (100k pull-down) loaded by loadImpedance_
        constexpr double C10 = 1.0e-6;
        constexpr double R16 = 1000.0;
        constexpr double R17 = 100000.0;
        const double Rout_L = (R17 * loadImpedance_) / (R17 + loadImpedance_);
        const double Rout_tot = R16 + Rout_L;
        div10_ = static_cast<float>(Rout_L / Rout_tot);
        c10_.setCutoff(Rout_tot * C10, sampleRate_);
    }

    double sampleRate_ = 48000.0;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float level_ = 0.7f;
    float loadImpedance_ = 1000000.0f;

    // Input highpass filters
    HighPass1 c1_;
    HighPass1 c2_;

    // Asymmetric 3-diode clipper (2 forward, 1 reverse 1N4148 diodes)
    wdf::DiodeClipper clipper_{2, 1};

    // Clipping stage companion parameters & states
    float rFeedback_ = 533000.0f;
    float invRzEq_ = 2.0e-4f;
    float twoRCz_ = 443.0f;
    float sCz_ = 0.0f;

    // Active Tone filter state (Direct Form II Transposed 3rd-Order)
    float tone_b0_ = 1.0f;
    float tone_b1_ = 0.0f;
    float tone_b2_ = 0.0f;
    float tone_b3_ = 0.0f;
    float tone_a1_ = 0.0f;
    float tone_a2_ = 0.0f;
    float tone_a3_ = 0.0f;
    float tone_s1_ = 0.0f;
    float tone_s2_ = 0.0f;
    float tone_s3_ = 0.0f;

    // Output coupling networks
    float div7_ = 0.680272f;
    HighPass1 c7_;

    float div8_ = 0.978474f;
    HighPass1 c8_;

    float div10_ = 0.98912f;
    HighPass1 c10_;
};

} // namespace dsp::circuits::pedals
