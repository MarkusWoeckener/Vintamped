#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Marshall JCM800 2203 Master Volume Preamp.
 * 
 * Physical topology (Referenced from Marshall JCM800 Model 2203 schematic):
 *  - V1a: High-Gain Input Stage (Ra = 100k, Rk = 2.7k || Ck = 0.68uF, Vb = 350V, Cout = 22nF).
 *  - Pre-Gain Treble Peaker: 470k || 470pF in series with 1M Pre-Amp Gain Pot.
 *  - 1M Pre-Amp Gain Potentiometer with 1000pF Bright-Cap.
 *  - V1b: "Cold Clipper" Stage (Ra = 100k, unbypassed Rk = 10k, Vb = 350V).
 *         Biased cold to produce strongly asymmetrical clipping with rich k2 even harmonics.
 *  - Interstage divider & Treble-Peaker (470k || 470pF with 470k to ground, +6 dB treble shelf).
 *  - V2a: Gain Stage (Ra = 100k, unbypassed Rk = 820 Ohm, Vb = 350V).
 *  - V2b: 12AX7 Galvanic DC-coupled Cathode Follower (Rk = 100k, Vb = 350V):
 *         Grid connected directly to V2a plate (~200V DC).
 *         Physical grid conduction compression: when V2a plate swings positive (Vg > Vk),
 *         V2b draws grid current Ig through V2a Ra (100k), compressing the positive peak.
 *  - Interactive Marshall FMV Tone Stack (33k slope, 470pF treble, 22nF bass, 22nF mid).
 *  - Master Volume control (1M).
 * 
 * Zero-Heap in audio path, noexcept, inline, C++20.
 */
class BritLeadPreamp {
public:
    BritLeadPreamp() noexcept {
        updatePrePeakerFilter();
        updateGainFilter();
        updateInterstageFilter();
        updateMasterVolume();
        computeV2OperatingPoint();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v1aStage_.prepare(sampleRate_);
        v1bColdClipper_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        updatePrePeakerFilter();
        updateGainFilter();
        updateInterstageFilter();
        updateMasterVolume();
        reset();
    }

    void reset() noexcept {
        v1aStage_.reset();
        v1bColdClipper_.reset();
        toneStack_.reset();
        gain_s1_ = 0.0f;
        gain_s2_ = 0.0f;
        interstage_s1_ = 0.0f;
        computeV2OperatingPoint();
    }

    // --- Controls ---

    /**
     * @brief Set Preamp Gain [0.0 .. 1.0].
     */
    inline void setPreampGain(float gain) noexcept {
        const float clamped = std::clamp(gain, 0.0f, 1.0f);
        if (preampGain_ == clamped) return;
        preampGain_ = clamped;
        updateGainFilter();
    }

    /**
     * @brief Set Master Volume [0.0 .. 1.0].
     * Models authentic 1M Audio Log potentiometer (VR2 1M LOG).
     */
    inline void setMasterVolume(float volume) noexcept {
        const float clamped = std::clamp(volume, 0.0f, 1.0f);
        if (masterVolume_ == clamped) return;
        masterVolume_ = clamped;
        updateMasterVolume();
    }

    /**
     * @brief Set Treble [0.0 .. 1.0].
     */
    inline void setTreble(float treble) noexcept {
        toneStack_.setTreble(treble);
    }

    /**
     * @brief Set Middle [0.0 .. 1.0].
     */
    inline void setMiddle(float middle) noexcept {
        toneStack_.setMiddle(middle);
    }

    /**
     * @brief Set Bass [0.0 .. 1.0].
     */
    inline void setBass(float bass) noexcept {
        toneStack_.setBass(bass);
    }

