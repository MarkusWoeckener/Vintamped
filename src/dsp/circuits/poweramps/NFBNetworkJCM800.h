#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Authentic Marshall JCM800 Model 2203 NFB & Presence Network.
 * 
 * Primary Schematic Reference:
 *  - Marshall Amplification Ltd., 2203 STD Output Stage & PSU, Drawing 2 (24-4-81 / 19-5-88 CPV/SG).
 * 
 * Physical Circuit Topology & Component Mapping:
 *  - R22 = 100 kOhm feedback resistor from Output Transformer 4-Ohm tap to node F.
 *    Effective resistance R22_eff = R22 + R_source (OT secondary winding resistance ~0.2 Ohm).
 *  - R23 = 4.7 kOhm shunt resistor from node F to ground bus Z.
 *  - Presence Branch: Series combination of C17 = 100 nF (0.1 uF) and VR6 = 22 kOhm linear potentiometer.
 *    Wiper of VR6 is connected to ground bus Z:
 *    At presence = 0.0 (counter-clockwise): Rp = 22 kOhm (max resistance, minimal HF shunting, flat NFB).
 *    At presence = 1.0 (clockwise): Rp = 0 Ohm (wiper shorted to ground, C17 directly shunts node F).
 *    Linear taper: Rp(p) = (1.0 - p) * 22000 Ohm.
 *  - Secondary Tap Scaling:
 *    NFB is tapped from the 4-Ohm tap of the secondary winding.
 *    Relative to 8-Ohm speaker load terminal: k_tap = sqrt(4 / 8) = 1 / sqrt(2) ~ 0.70710678.
 *  - LTP Phase Inverter Node F Loading:
 *    Node F connects to tail resistor R20 = 10 kOhm and AC-coupling capacitor C15 = 0.1 uF (to V3B grid).
 *    Small-signal tail admittance Y_PI = (1 - vk/vf) / Rtail_ac ~ 4.69327e-5 S (Z_PI ~ 21.3 kOhm).
 *    Total node F conductance: G0 = G22 + G23 + Y_PI ~ 2.69699e-4 S.
 * 
 * Continuous-Time Transfer Function:
 *    H_sec(s) = k_tap * [ G22 * (1 + s * Rp * C17) ] / [ G0 + s * C17 * (1 + G0 * Rp) ]
 * 
 * Discretization:
 *    Bilinear Transform (Tustin) s = 2 * fs * (1 - z^-1) / (1 + z^-1).
 *    Implemented as Direct Form II (Transposed) 1st-order IIR filter.
 * 
 * Zero-Heap in audio path, inline, noexcept, C++20.
 */
class NFBNetworkJCM800 {
public:
    // Physical component constants per Drawing 2
    static constexpr double kR22 = 100000.0;
    static constexpr double kRsource = 0.2; // OT secondary winding DCR
    static constexpr double kR22_eff = kR22 + kRsource;
    static constexpr double kR23 = 4700.0;
    static constexpr double kC17 = 100.0e-9;
    static constexpr double kRpot = 22000.0;
    static constexpr double kTapScale = 0.7071067811865475244; // 1 / sqrt(2)
    static constexpr double kY_PI = 4.87867e-5;                // Authentic LTP loading admittance including C15/R19

    explicit NFBNetworkJCM800() noexcept {
        updateFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateFilter();
        reset();
    }

    void reset() noexcept {
        s1_ = 0.0f;
        res_s1_ = 0.0f;
        res_s2_ = 0.0f;
    }

    // --- Controls ---

    inline void setPresence(float presence) noexcept {
        presence_ = std::clamp(presence, 0.0f, 1.0f);
        updateFilter();
    }

    inline void setResonance(float resonance) noexcept {
        resonance_ = std::clamp(resonance, 0.0f, 1.0f);
        updateResonanceFilter();
    }

