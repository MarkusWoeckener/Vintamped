#pragma once
#include "dsp/circuits/pedals/PedalPort.h"

#include "dsp/wdf/WDFNode.h"
#include "dsp/wdf/WDFNonlinear.h"
#include "dsp/circuits/pedals/PotTaper.h"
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
 *      - Variable feedback resistance Rfb = R7 (33k) + 1M audio (A) Drive pot VR1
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
class YellowAsymOD {
public:
    struct HighPass1 {
        double b0 = 1.0, b1 = -1.0, a1 = 0.0, s1 = 0.0;
        void setCutoff(double tau, double fs) noexcept {
            const double d = 1.0 + 2.0 * fs * tau;
            b0 = (2.0 * fs * tau) / d;
            b1 = -b0;
            a1 = (1.0 - 2.0 * fs * tau) / d;
        }
        void reset() noexcept { s1 = 0.0; }
        [[nodiscard]] inline float process(float x) noexcept {
            const double y = b0 * static_cast<double>(x) + s1;
            s1 = b1 * static_cast<double>(x) - a1 * y;
            return static_cast<float>(y);
        }
    };

    YellowAsymOD() noexcept {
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
        sCz_ = 0.0;
        tone_s1_ = tone_s2_ = tone_s3_ = 0.0;
        lev_s1_ = lev_s2_ = 0.0;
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
        updateParameters();
    }

    /**
     * @brief Set Level parameter [0.0 .. 1.0].
     */
    inline void setLevel(float level) noexcept {
        level_ = std::clamp(level, 0.0f, 1.0f);
        updateLevelNetwork();
    }

    /**
     * @brief Set connected amplifier grid load parameters (Ohms, Farads).
     * Interacts with R16 = 1k stopper, C10 = 1 uF, R17 = 100k pull-down, and preamp grid termination.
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

    [[nodiscard]] inline float getDrive() const noexcept { return drive_; }
    [[nodiscard]] inline float getTone() const noexcept { return tone_; }
    [[nodiscard]] inline float getLevel() const noexcept { return level_; }
    [[nodiscard]] inline float getLoadImpedance() const noexcept { return rLeak_; }

    /**
     * @brief Output impedance of SD-1 active BJT emitter-follower buffer (Ohms).
     */
    /// Output buffer, R16, C10, R17 (behind the LEVEL pot: the same in bypass).
    [[nodiscard]] static constexpr OutputPort getOutputPort() noexcept { return {1000.0, 1.0e-6, 100000.0}; }
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {480000.0f, 0.0f}; }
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
        // C1 = 47 nF, Rin1 = R1 (10k) + R2 (470k) = 480k -> fc ~ 7.05 Hz
        // Passive input voltage divider at Q5 base: R2 / (R1 + R2) = 470 / 480
        constexpr float kInputDiv = 470000.0f / 480000.0f;
        const float vQ5 = kInputDiv * c1_.process(vIn);
        // C2 = 18 nF, R4 = 100k -> fc ~ 88.4 Hz pre-clipper highpass
        const float vInClip = c2_.process(vQ5);

        // --- 1. Clipping Amplifier (IC1A) ---
        // Current through series ground leg (R6 = 4.7k, C3 = 47nF):
        const double iz = (static_cast<double>(vInClip) - sCz_) * invRzEq_;

        // Inverting node KCL: iz = iRfb + iD
        const double vThev = rFeedback_ * iz;

        // Solve non-linear asymmetric diode feedback voltage vFeedback = vOut - vIn
        const double vFeedback = clipper_.solveNext(vThev);

        // Op-amp output with 9V rail saturation (+/- 3.0V headroom for JRC4558)
        const double vOpAmp = std::clamp(static_cast<double>(vInClip) + vFeedback, -3.0, 3.0);

        // Update companion state for C3 ground leg (trapezoidal integration)
        sCz_ += twoRCz_ * iz;

        // --- 2. Joint Pre-Tone Low-Pass & Active Tone Stage (IC1B) ---
        // Authentic SD-1 joint coupled 3rd-order network (Roland 1981 Werksplan)
        const double vTone = tone_b0_ * vOpAmp + tone_s1_;
        tone_s1_ = tone_b1_ * vOpAmp - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vOpAmp - tone_a2_ * vTone + tone_s3_;
        tone_s3_ = tone_b3_ * vOpAmp - tone_a3_ * vTone;

        // --- 3. Coupled Level Potentiometer & Interstage Biquad (C7, R10, VR2, C8, R11, R12) ---
        // Models wiper loading by Z8 = R11 (22k) + C8 (47nF) + R12 (1M) into Q6 active emitter-follower
        const double vQ6base = lev_b0_ * vTone + lev_s1_;
        lev_s1_ = -2.0 * lev_b0_ * vTone - lev_a1_ * vQ6base + lev_s2_;
        lev_s2_ = lev_b0_ * vTone - lev_a2_ * vQ6base;

        // --- 4. Output Termination Biquad (R16 = 1k, C10 = 1 uF, R17 = 100k, rLeak, rStopper, cIn) ---
        // Direct Form II Transposed biquad representing signal voltage at the first preamp grid
        const double vOut = out_b0_ * vQ6base + out_s1_;
        out_s1_ = out_b1_ * vQ6base - out_a1_ * vOut + out_s2_;
        out_s2_ = out_b2_ * vQ6base - out_a2_ * vOut;

        // Clean mute: return 0 after filter updates to prevent frozen history on reopen
        if (level_ <= 1.0e-6f) [[unlikely]] return 0.0f;

        return static_cast<float>(vOut);
    }

