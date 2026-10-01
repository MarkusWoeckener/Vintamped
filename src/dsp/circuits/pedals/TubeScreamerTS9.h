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
 * 0. Input Buffer & Coupling:
 *    - C1 = 22 nF, R1 = 510k input impedance into Q1 active emitter-follower (fc ~ 14.2 Hz).
 *    - C2 = 1 uF, Rbias = 10k bias coupling into IC1A non-inverting input pin 3 (fc ~ 15.9 Hz).
 * 
 * 1. Non-Inverting Op-Amp Clipping Stage (IC1A):
 *    - Ground branch: Series combination of R3 = 4.7k and Cz = 47nF (fc = 720.5 Hz).
 *      Discretized via trapezoidal companion model with state sCz.
 *    - Feedback branch: Parallel combination of:
 *      - Variable feedback resistance Rfb = R4 (51k stock / 4.7k clean mod) + Drive * 500k (reverse-log)
 *      - Feedback capacitor Cc = 51 pF (softens clipping edges & limits HF gain)
 *      - Antiparallel 1N4148 silicon diode pair (~0.6V threshold)
 *    - Solved via Newton-Raphson on the coupled Norton companion model.
 *    - Authentic 9V op-amp power rail saturation (+/- 3.0V linear headroom for JRC4558).
 * 
 * 2 & 3. Pre-Tone Passive Low-Pass & Active Tone Stage (IC1B):
 *    - Exact continuous transfer function derived from TS9 schematic:
 *      Op-amp IC1B with 20k W-taper pot, wiper to ground via R8 = 220 Ohm and C6 = 220 nF,
 *      pre-tone filter R5 = 1k, C4 = 220 nF, feedback resistor R9 = 1k.
 *    - Discretized via bilinear transform into Direct Form II Transposed biquad.
 * 
 * 4. Output Level & Buffer Stage (Q2):
 *    - 100k audio log volume potentiometer.
 *    - Active BJT emitter-follower buffer driving series stopper R14 = 470 Ohm,
 *      coupling capacitor C9 = 10 uF, shunt pull-down R15 = 100k, and preamp grid load.
 *    - Discretized via Direct Form II Transposed biquad with double-precision states.
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline.
 */
class TubeScreamerTS9 {
public:
    struct HighPass1 {
        double b0_ = 1.0, b1_ = -1.0, a1_ = 0.0, s1_ = 0.0;
        void setCutoff(double tau, double fs) noexcept {
            const double K = 2.0 * fs;
            const double a0 = K * tau + 1.0;
            const double inv = 1.0 / a0;
            b0_ = (K * tau) * inv;
            b1_ = -b0_;
            a1_ = (1.0 - K * tau) * inv;
        }
        void reset() noexcept { s1_ = 0.0; }
        [[nodiscard]] inline float process(float in) noexcept {
            const double y = b0_ * static_cast<double>(in) + s1_;
            s1_ = b1_ * static_cast<double>(in) - a1_ * y;
            return static_cast<float>(y);
        }
    };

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
        c1_.reset();
        c2_.reset();
        clipper_.reset();
        sCz_ = 0.0;
        Ieq_Cc_ = 0.0;
        tone_s1_ = tone_s2_ = 0.0;
        out_s1_ = out_s2_ = 0.0;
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
        updateToneNetwork();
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

