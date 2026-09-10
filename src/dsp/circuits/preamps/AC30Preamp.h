#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "CathodeFollower.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Vox AC30 Top Boost Preamp.
 * 
 * Physical topology:
 *  - V1a Brilliant Input Stage: 12AX7 (Ra = 100k, Rk = 1.5k || Ck = 25uF, Vb = 300V, Cout = 4.7nF tight bass).
 *  - 1M Gain Potentiometer with 120pF Bright-Cap (Vox Chime & Sparkle).
 *  - V2a Gain Stage: 12AX7 (Ra = 100k, unbypassed Rk = 1.5k, Vb = 300V, Cout = 22nF).
 *  - V2b 12AX7 DC-Coupled Kathodenfolger (Cathode Follower): Rk = 100k, direct-coupled,
 *    simulates grid conduction loading on V2a anode and drives the Top Boost Tone Stack.
 *  - Interactive Vox Top Boost Tone Stack (100k slope, 47pF treble, 22nF bass, 22nF mid, 10k fixed mid).
 *  - Cut Control: API pass-through and direct delegation to PowerampEL84 (where the physical differential
 *    plate-to-plate shunt filter is located), with internal fallback filter for standalone preamp testing.
 * 
 * Zero-Heap in audio path, noexcept, inline.
 */
class AC30Preamp {
public:
    AC30Preamp() noexcept {
        toneStack_.setMiddle(1.0f); // Authentic fixed 10k tail resistor in Top Boost stack
        updateGainFilter();
        updateCutFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v1aStage_.prepare(sampleRate_);
        v2aStage_.prepare(sampleRate_);
        cathodeFollower_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        toneStack_.setMiddle(1.0f);
        updateGainFilter();
        updateCutFilter();
        reset();
    }

    void reset() noexcept {
        v1aStage_.reset();
        v2aStage_.reset();
        cathodeFollower_.reset();
        toneStack_.reset();
        gain_s1_ = 0.0f;
        cut_s1_ = 0.0f;
    }

    // --- Controls ---

    /**
     * @brief Set Preamp Gain [0.0 .. 1.0].
     */
    inline void setGain(float gain) noexcept {
        gain_ = std::clamp(gain, 0.0f, 1.0f);
        updateGainFilter();
    }

    /**
     * @brief Set Vox Cut Control [0.0 .. 1.0].
     * 0.0 = Bright (no cut), 1.0 = Maximum high frequency roll-off.
     * When linked to PowerampEL84, delegates directly to poweramp.
     */
    inline void setCut(float cut) noexcept {
        cut_ = std::clamp(cut, 0.0f, 1.0f);
        updateCutFilter();
        if (linkedPoweramp_ != nullptr) {
            linkedPoweramp_->setCut(cut_);
        }
    }

    /**
     * @brief Set Treble [0.0 .. 1.0].
     */
    inline void setTreble(float treble) noexcept {
        toneStack_.setTreble(treble);
    }

    /**
     * @brief Set Bass [0.0 .. 1.0].
     */
    inline void setBass(float bass) noexcept {
        toneStack_.setBass(bass);
    }

    /**
     * @brief Link power amp for physical cut control delegation.
     */
    inline void setLinkedPoweramp(poweramps::PowerampEL84* poweramp) noexcept {
        linkedPoweramp_ = poweramp;
        cutPassthrough_ = (poweramp != nullptr);
        if (linkedPoweramp_ != nullptr) {
            linkedPoweramp_->setCut(cut_);
        }
    }

    inline void setCutPassthrough(bool passthrough) noexcept {
        cutPassthrough_ = passthrough;
    }

    [[nodiscard]] inline float getGain() const noexcept { return gain_; }
    [[nodiscard]] inline float getCut() const noexcept { return cut_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }
    [[nodiscard]] inline bool isCutPassthrough() const noexcept { return cutPassthrough_; }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V1a Input Stage (calibrated 4.7nF coupling, tight low-end)
        const float v1aOut = v1aStage_.processSample(vIn);