    [[nodiscard]] inline float getPreampGain() const noexcept { return preampGain_; }
    [[nodiscard]] inline float getMasterVolume() const noexcept { return masterVolume_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getMiddle() const noexcept { return toneStack_.getMiddle(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }

    // Diagnostic getters
    [[nodiscard]] inline float getV2aPlateVoltage() const noexcept { return vp2a_; }
    [[nodiscard]] inline float getV2bCathodeVoltage() const noexcept { return vk2b_; }
    [[nodiscard]] inline float getV2bGridCurrent() const noexcept { return ig2b_; }
    [[nodiscard]] const wdf::TriodeStage& getV1bColdClipper() const noexcept { return v1bColdClipper_; }

    // Test accessors and public coefficients for direct filter inspection & verification
    float gain_b0_ = 1.0f;
    float gain_b1_ = 0.0f;
    float gain_b2_ = 0.0f;
    float gain_a1_ = 0.0f;
    float gain_a2_ = 0.0f;
    float interstage_b0_ = 0.5f;
    float interstage_b1_ = 0.0f;
    float interstage_a1_ = 0.0f;

    [[nodiscard]] inline float getGainB0() const noexcept { return gain_b0_; }
    [[nodiscard]] inline float getGainB1() const noexcept { return gain_b1_; }
    [[nodiscard]] inline float getGainB2() const noexcept { return gain_b2_; }
    [[nodiscard]] inline float getGainA1() const noexcept { return gain_a1_; }
    [[nodiscard]] inline float getGainA2() const noexcept { return gain_a2_; }
    [[nodiscard]] inline float getInterstageB0() const noexcept { return interstage_b0_; }
    [[nodiscard]] inline float getInterstageB1() const noexcept { return interstage_b1_; }
    [[nodiscard]] inline float getInterstageA1() const noexcept { return interstage_a1_; }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V1a High-Gain Input Stage
        const float v1aOut = v1aStage_.processSample(vIn);

        // 2 & 3. Joint Input Treble-Peaker & Preamp Gain Network (470k || 470pF in series with 1M pot || 1000pF bright cap)
        // Discretized jointly via Bilinear Transform to account for dynamic impedance loading
        const float vGain = gain_b0_ * v1aOut + gain_s1_;
        gain_s1_ = gain_b1_ * v1aOut - gain_a1_ * vGain + gain_s2_;
        gain_s2_ = gain_b2_ * v1aOut - gain_a2_ * vGain;

        // 4. V1b "Cold Clipper" Stage (10 kOhm unbypassed cathode -> heavy asymmetrical clipping)
        const float v1bOut = v1bColdClipper_.processSample(vGain);

        // 5. Physical Interstage Treble-Peaker Network (470k || 470pF with 470k to ground, +6 dB shelf ab 720 Hz)
        const float vInterstage = interstage_b0_ * v1bOut + interstage_s1_;
        interstage_s1_ = interstage_b1_ * v1bOut - interstage_a1_ * vInterstage;

        // 6. V2a Gain Stage direct-coupled to V2b Cathode Follower with physical grid conduction loading
        const float vToneIn = processV2Pair(vInterstage);

        // 7. Marshall FMV Tone Stack (33k slope, 470pF treble, 22nF bass, 22nF mid)
        const float vTone = toneStack_.processSample(vToneIn);

        // 8. Master Volume Control (VR2 1M Audio Log pot)
        return vTone * masterScale_;
    }

private:
    void updatePrePeakerFilter() noexcept {}

    void updateGainFilter() noexcept {
        // Taper: Continuous smooth quadratic approximation w = gain^2 of the 1M Audio Log pot (VR1).
        // Mute clamp: When w <= 1.0e-4 (preampGain <= 0.01 / 1% rotation), wiper is grounded,
        // clamping all biquad coefficients to 0 for an exact clean mute.
        const double w = static_cast<double>(std::clamp(preampGain_ * preampGain_, 0.0f, 1.0f));

        if (w > 0.0001) {
            constexpr double Rs = 470000.0;    // 470k Treble Peaker Resistor (R5)
            constexpr double Cs = 470.0e-12;   // 470pF Treble Peaker Capacitor (C4)
            constexpr double Rp = 1000000.0;   // 1M Pre-Amp Gain Potentiometer (VR1)
            constexpr double Cb = 1000.0e-12;  // 1000pF Bright Cap (C3)

            const double tau_s = Rs * Cs;
            const double tau_u = (1.0 - w) * Rp * Cb;

            const double B2 = w * Rp * tau_s * tau_u;
            const double B1 = w * Rp * (tau_s + tau_u);
            const double B0 = w * Rp;

            const double A2 = w * Rp * tau_s * tau_u;
            const double A1 = Rs * tau_u + Rp * tau_s + w * Rp * tau_u;
            const double A0 = Rs + Rp;

            const double K = 2.0 * sampleRate_;
            const double K2 = K * K;

            const double a0_raw = A2 * K2 + A1 * K + A0;
            const double invA0 = (std::abs(a0_raw) > 1.0e-15) ? (1.0 / a0_raw) : 1.0;

            gain_b0_ = static_cast<float>((B2 * K2 + B1 * K + B0) * invA0);
            gain_b1_ = static_cast<float>((-2.0 * B2 * K2 + 2.0 * B0) * invA0);
            gain_b2_ = static_cast<float>((B2 * K2 - B1 * K + B0) * invA0);

            gain_a1_ = static_cast<float>((-2.0 * A2 * K2 + 2.0 * A0) * invA0);
            gain_a2_ = static_cast<float>((A2 * K2 - A1 * K + A0) * invA0);
        } else {
            gain_b0_ = 0.0f;
            gain_b1_ = 0.0f;
            gain_b2_ = 0.0f;
            gain_a1_ = 0.0f;
            gain_a2_ = 0.0f;
        }
    }

    void updateInterstageFilter() noexcept {
        constexpr double Rdiv1 = 470000.0; // R10 (470k)
        constexpr double Rdiv2 = 470000.0; // R11 (470k to ground)
        constexpr double Cdiv = 470.0e-12; // C8 (470pF)

        constexpr double tau1 = Rdiv1 * Cdiv; // 220.9 us (zero time constant: tau_z = Rdiv1 * Cdiv)
        constexpr double tau2 = ((Rdiv1 * Rdiv2) / (Rdiv1 + Rdiv2)) * Cdiv; // 110.45 us (pole time constant: tau_p = (Rdiv1 || Rdiv2) * Cdiv)

        const double K = 2.0 * sampleRate_;
        const double a0 = 2.0 * (1.0 + K * tau2);
        const double invA0 = 1.0 / a0;

        interstage_b0_ = static_cast<float>((1.0 + K * tau1) * invA0);
        interstage_b1_ = static_cast<float>((1.0 - K * tau1) * invA0);
        interstage_a1_ = static_cast<float>((1.0 - K * tau2) / (1.0 + K * tau2));
    }

    void updateMasterVolume() noexcept {
        if (masterVolume_ <= 1.0e-6f) {
            masterScale_ = 0.0f;
        } else {
            // Taper: Smooth quadratic approximation w = vol * (0.2 + 0.8 * vol)
            // of the authentic 1M Audio Log potentiometer (VR2 1M LOG).
            masterScale_ = masterVolume_ * (0.2f + 0.8f * masterVolume_);
        }
    }

    /**
     * @brief Compute quiescent operating point for direct-coupled V2a plate - V2b grid pair.
     */
    void computeV2OperatingPoint() noexcept {
        float vk2a = 1.0f;
        float vp2a = 200.0f;
        float vk2b = 202.0f;

        constexpr float Ra = 100000.0f;
        constexpr float Rk2a = 820.0f;
        constexpr float Rk2b = 100000.0f;
        constexpr float Vb = 350.0f;
        constexpr float Rg0 = 1000.0f;

        for (int iter = 0; iter < 16; ++iter) {
            const float vgk2a = -vk2a;
            const float vpk2a = vp2a - vk2a;
            float ia2a = 0.0f, gm2a = 0.0f, gp2a = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2a, vpk2a, ia2a, gm2a, gp2a);
            const float ig2a = wdf::Triode2DLUT::computeGridCurrent(vgk2a, Rg0);
            const float gg2a = wdf::Triode2DLUT::computeGridConductance(vgk2a, Rg0);

            const float vgk2b = vp2a - vk2b;
            const float vpk2b = Vb - vk2b;
            float ia2b = 0.0f, gm2b = 0.0f, gp2b = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2b, vpk2b, ia2b, gm2b, gp2b);
            const float ig2b = wdf::Triode2DLUT::computeGridCurrent(vgk2b, Rg0);
            const float gg2b = wdf::Triode2DLUT::computeGridConductance(vgk2b, Rg0);

            const float F1 = vk2a - Rk2a * (ia2a + ig2a);
            const float F2 = vp2a - (Vb - Ra * (ia2a + ig2b));
            const float F3 = vk2b - Rk2b * (ia2b + ig2b);

            const float J11 = 1.0f + Rk2a * (gm2a + gp2a + gg2a);
            const float J12 = -Rk2a * gp2a;
            const float J21 = -Ra * (gm2a + gp2a);
            const float J22 = 1.0f + Ra * (gp2a + gg2b);
            const float J23 = -Ra * gg2b;
            const float J32 = -Rk2b * (gm2b + gg2b);
            const float J33 = 1.0f + Rk2b * (gm2b + gp2b + gg2b);

            const float invJ11 = 1.0f / J11;
            const float A = J22 - J21 * J12 * invJ11;
            const float B = J23;
            const float C = J32;
            const float D = J33;

            const float rhs2 = -F2 + (J21 * invJ11) * F1;
            const float rhs3 = -F3;

            const float det = A * D - B * C;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            const float dvp2a = (rhs2 * D - B * rhs3) * invDet;
            const float dvk2b = (A * rhs3 - rhs2 * C) * invDet;
            const float dvk2a = (-F1 - J12 * dvp2a) * invJ11;

            vk2a += std::clamp(dvk2a, -5.0f, 5.0f);
            vp2a += std::clamp(dvp2a, -25.0f, 25.0f);
            vk2b += std::clamp(dvk2b, -25.0f, 25.0f);

            if (std::abs(dvk2b) < 1.0e-6f && std::abs(dvp2a) < 1.0e-6f) break;
        }

