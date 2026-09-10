#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "CathodeFollower.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Marshall JCM800 2203 Master Volume Preamp.
 * 
 * Physical topology (Referenced from LiveSPICE Marshall JCM800 2203 Preamp.schx):
 *  - V1a: High-Gain Input Stage (Ra = 100k, Rk = 2.7k || Ck = 0.68uF, Vb = 350V).
 *  - Preamp Gain Pot (1M) with 470pF / 470k Bright-Network (Treble Peaker).
 *  - V1b: "Cold Clipper" Stage (Ra = 100k, unbypassed Rk = 10k, Vb = 350V).
 *         Biased cold to produce strongly asymmetrical clipping with rich k2 even harmonics.
 *  - Interstage divider & Treble-Peaker (470k || 470pF with 470k to ground).
 *  - V2a: Gain Stage (Ra = 100k, unbypassed Rk = 820 Ohm, Vb = 350V).
 *  - V2b: 12AX7 Kathodenfolger (Cathode Follower, Rk = 100k, direct-coupled, driving Tone Stack).
 *  - Interactive Marshall FMV Tone Stack (33k slope, 470pF treble, 22nF bass, 22nF mid).
 *  - Master Volume control (1M).
 * 
 * Zero-Heap in audio path, noexcept, inline.
 */
class JCM800Preamp {
public:
    JCM800Preamp() noexcept {
        updateGainFilter();
        updateInterstageFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v1aStage_.prepare(sampleRate_);
        v1bColdClipper_.prepare(sampleRate_);
        v2aStage_.prepare(sampleRate_);
        cathodeFollower_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        updateGainFilter();
        updateInterstageFilter();
        reset();
    }

    void reset() noexcept {
        v1aStage_.reset();
        v1bColdClipper_.reset();
        v2aStage_.reset();
        cathodeFollower_.reset();
        toneStack_.reset();
        gain_s1_ = 0.0f;
        interstage_s1_ = 0.0f;
    }

    // --- Controls ---

    /**
     * @brief Set Preamp Gain [0.0 .. 1.0].
     */
    inline void setPreampGain(float gain) noexcept {
        preampGain_ = std::clamp(gain, 0.0f, 1.0f);
        updateGainFilter();
    }

    /**
     * @brief Set Master Volume [0.0 .. 1.0].
     */
    inline void setMasterVolume(float volume) noexcept {
        masterVolume_ = std::clamp(volume, 0.0f, 1.0f);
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

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V1a High-Gain Input Stage
        const float v1aOut = v1aStage_.processSample(vIn);

        // 2. Preamp Gain Potentiometer with 470pF / 470k Bright-Peaker Network
        const float vGain = gain_b0_ * v1aOut + gain_s1_;
        gain_s1_ = gain_b1_ * v1aOut - gain_a1_ * vGain;

        // 3. V1b "Cold Clipper" Stage (10 kOhm unbypassed cathode -> heavy asymmetrical clipping)
        const float v1bOut = v1bColdClipper_.processSample(vGain);

        // 4. Physical Interstage Treble-Peaker Network (470k || 470pF in series with 470k to ground, +6 dB shelf ab 720 Hz)
        const float vInterstage = interstage_b0_ * v1bOut + interstage_s1_;
        interstage_s1_ = interstage_b1_ * v1bOut - interstage_a1_ * vInterstage;

        // 5. V2a Gain Stage (820 Ohm unbypassed cathode)
        const float v2aOut = v2aStage_.processSample(vInterstage);

        // 6. V2b 12AX7 DC-coupled Cathode Follower (Grid conduction loading on V2a plate)
        const float vCfOut = cathodeFollower_.processSample(v2aOut);

        // 7. Marshall FMV Tone Stack (33k slope, 470pF treble, 22nF bass, 22nF mid)
        const float vTone = toneStack_.processSample(vCfOut);

        // 8. Master Volume Control
        return vTone * masterVolume_;
    }