    /**
     * @brief Set connected amplifier grid load parameters (Ohms, Farads).
     */
    inline void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        rLeak_ = std::max(rLeak, 1000.0f);
        rStopper_ = std::max(rStopper, 0.0f);
        cIn_ = std::max(cIn, 0.0f);
        updateOutputNetwork();
    }

    /**
     * @brief Set connected amplifier grid load impedance (Ohms) (backward compatibility).
     */
    inline void setLoadImpedance(float loadImpedance) noexcept {
        setLoadParameters(loadImpedance, 0.0f, 0.0f);
    }

    [[nodiscard]] inline bool getCleanMod() const noexcept { return cleanMod_; }
    [[nodiscard]] inline float getDrive() const noexcept { return drive_; }
    [[nodiscard]] inline float getTone() const noexcept { return tone_; }
    [[nodiscard]] inline float getLevel() const noexcept { return level_; }
    [[nodiscard]] inline float getLoadImpedance() const noexcept { return rLeak_; }

    /**
     * @brief Output impedance of TS9 active BJT emitter-follower buffer (Ohms).
     */
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        return 470.0f; // Authentic TS9 R14 series stopper resistor (470 Ohm vs 100 Ohm in TS808)
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // --- 0. Input Buffer & Coupling ---
        // C1 = 22 nF, R1 = 510k (fc ~ 14.2 Hz)
        const float vQ1 = c1_.process(vIn);
        // C2 = 1 uF, Rbias = 10k (fc ~ 15.9 Hz)
        const float vInClip = c2_.process(vQ1);

        // --- 1. Clipping Amplifier (IC1A) ---
        // Current through series ground leg (R3 = 4.7k, Cz = 47nF):
        const double iz = (static_cast<double>(vInClip) - sCz_) * invRzEq_;

        // Coupled Norton companion equivalent driving the diode/Cc/Rfb feedback loop:
        // KCL at node v-: iz = iRfb + iCc + iD
        const double vThev = Rp_ * (iz - Ieq_Cc_);

        // Solve non-linear diode feedback voltage vFeedback = vOut - vIn
        const float vFeedback = clipper_.solveVoltage(static_cast<float>(vThev));

        // Op-amp output with 9V rail saturation (+/- 3.0V headroom for JRC4558)
        const double vOpAmp = std::clamp(static_cast<double>(vInClip) + static_cast<double>(vFeedback), -3.0, 3.0);
        const double vFeedbackActual = vOpAmp - static_cast<double>(vInClip);

        // Update companion states (trapezoidal integration)
        Ieq_Cc_ = - (2.0 * vFeedbackActual * invRCc_ + Ieq_Cc_);
        sCz_ += twoRCz_ * iz;

        // --- 2 & 3. Joint Pre-Tone Low-Pass & Active Tone Filter Stage (IC1B) ---
        // Authentic TS9 coupled 2nd-order topology (Direct Form II Transposed)
        const double vTone = tone_b0_ * vOpAmp + tone_s1_;
        tone_s1_ = tone_b1_ * vOpAmp - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vOpAmp - tone_a2_ * vTone;

        // --- 4. Output Level & Buffer Stage (Q2 Emitter Follower) ---
        // Authentic passive 100k audio log potentiometer (level = 1.0 -> 1.0x / 0 dB, unity at 12 o'clock ~0.30x)
        const double levelScale = static_cast<double>(level_) * (0.20 + 0.80 * static_cast<double>(level_));
        const double vQ2base = vTone * levelScale;

        // --- 5. Output Termination Biquad (R14 = 470, C9 = 10 uF, R15 = 100k, rLeak, rStopper, cIn) ---
        const double vOut = out_b0_ * vQ2base + out_s1_;
        out_s1_ = out_b1_ * vQ2base - out_a1_ * vOut + out_s2_;
        out_s2_ = out_b2_ * vQ2base - out_a2_ * vOut;

        // Clean mute: return 0 after filter updates to prevent frozen history on reopen
        if (level_ <= 1.0e-6f) [[unlikely]] return 0.0f;

        return static_cast<float>(vOut);
    }

