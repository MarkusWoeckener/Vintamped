#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "CathodeFollower.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Marshall JTM45 / 1962 Bluesbreaker Preamp.
 * 
 * Physical topology:
 *  - V1 Input stage:
 *      * Bright Channel: Rk = 2.7 kOhm || Ck = 0.68 uF + 100pF Bright Cap across Gain pot
 *      * Normal Channel: Rk = 820 Ohm || Ck = 250 uF (warm, fat, full-bandwidth)
 *      * Ra = 100 kOhm, Vb = 320V.
 *  - 1 MOhm Gain / Loudness Potentiometer.
 *  - V2a Gain Stage: Ra = 100 kOhm, Rk = 820 Ohm (unbypassed), Vb = 320V.
 *  - V2b Kathodenfolger (Cathode Follower): Rk = 100 kOhm, direct-coupled, driving Tone Stack.
 *  - Interactive 3-band Marshall FMV Tone Stack (33k slope, 470pF treble, 22nF bass, 22nF mid).
 *  - Output Master Volume potentiometer.
 * 
 * Zero-Heap in audio path, noexcept, inline.
 */
class BluesbreakerPreamp {
public:
    BluesbreakerPreamp() noexcept {
        updateChannelConfig();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v1Stage_.prepare(sampleRate_);
        v2aStage_.prepare(sampleRate_);
        cathodeFollower_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        updateChannelConfig();
        reset();
    }

    void reset() noexcept {
        v1Stage_.reset();
        v2aStage_.reset();
        cathodeFollower_.reset();
        toneStack_.reset();
        gain_s1_ = 0.0f;
    }

    // --- Controls ---

    /**
     * @brief Set Preamp Gain / Loudness [0.0 .. 1.0].
     */
    inline void setGain(float gain) noexcept {
        gain_ = std::clamp(gain, 0.0f, 1.0f);
        updateChannelConfig();
    }

    /**
     * @brief Set Master / Output Volume [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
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
     * @brief Select Bright channel (true) or Normal channel (false).
     */
    inline void setBrightChannel(bool bright) noexcept {
        brightChannel_ = bright;
        updateChannelConfig();
    }

    [[nodiscard]] inline float getGain() const noexcept { return gain_; }
    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getMiddle() const noexcept { return toneStack_.getMiddle(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }
    [[nodiscard]] inline bool isBrightChannel() const noexcept { return brightChannel_; }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V1 Input Preamp Stage
        const float v1Out = v1Stage_.processSample(vIn);

        // 2. Gain Potentiometer (with Bright-Cap in Bright Channel)
        const float vGain = gain_b0_ * v1Out + gain_s1_;
        gain_s1_ = gain_b1_ * v1Out - gain_a1_ * vGain;

        // 3. V2a Intermediate Gain Stage
        const float v2aOut = v2aStage_.processSample(vGain);

        // 4. V2b 12AX7 Cathode Follower (Low-Z driver with grid conduction dynamics)
        const float vCfOut = cathodeFollower_.processSample(v2aOut);

        // 5. Interactive Marshall FMV Tone Stack
        const float vTone = toneStack_.processSample(vCfOut);

        // 6. Master Volume Control
        return vTone * volume_;
    }

private:
    void updateChannelConfig() noexcept {
        const double w_raw = static_cast<double>(std::clamp(gain_ * gain_, 0.0001f, 1.0f));
        const double w = w_raw + 0.05 * (1.0 - w_raw);

        if (brightChannel_) {
            // Bright/Lead: Rk = 2.7k, Ck = 0.68uF (boosts treble, cuts sub-bass below 100Hz)
            v1Stage_.setCathodeResistor(2700.0f);
            v1Stage_.setCathodeCapacitor(0.68e-6f);

            // Bright Cap 100pF across Gain Pot
            if (w_raw < 0.999) {
                constexpr double Rp = 1000000.0;
                constexpr double Cb = 100.0e-12;
                const double tau_z = (1.0 - w_raw) * Rp * Cb;
                const double tau_p = w * (1.0 - w_raw) * Rp * Cb;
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
        } else {
            // Normal: Rk = 820 Ohm, Ck = 250uF (warm, fat, full-range)
            v1Stage_.setCathodeResistor(820.0f);
            v1Stage_.setCathodeCapacitor(250.0e-6f);

            gain_b0_ = static_cast<float>(w);
            gain_b1_ = 0.0f;
            gain_a1_ = 0.0f;
        }
    }

    double sampleRate_ = 48000.0;
    float gain_ = 0.7f;
    float volume_ = 1.0f;
    bool brightChannel_ = true;

    // Gain filter state
    float gain_b0_ = 1.0f;
    float gain_b1_ = 0.0f;
    float gain_a1_ = 0.0f;
    float gain_s1_ = 0.0f;

    // V1: 100k plate, 320V B+, 22nF coupling cap
    wdf::TriodeStage v1Stage_{100000.0f, 2700.0f, 0.68e-6f, 68000.0f, 320.0f, 22.0e-9f, 1000000.0f};

    // V2a: 100k plate, 820 Ohm unbypassed cathode, 300V B+
    wdf::TriodeStage v2aStage_{100000.0f, 820.0f, 1.0e-12f, 68000.0f, 300.0f, 22.0e-9f, 1000000.0f};

    // V2b: 100k Cathode Follower, 300V B+
    CathodeFollower cathodeFollower_{100000.0f, 300.0f, 50000.0f, 1000.0f};

    // Passive JTM45 / Bluesbreaker Tone Stack (56k slope, 250pF treble, 22nF bass, 22nF mid)
    ToneStack toneStack_{ToneStackType::Bluesbreaker};
};

} // namespace dsp::circuits::preamps
