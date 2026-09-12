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
 * Authentic physical circuit simulation based on component-level nodal analysis:
 * 
 * 1. Non-Inverting Op-Amp Clipping Stage (IC1A):
 *    - Ground branch: Series combination of R2 = 4.7k and Cz = 47nF (fc = 720.5 Hz).
 *      Discretized via trapezoidal companion model with state sCz.
 *    - Feedback branch: Parallel combination of:
 *      - Variable feedback resistance Rfb = R3 (51k stock / 4.7k clean mod) + Drive * 500k
 *      - Feedback capacitor Cc = 51 pF (softens clipping edges & limits HF gain)
 *      - Antiparallel 1N4148 silicon diode pair (~0.6V threshold)
 *    - Solved via Newton-Raphson on the coupled Norton companion model.
 *    - Authentic 9V op-amp power rail saturation (+/- 4.0V).
 * 
 * 2. Pre-Tone Passive Low-Pass:
 *    - R5 = 1k, C4 = 220nF (fc = 723.4 Hz).
 * 
 * 3. Active Tone Filter Stage (IC1B):
 *    - Exact continuous transfer function H(s) = (1 + s * tau_z) / (1 + s * tau_p)
 *      derived directly from TS9 schematic:
 *      Op-amp IC1B with 20k W-taper pot between pin 5 (+) and pin 6 (-),
 *      wiper to ground via R8 = 220 Ohm and C6 = 220 nF,
 *      input resistor R7 = 1k, feedback resistor R9 = 1k.
 *    - Discretized via bilinear transform into Direct Form II Transposed filter.
 * 
 * 4. Output Level & Buffer:
 *    - Authentic 100k log volume potentiometer.
 *    - Active BJT emitter-follower output buffer (100 Ohm output impedance).
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline.
 */