    /**
     * @brief Override feedback scale factor.
     * @param factor Feedback factor. Default -1.0f uses authentic schematic value (~0.02622).
     *               0.0f completely disconnects feedback (open-loop).
     */
    inline void setFeedbackFactor(float factor) noexcept {
        feedbackFactorOverride_ = factor;
        updateGainScale();
    }

    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
    [[nodiscard]] inline float getResonance() const noexcept { return resonance_; }
    [[nodiscard]] inline float getFeedbackFactor() const noexcept {
        return (feedbackFactorOverride_ >= 0.0f) ? feedbackFactorOverride_ : static_cast<float>(nominalDCGain_);
    }

    // --- Testing Mutations (Gegenproben) ---

    inline void setMutateC17ForTest(float mutatedC17) noexcept {
        mutatedC17_ = mutatedC17;
        updateFilter();
    }

    inline void setMutatePotWiringForTest(bool invertWiring) noexcept {
        mutatePotWiring_ = invertWiring;
        updateFilter();
    }

    inline void setDisconnectC17ForTest(bool disconnect) noexcept {
        disconnectC17_ = disconnect;
        updateFilter();
    }

    /**
     * @brief Process single sample through JCM800 NFB and Presence network.
     * @param vSec Instantaneous secondary voltage across speaker (Volts).
     * @param iFromPI Instantaneous return current from LTP Phase Inverter into Node F (Amperes).
     * @param backEMF Instantaneous back-EMF from speaker voice coil (Volts).
     * @return Instantaneous AC feedback voltage at node F (Volts).
     */
    [[nodiscard]] inline float processSample(float vSec, float iFromPI = 0.0f, [[maybe_unused]] float backEMF = 0.0f) noexcept {
        if (gainScale_ <= 1.0e-9f) {
            return 0.0f; // Open-loop / disconnected
        }

        // Secondary terminal voltage across speaker plus Norton equivalent voltage from PI return current
        constexpr double kTapG22 = kTapScale * (1.0 / kR22_eff);
        const float vIn = vSec + (iFromPI / static_cast<float>(kTapG22));

        // 1. Authentic JCM800 NFB & Presence filter (Direct Form II Transposed)
        const float vF = b0_ * vIn + s1_;
        s1_ = b1_ * vIn - a1_ * vF;

        // 2. Optional Resonance filter (stock 2203 has resonance_ = 0.0f -> pure wire passthrough)
        if (resonance_ > 1.0e-4f) {
            const float vRes = res_b0_ * vF + res_s1_;
            res_s1_ = res_b1_ * vF - res_a1_ * vRes + res_s2_;
            res_s2_ = res_b2_ * vF - res_a2_ * vRes;
            return vRes;
        }

        return vF;
    }

    // Accessors for analytical coefficients verification
    [[nodiscard]] inline float getB0() const noexcept { return b0_; }
    [[nodiscard]] inline float getB1() const noexcept { return b1_; }
    [[nodiscard]] inline float getA1() const noexcept { return a1_; }
    [[nodiscard]] inline double getNominalDCGain() const noexcept { return nominalDCGain_; }

private:
    void updateGainScale() noexcept {
        if (feedbackFactorOverride_ < 0.0f) {
            gainScale_ = 1.0f;
        } else if (feedbackFactorOverride_ <= 1.0e-6f) {
            gainScale_ = 0.0f;
        } else {
            gainScale_ = static_cast<float>(feedbackFactorOverride_ / nominalDCGain_);
        }
        recalcDirectFormCoeffs();
    }

    void recalcDirectFormCoeffs() noexcept {
        b0_ = static_cast<float>(beta0_unscaled_ * gainScale_);
        b1_ = static_cast<float>(beta1_unscaled_ * gainScale_);
        a1_ = static_cast<float>(alpha1_);
    }

