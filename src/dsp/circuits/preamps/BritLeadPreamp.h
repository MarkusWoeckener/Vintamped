#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Brit Lead '81 master volume preamp (after the Marshall JCM800 2203/2204).
 *
 * Sources: Marshall "JCM800 Lead Series 50W & 100W Preamp Circuit Diagram", drawing 1,
 * 24-4-81 SG (master volume section), and "2203 STD Preamp" / "2204 STD Preamp",
 * issue 4, 19-5-88 (same values; the designators below are the 1988 ones).
 * The component table is in docs/brit-lead-preamp.md.
 *
 *  - Input jacks: High J1 (R2 1M to ground, R3 68k grid stopper) feeds the first stage.
 *    Low J2 bypasses the first stage: its tip goes straight to the R5/C4 node, and its
 *    switch contact, which carries C3 (first-stage output) to that node, opens when a
 *    plug is in the Low jack.
 *  - First stage (V1a in the 1988 drawing): R4 100k, R1 2k7 || C1 0.68u, C3 22n.
 *  - R5 470k || C4 470p in series with VR1 1M log (Preamp Volume), C5 1n bright cap
 *    from the top of VR1 to its wiper.
 *  - Cold clipper (V1b): R7 100k, unbypassed R6 10k, grid on the VR1 wiper, C7 22n.
 *  - Interstage: R10 470k || C8 470p, R11 470k to ground.
 *  - V2a: R12 100k, unbypassed R9 820R, plate DC-coupled to the V2b grid.
 *  - V2b cathode follower: R13 100k; V2b grid current loads the V2a plate.
 *  - Tone stack: R15 33k, C10 470p, VR3 220k lin (Treble), C11 22n, VR5 1M log (Bass),
 *    C12 22n, VR4 22k lin (Middle).
 *  - VR2 1M log Master Volume on the treble wiper (link R14).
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

    /**
     * @brief Input jack: false = High (J1, through the first stage), true = Low (J2).
     * Low feeds the R5/C4 node directly and opens the J2 switch contact, so the first
     * stage is disconnected. Its state is reset when High is selected again.
     */
    inline void setLowInput(bool low) noexcept {
        if (low == lowInput_) return;
        lowInput_ = low;
        if (!low) v1aStage_.reset();
    }
    [[nodiscard]] inline bool isLowInput() const noexcept { return lowInput_; }

    /**
     * @brief Preamp supply nodes (DC voltage table of the 1981 drawing, master volume columns):
     * node 5 (R4/R7, first stage and cold clipper) and node 6 (R12 and the V2b plate).
     * 2204: 256 V / 264 V, 2203: 280 V / 290 V. A change re-solves the operating points
     * and resets the preamp (it follows the MODEL switch, not the signal).
     */
    inline void setSupplyVoltages(float v1Node, float v2Node) noexcept {
        if (v1Node == vbV1_ && v2Node == vbV2_) return;
        vbV1_ = v1Node;
        vbV2_ = v2Node;
        v1aStage_.setSupplyVoltage(vbV1_);
        v1bColdClipper_.setSupplyVoltage(vbV1_);
        reset();
    }
    [[nodiscard]] inline float getV1SupplyVoltage() const noexcept { return vbV1_; }
    [[nodiscard]] inline float getV2SupplyVoltage() const noexcept { return vbV2_; }
    static constexpr float kV1Node2204 = 256.0f, kV2Node2204 = 264.0f;
    static constexpr float kV1Node2203 = 280.0f, kV2Node2203 = 290.0f;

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
    [[nodiscard]] const wdf::TriodeStage& getFirstStage() const noexcept { return v1aStage_; }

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
        // 1. High jack: first stage (R3 68k, R4 100k, R1 2k7 || C1 0.68u, C3 22n).
        //    Low jack: straight onto the R5/C4 node; the first stage is cut off by J2.
        const float v1aOut = lowInput_ ? vIn : v1aStage_.processSample(vIn);

        // 2 & 3. Joint Input Treble-Peaker & Preamp Gain Network (R5 470k || C4 470p in series with VR1 1M, C5 1n bright cap)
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
            constexpr double Cb = 1000.0e-12;  // 1n Bright Cap (C5)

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
        const float Vb = vbV2_;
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
        const float Vb = vbV2_;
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
    bool lowInput_ = false;
    // Supply nodes 5 (first stage, cold clipper) and 6 (V2a, V2b); 2204 values by default.
    float vbV1_ = kV1Node2204;
    float vbV2_ = kV2Node2204;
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
    // V1a: Ra = 100k, Rk = 2.7k, Ck = 0.68uF, Rg = R3 68k (High jack grid stopper), Vb = node 5, Cout = 22nF, RL = 1.47M (R5 470k + VR1 1M)
    wdf::TriodeStage v1aStage_{100000.0f, 2700.0f, 0.68e-6f, 68000.0f, kV1Node2204, 22.0e-9f, 1470000.0f};

    // V1b Cold Clipper: Ra = 100k, unbypassed Rk = 10k, Rg = 0 (Gain wiper connects directly to pin 7), Vb = node 5, Cout = 22nF, RL = 940k (R10 470k + R11 470k)
    wdf::TriodeStage v1bColdClipper_{100000.0f, 10000.0f, 1.0e-12f, 0.0f, kV1Node2204, 22.0e-9f, 940000.0f};

    // Shared 12AX7 2D LUT for V2a/V2b direct coupled solver
    wdf::Triode2DLUT lut_{wdf::TriodeKorenParameters{}};

    // Dynamic states for V2a-V2b pair
    float vk2a_ = 1.0f;
    float vp2a_ = 200.0f;
    float vk2b_ = 202.0f;
    float vk2b0_ = 202.0f;
    float ig2b_ = 0.0f;

    // FMV tone stack: R15 33k, C10 470p, VR3 220k Treble, C11 22n, VR5 1M Bass, C12 22n, VR4 22k Middle
    ToneStack toneStack_{ToneStackType::BritLead};
};

} // namespace dsp::circuits::preamps