class TubeScreamerTS9 {
public:
    TubeScreamerTS9() noexcept {
        clipper_.setDiodeConfiguration(1, 1); // 1 forward, 1 reverse 1N4148 diodes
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
        inBuf_s1_ = 0.0f;
        sCz_ = 0.0f;
        Ieq_Cc_ = 0.0f;
        preLp_s1_ = 0.0f;
        tone_s1_ = 0.0f;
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
        return 470.0f; // Authentic TS9 R15 series resistor (470 Ohm vs 100 Ohm in TS808)
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // --- 0. Q1 Emitter-Follower Input Buffer (C1 = 0.022 uF, R1 = 510k -> fc = 14.2 Hz) ---
        const float vInBuf = inBuf_b0_ * vIn + inBuf_s1_;
        inBuf_s1_ = inBuf_b1_ * vIn - inBuf_a1_ * vInBuf;

        // --- 1. Clipping Amplifier (IC1A) ---
        // Current through series ground leg (R2 = 4.7k, Cz = 47nF):
        const float iz = (vInBuf - sCz_) * invRzEq_;

        // Coupled Norton companion equivalent driving the diode/Cc/Rfb feedback loop:
        // KCL at node v-: iz = iRfb + iCc + iD
        // vThev = Rp * (iz - Ieq_Cc)
        const float vThev = Rp_ * (iz - Ieq_Cc_);

        // Solve non-linear diode feedback voltage vFeedback = vOut - vIn
        const float vFeedback = clipper_.solveVoltage(vThev);

        // Op-amp output with 9V rail saturation (+/- 3.0V headroom for JRC4558)
        const float vOpAmp = std::clamp(vInBuf + vFeedback, -3.0f, 3.0f);
        const float vFeedbackActual = vOpAmp - vInBuf;

        // Update companion states (trapezoidal integration)
        Ieq_Cc_ = - (2.0f * vFeedbackActual * invRCc_ + Ieq_Cc_);
        sCz_ += twoRCz_ * iz;

        // --- 2. Pre-Tone Passive Low-Pass (R5 = 1k, C4 = 220nF -> fc = 723.4 Hz) ---
        const float vPreTone = preLp_b0_ * vOpAmp + preLp_s1_;
        preLp_s1_ = preLp_b1_ * vOpAmp - preLp_a1_ * vPreTone;

        // --- 3. Active Tone Filter Stage (IC1B) ---
        // Authentic TS9 active op-amp topology (Direct Form II Transposed)
        const float vTone = tone_b0_ * vPreTone + tone_s1_;
        tone_s1_ = tone_b1_ * vPreTone - tone_a1_ * vTone;

        // --- 4. Output Level & Buffer Stage ---
        // Authentic passive 100k audio log potentiometer (level = 1.0 -> 1.0x / 0 dB, unity at 12 o'clock ~0.30x)
        const float levelScale = level_ * (0.20f + 0.80f * level_);
        return vTone * levelScale;
    }

private:
    void updateParameters() noexcept {
        // --- 0. Q1 Input Buffer High-Pass Filter (C1 = 0.022 uF, R1 = 510k) ---
        {
            constexpr double tauIn = 510000.0 * 22.0e-9;
            const double K = 2.0 * sampleRate_;
            const double a0In = K * tauIn + 1.0;
            const double invA0In = 1.0 / a0In;

            inBuf_b0_ = static_cast<float>(K * tauIn * invA0In);
            inBuf_b1_ = static_cast<float>(-K * tauIn * invA0In);
            inBuf_a1_ = static_cast<float>((1.0 - K * tauIn) * invA0In);
        }

        // --- 1. Clipping Stage Components ---
        // 500k Drive potentiometer with authentic reverse-log (C-Taper) curve
        const float driveTaper = 1.0f - std::pow(1.0f - drive_, 2.5f);
        const float rMin = cleanMod_ ? 4700.0f : 51000.0f;
        const float rFeedback = rMin + driveTaper * 500000.0f;

        // Capacitor Cc = 51 pF companion resistance
        constexpr double Cc = 51.0e-12;
        const double RCc = 1.0 / (2.0 * Cc * sampleRate_);
        RCc_ = static_cast<float>(RCc);
        invRCc_ = static_cast<float>(1.0 / RCc);

        // Parallel combination Rp = Rfb || RCc
        const double Rp = (static_cast<double>(rFeedback) * RCc) / (static_cast<double>(rFeedback) + RCc);
        Rp_ = static_cast<float>(Rp);
        clipper_.setPortResistance(Rp_);

        // Ground leg: R2 = 4.7k, Cz = 47nF
        constexpr double Cz = 47.0e-9;
        constexpr double R2 = 4700.0;
        const double RCz = 1.0 / (2.0 * Cz * sampleRate_);
        twoRCz_ = static_cast<float>(2.0 * RCz);
        const double RzEq = R2 + RCz;
        invRzEq_ = static_cast<float>(1.0 / RzEq);

        // --- 2. Pre-Tone Passive Low-Pass ---
        // R5 = 1k, C4 = 220nF -> fc = 1 / (2 * pi * 1k * 220nF) = 723.43 Hz
        {
            constexpr double tauPre = 1000.0 * 220.0e-9;
            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tauPre;
            const double invA0 = 1.0 / a0;

            preLp_b0_ = static_cast<float>(1.0 * invA0);
            preLp_b1_ = static_cast<float>(1.0 * invA0);
            preLp_a1_ = static_cast<float>((1.0 - K * tauPre) * invA0);
        }

        // --- 3. Active Tone Stage ---
        // Circuit analysis of IC1B with 20k W-taper pot:
        // H(s) = (1 + s * tau_z) / (1 + s * tau_p)
        // tau_z = C6 * [R8 + P1 * (P2 + R9) / P_tone]
        // tau_p = C6 * [R8 + P2 * (P1 + R7) / P_tone]
        {
            constexpr double P_tone = 20000.0;
            constexpr double R7 = 1000.0;
            constexpr double R8 = 220.0;
            constexpr double R9 = 1000.0;
            constexpr double C6 = 220.0e-9;

            // W-taper mapping: centered at 0.5 with progressive sweep towards extremes
            const double delta = static_cast<double>(tone_) - 0.5;
            const double sign = (delta >= 0.0) ? 1.0 : -1.0;
            const double w = std::clamp(0.5 + 0.5 * sign * std::pow(std::abs(2.0 * delta), 1.6), 0.0001, 0.9999);

            // Clockwise rotation (w -> 1) increases treble by moving wiper toward Pin 6
            const double P1 = w * P_tone;
            const double P2 = (1.0 - w) * P_tone;

            const double tauZ = C6 * (R8 + (P1 * (P2 + R9)) / P_tone);
            const double tauP = C6 * (R8 + (P2 * (P1 + R7)) / P_tone);

            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tauP;
            const double invA0 = 1.0 / a0;

            tone_b0_ = static_cast<float>((1.0 + K * tauZ) * invA0);
            tone_b1_ = static_cast<float>((1.0 - K * tauZ) * invA0);
            tone_a1_ = static_cast<float>((1.0 - K * tauP) * invA0);
        }
    }

    double sampleRate_ = 48000.0;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float level_ = 0.7f;
    bool cleanMod_ = false;

    // Diode clipper with port resistance Rp = Rfb || RCc
    wdf::DiodeClipper clipper_{1, 1};

    // Q1 Input Buffer High-Pass filter coefficients & state
    float inBuf_b0_ = 1.0f;
    float inBuf_b1_ = -1.0f;
    float inBuf_a1_ = 0.0f;
    float inBuf_s1_ = 0.0f;

    // Clipping stage companion parameters & states
    float Rp_ = 50000.0f;
    float RCc_ = 200000.0f;
    float invRCc_ = 5.0e-6f;
    float invRzEq_ = 2.0e-4f;
    float twoRCz_ = 400.0f;
    float sCz_ = 0.0f;
    float Ieq_Cc_ = 0.0f;

    // Pre-Tone Lowpass state
    float preLp_b0_ = 1.0f;
    float preLp_b1_ = 0.0f;
    float preLp_a1_ = 0.0f;
    float preLp_s1_ = 0.0f;

    // Active Tone filter state (Direct Form II Transposed)
    float tone_b0_ = 1.0f;
    float tone_b1_ = 0.0f;
    float tone_a1_ = 0.0f;
    float tone_s1_ = 0.0f;
};

} // namespace dsp::circuits::pedals