    // Diagnostics / Accessors
    [[nodiscard]] const wdf::TriodeStage& getV1bColdClipper() const noexcept { return v1bColdClipper_; }
    [[nodiscard]] const CathodeFollower& getCathodeFollower() const noexcept { return cathodeFollower_; }

private:
    void updateGainFilter() noexcept {
        const double w = static_cast<double>(std::clamp(preampGain_ * preampGain_, 0.0f, 1.0f));

        if (w > 0.0001 && w < 0.999) {
            constexpr double Rp = 1000000.0;    // 1 MOhm Gain Pot
            constexpr double Cb = 470.0e-12;    // 470 pF Bright Cap

            const double tau_z = (1.0 - w) * Rp * Cb;
            const double tau_p = w * (1.0 - w) * Rp * Cb;

            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tau_p;
            const double invA0 = 1.0 / a0;

            gain_b0_ = static_cast<float>((w * (1.0 + K * tau_z)) * invA0);
            gain_b1_ = static_cast<float>((w * (1.0 - K * tau_z)) * invA0);
            gain_a1_ = static_cast<float>((1.0 - K * tau_p) * invA0);
        } else {
            gain_b0_ = static_cast<float>(w);
            gain_b1_ = 0.0f;
            gain_a1_ = 0.0f;
        }
    }

    void updateInterstageFilter() noexcept {
        constexpr double Rdiv1 = 470000.0;
        constexpr double Rdiv2 = 470000.0;
        constexpr double Cdiv = 470.0e-12;

        constexpr double tau1 = Rdiv1 * Cdiv; // 220.9 us (zero time constant: tau_z = Rdiv1 * Cdiv)
        constexpr double tau2 = ((Rdiv1 * Rdiv2) / (Rdiv1 + Rdiv2)) * Cdiv; // 110.45 us (pole time constant: tau_p = (Rdiv1 || Rdiv2) * Cdiv)

        const double K = 2.0 * sampleRate_;
        const double a0 = 2.0 * (1.0 + K * tau2);
        const double invA0 = 1.0 / a0;

        interstage_b0_ = static_cast<float>((1.0 + K * tau1) * invA0);
        interstage_b1_ = static_cast<float>((1.0 - K * tau1) * invA0);
        interstage_a1_ = static_cast<float>((1.0 - K * tau2) / (1.0 + K * tau2));
    }

    double sampleRate_ = 48000.0;
    float preampGain_ = 0.7f;
    float masterVolume_ = 0.7f;

    // Gain filter biquad/1-pole state
    float gain_b0_ = 1.0f;
    float gain_b1_ = 0.0f;
    float gain_a1_ = 0.0f;
    float gain_s1_ = 0.0f;

    // Interstage Treble-Peaker bilinear filter state
    float interstage_b0_ = 0.5f;
    float interstage_b1_ = 0.0f;
    float interstage_a1_ = 0.0f;
    float interstage_s1_ = 0.0f;

    // V1a: Ra = 100k, Rk = 2.7k, Ck = 0.68uF, Vb = 350V, Cout = 22nF
    wdf::TriodeStage v1aStage_{100000.0f, 2700.0f, 0.68e-6f, 68000.0f, 350.0f, 22.0e-9f, 1000000.0f};

    // V1b Cold Clipper: Ra = 100k, unbypassed Rk = 10k, Vb = 350V, Cout = 22nF
    wdf::TriodeStage v1bColdClipper_{100000.0f, 10000.0f, 1.0e-12f, 68000.0f, 350.0f, 22.0e-9f, 1000000.0f};

    // V2a: Ra = 100k, unbypassed Rk = 820 Ohm, Vb = 350V, Cout = 22nF
    wdf::TriodeStage v2aStage_{100000.0f, 820.0f, 1.0e-12f, 68000.0f, 350.0f, 22.0e-9f, 1000000.0f};

    // V2b Cathode Follower: Rk = 100k, Vb = 350V, Rsource = 50k
    CathodeFollower cathodeFollower_{100000.0f, 350.0f, 50000.0f, 1000.0f};

    // Marshall FMV Tone Stack (33k slope, 470pF treble, 22nF bass, 22nF mid)
    ToneStack toneStack_{ToneStackType::Marshall};
};

} // namespace dsp::circuits::preamps