    void updateFilter() noexcept {
        const double G22 = 1.0 / kR22_eff;
        const double G23 = 1.0 / kR23;
        // Pure passive admittance of Node F (R22 in parallel with R23, plus presence branch).
        // The LTP Phase Inverter loading and dynamic return current (including tail and C15/R19)
        // is dynamically injected via iFromPI into Node F as a Norton equivalent source.
        const double G0 = G22 + G23;
        nominalDCGain_ = kTapScale * (G22 / G0); // ~0.031742

        const double c17 = (mutatedC17_ > 0.0) ? mutatedC17_ : kC17;

        double Rp = 0.0;
        if (mutatePotWiring_) {
            Rp = static_cast<double>(presence_) * kRpot; // Inverted wiring
        } else {
            Rp = (1.0 - static_cast<double>(presence_)) * kRpot; // Authentic CCW=max, CW=0
        }

        double b0 = G22;
        double b1 = disconnectC17_ ? 0.0 : (G22 * Rp * c17);
        double a0 = G0;
        double a1 = disconnectC17_ ? 0.0 : (c17 * (1.0 + G0 * Rp));

        // Bilinear transform: s = K * (1 - z^-1) / (1 + z^-1)
        const double K = 2.0 * sampleRate_;
        const double B0 = b0 + b1 * K;
        const double B1 = b0 - b1 * K;
        const double A0 = a0 + a1 * K;
        const double A1 = a0 - a1 * K;

        const double invA0 = 1.0 / A0;
        beta0_unscaled_ = kTapScale * (B0 * invA0);
        beta1_unscaled_ = kTapScale * (B1 * invA0);
        alpha1_ = A1 * invA0;

        updateGainScale();
        updateResonanceFilter();
    }

    void updateResonanceFilter() noexcept {
        if (resonance_ <= 1.0e-4f) {
            return;
        }
        // Stock 2203 has no resonance. For rigs or user settings with resonance > 0:
        // 2nd-order notch/low-shelf in NFB path around 85 Hz (speaker resonance)
        const double f0 = 85.0;
        const double gainDb = -10.0 * static_cast<double>(resonance_);
        const double A = std::pow(10.0, gainDb / 40.0);
        const double w0 = 2.0 * std::numbers::pi * f0 / sampleRate_;
        const double alpha = std::sin(w0) / (2.0 * 1.5); // Q ~ 1.5
        const double cosW = std::cos(w0);

        const double b0_raw = 1.0 + alpha * A;
        const double b1_raw = -2.0 * cosW;
        const double b2_raw = 1.0 - alpha * A;

        const double a0_raw = 1.0 + alpha / A;
        const double a1_raw = -2.0 * cosW;
        const double a2_raw = 1.0 - alpha / A;

        const double invA0 = 1.0 / a0_raw;

        res_b0_ = static_cast<float>(b0_raw * invA0);
        res_b1_ = static_cast<float>(b1_raw * invA0);
        res_b2_ = static_cast<float>(b2_raw * invA0);
        res_a1_ = static_cast<float>(a1_raw * invA0);
        res_a2_ = static_cast<float>(a2_raw * invA0);
    }

    double sampleRate_ = 48000.0;
    float presence_ = 0.5f;
    float resonance_ = 0.0f;
    float feedbackFactorOverride_ = -1.0f;
    float gainScale_ = 1.0f;

    double nominalDCGain_ = 0.026218;
    double beta0_unscaled_ = 0.0;
    double beta1_unscaled_ = 0.0;
    double alpha1_ = 0.0;

    float b0_ = 0.0f;
    float b1_ = 0.0f;
    float a1_ = 0.0f;
    float s1_ = 0.0f;

    float res_b0_ = 1.0f;
    float res_b1_ = 0.0f;
    float res_b2_ = 0.0f;
    float res_a1_ = 0.0f;
    float res_a2_ = 0.0f;
    float res_s1_ = 0.0f;
    float res_s2_ = 0.0f;

    // Test mutation state
    double mutatedC17_ = -1.0;
    bool mutatePotWiring_ = false;
    bool disconnectC17_ = false;
};

} // namespace dsp::circuits::poweramps