private:
    void updateParameters() noexcept {
        // --- 0. Input Stage Coupling (Roland 1981 schematic sheet 2) ---
        constexpr double C1 = 47.0e-9;
        constexpr double Rin1 = 480000.0;
        c1_.setCutoff(Rin1 * C1, sampleRate_);

        constexpr double C2 = 18.0e-9;
        constexpr double R4 = 100000.0;
        c2_.setCutoff(R4 * C2, sampleRate_);

        // --- 1. Clipping Stage Components ---
        // VR1 1M A (log), as in the GGG SD-1 replica parts list ("1M log").
        rFeedback_ = 33000.0 + taper::audio(static_cast<double>(drive_)) * 1000000.0;
        clipper_.setPortResistance(static_cast<float>(rFeedback_));

        constexpr double Cz = 47.0e-9;
        constexpr double R6 = 4700.0;
        const double RCz = 1.0 / (2.0 * Cz * sampleRate_);
        twoRCz_ = 2.0 * RCz;
        invRzEq_ = 1.0 / (R6 + RCz);

        // --- 2. Joint Pre-Tone Low-Pass & Active Tone Stage ---
        {
            // VR3 20k W (EQ) taper; the network polynomials stay inside w in [0.02, 0.98].
            const double w = 0.02 + 0.96 * taper::w(static_cast<double>(tone_));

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

            tone_b0_ = (B2*K2 + B1*K + B0) * invA0;
            tone_b1_ = (-B2*K2 + B1*K + 3.0*B0) * invA0;
            tone_b2_ = (-B2*K2 - B1*K + 3.0*B0) * invA0;
            tone_b3_ = (B2*K2 - B1*K + B0) * invA0;

            tone_a1_ = (-3.0*A3*K3 - A2*K2 + A1*K + 3.0*A0) * invA0;
            tone_a2_ = (3.0*A3*K3 - A2*K2 - A1*K + 3.0*A0) * invA0;
            tone_a3_ = (-A3*K3 + A2*K2 - A1*K + A0) * invA0;
        }

        updateLevelNetwork();
        updateOutputNetwork();
    }

    void updateLevelNetwork() noexcept {
        // Authentic loaded Level potentiometer & interstage biquad
        // C7 = 1 uF, R10 = 4.7k, VR2 = 10k, C8 = 47 nF, R11 = 22k, R12 = 1M
        constexpr double C7 = 1.0e-6;
        constexpr double C8 = 47.0e-9;
        constexpr double R10 = 4700.0;
        constexpr double VR2 = 10000.0;
        constexpr double R11 = 22000.0;
        constexpr double R12 = 1000000.0;
        constexpr double R8 = R11 + R12; // 1.022 M

        const double RL = static_cast<double>(level_) * VR2;
        const double RU = R10 + (1.0 - static_cast<double>(level_)) * VR2;

        const double b2 = C7 * C8 * RL * R12;
        const double a2 = C7 * C8 * (RU * (RL + R8) + RL * R8);
        const double a1 = C7 * (RU + RL) + C8 * (RL + R8);
        constexpr double a0 = 1.0;

        const double K = 2.0 * sampleRate_;
        const double K2 = K * K;
        const double A0 = a2 * K2 + a1 * K + a0;
        const double invA0 = (std::abs(A0) > 1.0e-25) ? (1.0 / A0) : 1.0;

        lev_b0_ = (b2 * K2) * invA0;
        lev_a1_ = (-2.0 * a2 * K2 + 2.0 * a0) * invA0;
        lev_a2_ = (a2 * K2 - a1 * K + a0) * invA0;
    }

    void updateOutputNetwork() noexcept {
        // Output stage: R16 = 1k stopper, C10 = 1 uF, R17 = 100k pull-down loaded by rLeak_, rStopper_, cIn_
        constexpr double C10 = 1.0e-6;
        constexpr double R16 = 1000.0;
        constexpr double R17 = 100000.0;
        const double Rp = (R17 * static_cast<double>(rLeak_)) / (R17 + static_cast<double>(rLeak_));

        const double K = 2.0 * sampleRate_;
        const double K2 = K * K;

        if (cIn_ >= 1.0e-13f) {
            // 2nd-order grid filter (including amp grid stopper and Miller/stray capacitance)
            const double cin = static_cast<double>(cIn_);
            const double rstop = static_cast<double>(rStopper_);

            const double b1 = Rp * C10;
            const double a2 = C10 * cin * (R16 * rstop + R16 * Rp + Rp * rstop);
            const double a1 = (R16 + Rp) * C10 + (rstop + Rp) * cin;
            constexpr double a0 = 1.0;

            const double A0 = a2 * K2 + a1 * K + a0;
            const double invA0 = (std::abs(A0) > 1.0e-25) ? (1.0 / A0) : 1.0;

            out_b0_ = (b1 * K) * invA0;
            out_b1_ = 0.0;
            out_b2_ = -out_b0_;
            out_a1_ = (-2.0 * a2 * K2 + 2.0 * a0) * invA0;
            out_a2_ = (a2 * K2 - a1 * K + a0) * invA0;
        } else {
            // 1st-order highpass filter for standard resistive termination (cin ~ 0)
            const double Rout_tot = R16 + Rp;
            const double a1 = Rout_tot * C10;
            const double b1 = Rp * C10;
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
    float rLeak_ = 1000000.0f;
    float rStopper_ = 0.0f;
    float cIn_ = 0.0f;

    // Input highpass filters
    HighPass1 c1_;
    HighPass1 c2_;

    // Asymmetric 3-diode clipper (2 forward, 1 reverse 1N4148 diodes)
    wdf::DiodeClipper clipper_{2, 1};

    // Clipping stage companion parameters & states
    double rFeedback_ = 533000.0;
    double invRzEq_ = 2.0e-4;
    double twoRCz_ = 443.0;
    double sCz_ = 0.0;

    // Active Tone filter state (Direct Form II Transposed 3rd-Order)
    double tone_b0_ = 1.0;
    double tone_b1_ = 0.0;
    double tone_b2_ = 0.0;
    double tone_b3_ = 0.0;
    double tone_a1_ = 0.0;
    double tone_a2_ = 0.0;
    double tone_a3_ = 0.0;
    double tone_s1_ = 0.0;
    double tone_s2_ = 0.0;
    double tone_s3_ = 0.0;

    // Loaded Level potentiometer & interstage biquad (Direct Form II Transposed)
    double lev_b0_ = 0.0;
    double lev_a1_ = 0.0;
    double lev_a2_ = 0.0;
    double lev_s1_ = 0.0;
    double lev_s2_ = 0.0;

    // Output termination biquad (Direct Form II Transposed)
    double out_b0_ = 0.0;
    double out_b1_ = 0.0;
    double out_b2_ = 0.0;
    double out_a1_ = 0.0;
    double out_a2_ = 0.0;
    double out_s1_ = 0.0;
    double out_s2_ = 0.0;
};

} // namespace dsp::circuits::pedals