        vk2a_ = vk2a;
        vp2a_ = vp2a;
        vk2b_ = vk2b;
        vk2b0_ = vk2b;
        ig2b_ = 0.0f;
    }

    /**
     * @brief Process V2a Gain Stage direct-coupled to V2b Cathode Follower.
     * Large positive V2a excursions cause V2b grid conduction (Ig > 0),
     * pulling current through V2a Ra (100k) and strongly compressing the positive peak.
     */
    [[nodiscard]] inline float processV2Pair(float vIn) noexcept {
        float vk2a = vk2a_;
        float vp2a = vp2a_;
        float vk2b = vk2b_;

        constexpr float Ra = 100000.0f;
        constexpr float Rk2a = 820.0f;
        constexpr float Rk2b = 100000.0f;
        constexpr float Vb = 350.0f;
        constexpr float Rg0 = 1000.0f;

        float ig2bFinal = 0.0f;

        for (int iter = 0; iter < 4; ++iter) {
            const float vgk2a = vIn - vk2a;
            const float vpk2a = vp2a - vk2a;
            float ia2a = 0.0f, gm2a = 0.0f, gp2a = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2a, vpk2a, ia2a, gm2a, gp2a);
            const float ig2a = wdf::Triode2DLUT::computeGridCurrent(vgk2a, Rg0);
            const float gg2a = wdf::Triode2DLUT::computeGridConductance(vgk2a, Rg0);

            const float vgk2b = vp2a - vk2b;
            const float vpk2b = Vb - vk2b;
            float ia2b = 0.0f, gm2b = 0.0f, gp2b = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2b, vpk2b, ia2b, gm2b, gp2b);
            const float ig2b = wdf::Triode2DLUT::computeGridCurrent(vgk2b, Rg0);
            const float gg2b = wdf::Triode2DLUT::computeGridConductance(vgk2b, Rg0);
            ig2bFinal = ig2b;

            const float F1 = vk2a - Rk2a * (ia2a + ig2a);
            const float F2 = vp2a - (Vb - Ra * (ia2a + ig2b));
            const float F3 = vk2b - Rk2b * (ia2b + ig2b);

            // At least one Newton correction per sample (see TriodeStage):
            // accepting the warm start on the loose residual test makes the
            // V2a/V2b solution stick and adds history-dependent noise.
            if (iter > 0 && std::abs(F1) < 1.0e-3f && std::abs(F2) < 1.0e-2f && std::abs(F3) < 1.0e-2f) break;

            const float J11 = 1.0f + Rk2a * (gm2a + gp2a + gg2a);
            const float J12 = -Rk2a * gp2a;
            const float J21 = -Ra * (gm2a + gp2a);
            const float J22 = 1.0f + Ra * (gp2a + gg2b);
            const float J23 = -Ra * gg2b;
            const float J32 = -Rk2b * (gm2b + gg2b);
            const float J33 = 1.0f + Rk2b * (gm2b + gp2b + gg2b);

            const float invJ11 = 1.0f / J11;
            const float A = J22 - J21 * J12 * invJ11;
            const float B = J23;
            const float C = J32;
            const float D = J33;

            const float rhs2 = -F2 + (J21 * invJ11) * F1;
            const float rhs3 = -F3;

            const float det = A * D - B * C;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            const float dvp2a = (rhs2 * D - B * rhs3) * invDet;
            const float dvk2b = (A * rhs3 - rhs2 * C) * invDet;
            const float dvk2a = (-F1 - J12 * dvp2a) * invJ11;

            vk2a += std::clamp(dvk2a, -5.0f, 5.0f);
            vp2a += std::clamp(dvp2a, -25.0f, 25.0f);
            vk2b += std::clamp(dvk2b, -25.0f, 25.0f);

            if (std::abs(dvk2b) < 1.0e-4f && std::abs(dvp2a) < 1.0e-4f) break;
        }

        vk2a_ = vk2a;
        vp2a_ = vp2a;
        vk2b_ = vk2b;
        ig2b_ = ig2bFinal;

        // AC audio drive into Marshall FMV Tone Stack
        return vk2b - vk2b0_;
    }

    double sampleRate_ = 48000.0;
    float preampGain_ = 0.7f;
    float masterVolume_ = 0.8f;
    float masterScale_ = 0.672f;

    // Filter state delay registers
    float gain_s1_ = 0.0f;
    float gain_s2_ = 0.0f;
    float interstage_s1_ = 0.0f;

    // Real-time Load Approximations:
    // In TriodeStage, next-stage DC/AC loads (RL = 1.47M for V1a, RL = 940k for V1b) are modeled in
    // the linear output AC coupling highpass filter: H(s) = s*RL*Cout / (1 + s*((Ra || rp) + RL)*Cout),
    // rather than feeding dynamic frequency-dependent peaker/pot loading back into the 2D non-linear tube solver.
    // V1a: Ra = 100k, Rk = 2.7k, Ck = 0.68uF, Rg = 68k (authentic 2203 R1 single input resistor), Vb = 350V, Cout = 22nF, RL = 1.47M (R5 470k + VR1 1M)
    wdf::TriodeStage v1aStage_{100000.0f, 2700.0f, 0.68e-6f, 68000.0f, 350.0f, 22.0e-9f, 1470000.0f};

    // V1b Cold Clipper: Ra = 100k, unbypassed Rk = 10k, Rg = 0 (Gain wiper connects directly to pin 7), Vb = 350V, Cout = 22nF, RL = 940k (R10 470k + R11 470k)
    wdf::TriodeStage v1bColdClipper_{100000.0f, 10000.0f, 1.0e-12f, 0.0f, 350.0f, 22.0e-9f, 940000.0f};

    // Shared 12AX7 2D LUT for V2a/V2b direct coupled solver
    wdf::Triode2DLUT lut_{wdf::TriodeKorenParameters{}};

    // Dynamic states for V2a-V2b pair
    float vk2a_ = 1.0f;
    float vp2a_ = 200.0f;
    float vk2b_ = 202.0f;
    float vk2b0_ = 202.0f;
    float ig2b_ = 0.0f;

    // Marshall FMV Tone Stack (33k slope, 470pF treble, 22nF bass, 22nF mid, 220k treble pot, 22k mid pot per 24-4-81 SG)
    ToneStack toneStack_{ToneStackType::BritLead};
};

} // namespace dsp::circuits::preamps