        // 2. Gain Potentiometer with 120pF Bright-Cap (Vox Chime & Sparkle)
        const float vGain = gain_b0_ * v1aOut + gain_s1_;
        gain_s1_ = gain_b1_ * v1aOut - gain_a1_ * vGain;

        // 3. V2a Gain Stage (unbypassed Rk = 1.5k)
        const float v2aOut = v2aStage_.processSample(vGain);

        // 4. V2b 12AX7 DC-Coupled Cathode Follower Driver
        // Grid current loading on V2a plate dynamically compresses positive excursions
        const float vCfOut = cathodeFollower_.processSample(v2aOut);

        // 5. Interactive Vox Top Boost Tone Stack (47pF treble, 22nF bass/mid, 10k fixed mid)
        const float vTone = toneStack_.processSample(vCfOut);

        // 6. Vox Cut Control:
        // When linked to PowerampEL84, cut filtering is performed in the poweramp across the
        // LTP differential plates. If running standalone without poweramp, internal filter is applied.
        if (cutPassthrough_) {
            return vTone;
        }

        const float vOut = cut_b0_ * vTone + cut_s1_;
        cut_s1_ = cut_b1_ * vTone - cut_a1_ * vOut;
        return vOut;
    }

private:
    void updateGainFilter() noexcept {
        const double w = static_cast<double>(std::clamp(gain_ * gain_, 0.0f, 1.0f));

        if (w > 0.0001 && w < 0.999) {
            constexpr double Rp = 1000000.0;    // 1 MOhm Gain Pot
            constexpr double Cb = 120.0e-12;    // 120 pF Bright Cap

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

    void updateCutFilter() noexcept {
        // Fallback filter for standalone preamp testing
        const double Rvar = static_cast<double>((1.0f - cut_) * 250000.0f + 1000.0f);
        constexpr double Rs = 50000.0;     // Tone stack effective source impedance
        constexpr double Ccut = 4.7e-9;    // 4.7 nF Cut Cap

        const double tau_num = Rvar * Ccut;
        const double tau_den = (Rs + Rvar) * Ccut;

        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tau_den;
        const double invA0 = 1.0 / a0;

        cut_b0_ = static_cast<float>((1.0 + K * tau_num) * invA0);
        cut_b1_ = static_cast<float>((1.0 - K * tau_num) * invA0);
        cut_a1_ = static_cast<float>((1.0 - K * tau_den) * invA0);
    }

    double sampleRate_ = 48000.0;
    float gain_ = 0.6f;
    float cut_ = 0.0f; // 0.0 = Wide open (brightest)
    bool cutPassthrough_ = false;

    // Gain filter with bright cap
    float gain_b0_ = 1.0f;
    float gain_b1_ = 0.0f;
    float gain_a1_ = 0.0f;
    float gain_s1_ = 0.0f;

    // Cut filter state (standalone fallback)
    float cut_b0_ = 1.0f;
    float cut_b1_ = 0.0f;
    float cut_a1_ = 0.0f;
    float cut_s1_ = 0.0f;

    // V1a: Ra = 100k, Rk = 1.5k, Ck = 25uF, Vb = 300V, Cout = 4.7nF (tight low-end)
    wdf::TriodeStage v1aStage_{100000.0f, 1500.0f, 25.0e-6f, 68000.0f, 300.0f, 4.7e-9f, 1000000.0f};

    // V2a: Ra = 100k, unbypassed Rk = 1.5k, Vb = 300V, Cout = 22nF
    wdf::TriodeStage v2aStage_{100000.0f, 1500.0f, 1.0e-12f, 68000.0f, 300.0f, 22.0e-9f, 1000000.0f};

    // V2b Cathode Follower: Rk = 100k, Vb = 300V, Rsource = 50k (V2a plate loading), Rg0 = 1000
    CathodeFollower cathodeFollower_{100000.0f, 300.0f, 50000.0f, 1000.0f};

    // Vox Top Boost Tone Stack (100k slope, 47pF treble, 22nF bass, 22nF mid, 10k fixed mid, 1M treble/bass)
    ToneStack toneStack_{ToneStackType::Vox};

    poweramps::PowerampEL84* linkedPoweramp_ = nullptr;
};

} // namespace dsp::circuits::preamps