private:
    void updateParameters() noexcept {
        // --- 0. Input Stage Coupling ---
        constexpr double C1 = 22.0e-9;
        constexpr double R1 = 510000.0;
        c1_.setCutoff(R1 * C1, sampleRate_);

        constexpr double C2 = 1.0e-6;
        constexpr double Rbias = 10000.0;
        c2_.setCutoff(Rbias * C2, sampleRate_);

        // --- 1. Clipping Stage Components ---
        const double driveTaper = 1.0 - std::pow(1.0 - static_cast<double>(drive_), 2.5);
        const double rMin = cleanMod_ ? 4700.0 : 51000.0;
        rFeedback_ = rMin + driveTaper * 500000.0;

        constexpr double Cc = 51.0e-12;
        const double RCc = 1.0 / (2.0 * Cc * sampleRate_);
        RCc_ = RCc;
        invRCc_ = 1.0 / RCc;

        Rp_ = (rFeedback_ * RCc) / (rFeedback_ + RCc);
        clipper_.setPortResistance(static_cast<float>(Rp_));

        constexpr double Cz = 47.0e-9;
        constexpr double R3 = 4700.0;
        const double RCz = 1.0 / (2.0 * Cz * sampleRate_);
        twoRCz_ = 2.0 * RCz;
        invRzEq_ = 1.0 / (R3 + RCz);

        updateToneNetwork();
        updateOutputNetwork();
    }

    void updateToneNetwork() noexcept {
        constexpr double P_tone = 20000.0;
        constexpr double R5 = 1000.0;
        constexpr double C4 = 220.0e-9;
        constexpr double R8 = 220.0;
        constexpr double C6 = 220.0e-9;
        constexpr double R9 = 1000.0;

        const double delta = static_cast<double>(tone_) - 0.5;
        const double sign = (delta >= 0.0) ? 1.0 : -1.0;
        const double w = std::clamp(0.5 + 0.5 * sign * std::pow(std::abs(2.0 * delta), 1.6), 0.0001, 0.9999);

        const double p1 = w * P_tone;
        const double p2 = (1.0 - w) * P_tone;

        const double B1 = P_tone * C6 * R8 + C6 * p1 * (p2 + R9);
        const double B0 = P_tone;

        const double A2 = R5 * C4 * (P_tone * C6 * R8 + C6 * p1 * p2);
        const double A1 = P_tone * C6 * R8 + C6 * p1 * p2 + R5 * C4 * P_tone + R5 * C6 * p2;
        const double A0 = P_tone;

        const double K = 2.0 * sampleRate_;
        const double K2 = K * K;

        const double a0_raw = A2 * K2 + A1 * K + A0;
        const double invA0 = (std::abs(a0_raw) > 1.0e-15) ? (1.0 / a0_raw) : 1.0;

        tone_b0_ = (B1 * K + B0) * invA0;
        tone_b1_ = (2.0 * B0) * invA0;
        tone_b2_ = (-B1 * K + B0) * invA0;

        tone_a1_ = (-2.0 * A2 * K2 + 2.0 * A0) * invA0;
        tone_a2_ = (A2 * K2 - A1 * K + A0) * invA0;
    }

    void updateOutputNetwork() noexcept {
        constexpr double C9 = 10.0e-6;
        constexpr double R14 = 470.0;
        constexpr double R15 = 100000.0;
        const double Rp = (R15 * static_cast<double>(rLeak_)) / (R15 + static_cast<double>(rLeak_));

        const double K = 2.0 * sampleRate_;
        const double K2 = K * K;

        if (cIn_ >= 1.0e-13f) {
            const double cin = static_cast<double>(cIn_);
            const double rstop = static_cast<double>(rStopper_);

            const double b1 = Rp * C9;
            const double a2 = C9 * cin * (R14 * rstop + R14 * Rp + Rp * rstop);
            const double a1 = (R14 + Rp) * C9 + (rstop + Rp) * cin;
            constexpr double a0 = 1.0;

            const double A0 = a2 * K2 + a1 * K + a0;
            const double invA0 = (std::abs(A0) > 1.0e-25) ? (1.0 / A0) : 1.0;

            out_b0_ = (b1 * K) * invA0;
            out_b1_ = 0.0;
            out_b2_ = -out_b0_;
            out_a1_ = (-2.0 * a2 * K2 + 2.0 * a0) * invA0;
            out_a2_ = (a2 * K2 - a1 * K + a0) * invA0;
        } else {
            const double Rout_tot = R14 + Rp;
            const double a1 = Rout_tot * C9;
            const double b1 = Rp * C9;
            constexpr double a0 = 1.0;

            const double A0 = a1 * K + a0;
            const double invA0 = (std::abs(A0) > 1.0e-25) ? (1.0 / A0) : 1.0;

            out_b0_ = (b1 * K) * invA0;
            out_b1_ = -out_b0_;
            out_b2_ = 0.0;
            out_a1_ = (-a1 * K + a0) * invA0;
            out_a2_ = 0.0;
        }
    }

    double sampleRate_ = 48000.0;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float level_ = 0.7f;
    bool cleanMod_ = false;
    float rLeak_ = 1000000.0f;
    float rStopper_ = 0.0f;
    float cIn_ = 0.0f;

    HighPass1 c1_;
    HighPass1 c2_;
    dsp::wdf::DiodeClipper clipper_{1, 1};

    double rFeedback_ = 533000.0;
    double Rp_ = 50000.0;
    double RCc_ = 200000.0;
    double invRCc_ = 5.0e-6;
    double invRzEq_ = 2.0e-4;
    double twoRCz_ = 400.0;
    double sCz_ = 0.0;
    double Ieq_Cc_ = 0.0;

    double tone_b0_ = 1.0;
    double tone_b1_ = 0.0;
    double tone_b2_ = 0.0;
    double tone_a1_ = 0.0;
    double tone_a2_ = 0.0;
    double tone_s1_ = 0.0;
    double tone_s2_ = 0.0;

    double out_b0_ = 0.0;
    double out_b1_ = 0.0;
    double out_b2_ = 0.0;
    double out_a1_ = 0.0;
    double out_a2_ = 0.0;
    double out_s1_ = 0.0;
    double out_s2_ = 0.0;
};

} // namespace dsp::circuits::pedals
