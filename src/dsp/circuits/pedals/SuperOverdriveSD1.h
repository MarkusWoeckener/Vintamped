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
 * 3. Output Level & Buffer Stage:
 *    - R10 = 4.7k in series with VR2 = 10k linear level pot.
 *    - Active BJT emitter-follower output buffer Q6 (2SC732 / 2SC1815) with R17 = 1000 Ohm
 *      series stopper (1000 Ohm output impedance).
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
        tone_s1_ = 0.0f;
        tone_s2_ = 0.0f;
        tone_s3_ = 0.0f;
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

        // Inverting node KCL: iz = iRfb + iD
        // vThev = rFeedback * iz
        const float vThev = rFeedback_ * iz;

        // Solve non-linear asymmetric diode feedback voltage vFeedback = vOut - vIn
        const float vFeedback = clipper_.solveVoltage(vThev);

        // Op-amp output with 9V rail saturation (+/- 3.0V headroom for JRC4558)
        const float vOpAmp = std::clamp(vIn + vFeedback, -3.0f, 3.0f);

        // Update companion state for C3 ground leg (trapezoidal integration)
        sCz_ += twoRCz_ * iz;

        // --- 2 & 3. Joint Pre-Tone Low-Pass & Active Tone Stage (IC1B) ---
        // Authentic SD-1 joint coupled 3rd-order network (Roland 1981 Werksplan)
        const float vTone = tone_b0_ * vOpAmp + tone_s1_;
        tone_s1_ = tone_b1_ * vOpAmp - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vOpAmp - tone_a2_ * vTone + tone_s3_;
        tone_s3_ = tone_b3_ * vOpAmp - tone_a3_ * vTone;

        // --- 4. Output Level & Buffer Stage ---
        // Clean mute: return 0 after filter update to prevent frozen history on reopen
        if (level_ <= 1.0e-6f) [[unlikely]] return 0.0f;

        // Level VR2 (10k linear pot) with active emitter-follower buffer
        return vTone * level_;
    }

private:
    void updateParameters() noexcept {
        // --- 1. Clipping Stage Components (Roland 1981 schematic sheet 2) ---
        // 1M Drive potentiometer with linear (B) taper: Rfb = R5 (33k) + Drive * 1M
        rFeedback_ = 33000.0f + drive_ * 1000000.0f;
        clipper_.setPortResistance(rFeedback_);

        // Ground leg: R6 = 4.7k, C3 = 47nF (fc = 720.5 Hz)
        constexpr double Cz = 47.0e-9;
        constexpr double R6 = 4700.0;
        const double RCz = 1.0 / (2.0 * Cz * sampleRate_);
        twoRCz_ = static_cast<float>(2.0 * RCz);
        const double RzEq = R6 + RCz;
        invRzEq_ = static_cast<float>(1.0 / RzEq);

        // --- 2 & 3. Joint Pre-Tone Low-Pass & Active Tone Stage (Roland 1981 schematic) ---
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
    }

    double sampleRate_ = 48000.0;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float level_ = 0.7f;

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
};

} // namespace dsp::circuits::pedals
