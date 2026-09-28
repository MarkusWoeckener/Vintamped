#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace dsp::circuits::preamps {

/**
 * @brief Frequency-dependent shelving filter modeling the AB763 dry mixer branch
 * (3.3M resistor in parallel with 10pF capacitor loaded by 220k grid leak to ground).
 */
class DryMixShelvingFilter {
public:
    void prepare(double sampleRate) noexcept {
        constexpr double Rdry = 3.3e6, Cdry = 10.0e-12, Rleak = 220.0e3;
        const double K = 2.0 * sampleRate;
        const double num_s1 = Rdry * Cdry, num_s0 = 1.0;
        const double den_s1 = Rdry * Cdry * (Rleak / (Rleak + Rdry)), den_s0 = 1.0;
        const double dcGain = Rleak / (Rleak + Rdry);
        const double a0 = den_s0 + K * den_s1;
        b0_ = static_cast<float>(dcGain * (num_s0 + K * num_s1) / a0);
        b1_ = static_cast<float>(dcGain * (num_s0 - K * num_s1) / a0);
        a1_ = static_cast<float>((den_s0 - K * den_s1) / a0);
        reset();
    }

    void reset() noexcept {
        s1_ = 0.0f;
    }

    [[nodiscard]] inline float processSample(float in) noexcept {
        const float out = b0_ * in + s1_;
        s1_ = b1_ * in - a1_ * out;
        return out;
    }

private:
    float b0_{1.0f}, b1_{0.0f}, a1_{0.0f}, s1_{0.0f};
};

/**
 * @brief Fender AB763 Deluxe Reverb / Twin Reverb Preamp Signal Path (1964/1965).
 * 
 * Physical topology:
 *  - V1a Input Stage: Ra = 100k, Rk = 1.5k || Ck = 25uF, Rg = 34k, Vb = 270V (Node D).
 *  - AB763 Tone Stack: 100k slope resistor, 250pF treble, 100nF bass, 47nF mid.
 *  - Volume Potentiometer (1M) with switchable 47pF Bright-Cap.
 *  - V2b Gain/Recovery Stage: Ra = 100k, Rk = 1.5k || Ck = 25uF, Cout = 20nF, Rload = 3.3M.
 *  - Dry Mix Shelving Network: 3.3M || 10pF dry branch feeding 220k leak.
 *  - V4b Third Gain Stage: Ra = 100k, Rk = 1.5k || Ck = 25uF, Cout = 100nF, Rload = 220k.
 *  - Mixer Divider: 220k / (220k + 220k) = 0.50f attenuation feeding LTP Phase Inverter.
 * 
 * Zero-Heap in audio path, noexcept, inline.
 */
class BlackfacePreamp {
public:
    BlackfacePreamp() noexcept {
        updateVolumeFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v1aStage_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        updateVolumeFilter();
        v2bStage_.prepare(sampleRate_);
        dryShelving_.prepare(sampleRate_);
        v4bStage_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        v1aStage_.reset();
        toneStack_.reset();
        vol_s1_ = 0.0f;
        v2bStage_.reset();
        dryShelving_.reset();
        v4bStage_.reset();
    }

    // --- Controls ---

    /**
     * @brief Set Volume [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
        updateVolumeFilter();
    }

    /**
     * @brief Switch 47pF Bright Capacitor on/off (authentic AB763 Deluxe Reverb Vibrato channel).
     */
    inline void setBrightSwitch(bool bright) noexcept {
        brightSwitch_ = bright;
        updateVolumeFilter();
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
     * @brief Set Middle [0.0 .. 1.0].
     */
    inline void setMiddle(float middle) noexcept {
        toneStack_.setMiddle(middle);
    }

    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }
    [[nodiscard]] inline bool getBrightSwitch() const noexcept { return brightSwitch_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }
    [[nodiscard]] inline float getMiddle() const noexcept { return toneStack_.getMiddle(); }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Output voltage feeding the Phase Inverter grid (Volts).
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V1a Clean Input Stage: Tone stack connects directly to V1a plate
        (void)v1aStage_.processSample(vIn);
        const float v1aAcOut = v1aStage_.getPlateVoltageAC();

        // 2. AB763 Passive Tone Stack
        const float vTone = toneStack_.processSample(v1aAcOut);

        // 3. Volume Potentiometer with fixed 47pF Bright-Cap
        const float vVol = vol_b0_ * vTone + vol_s1_;
        vol_s1_ = vol_b1_ * vTone - vol_a1_ * vVol;

        // 4. V2b Stage (20nF coupling cap into 3.3M dry load)
        const float vV2bAnode = v2bStage_.processSample(vVol);

        // 5. Dry Shelving Network (3.3M || 10pF into 220k leak)
        const float vV4bGrid = dryShelving_.processSample(vV2bAnode);

        // 6. V4b Stage (100nF coupling cap into 220k mixer load)
        const float vV4bAnode = v4bStage_.processSample(vV4bGrid);

        // 7. Mixer attenuation to Phase Inverter (220k / (220k + 220k) divider = 0.50f)
        constexpr float kMixAttenToPI = 0.50f;
        return vV4bAnode * kMixAttenToPI;
    }

private:
    void updateVolumeFilter() noexcept {
        const double w = static_cast<double>(std::clamp(volume_ * volume_, 0.0f, 1.0f));

        if (brightSwitch_ && w > 0.0001 && w < 0.999) {
            constexpr double Rp = 1000000.0;    // 1 MOhm Volume Pot
            constexpr double Cb = 47.0e-12;     // 47 pF fixed Bright Cap (AB763 Deluxe Reverb)

            const double tau_z = (1.0 - w) * Rp * Cb;
            const double tau_p = w * (1.0 - w) * Rp * Cb;

            const double K = 2.0 * sampleRate_;
            const double a0 = 1.0 + K * tau_p;
            const double invA0 = 1.0 / a0;

            vol_b0_ = static_cast<float>((w * (1.0 + K * tau_z)) * invA0);
            vol_b1_ = static_cast<float>((w * (1.0 - K * tau_z)) * invA0);
            vol_a1_ = static_cast<float>((1.0 - K * tau_p) * invA0);
        } else {
            vol_b0_ = static_cast<float>(w);
            vol_b1_ = 0.0f;
            vol_a1_ = 0.0f;
        }
    }

    double sampleRate_ = 48000.0;
    float volume_ = 0.5f;
    bool brightSwitch_ = true;

    // Volume filter state
    float vol_b0_ = 1.0f;
    float vol_b1_ = 0.0f;
    float vol_a1_ = 0.0f;
    float vol_s1_ = 0.0f;

    // V1a: Ra = 100k, Rk = 1.5k, Ck = 25uF, Rg = 34k (two 68k in parallel at Input 1), Vb = 270V (Node D)
    wdf::TriodeStage v1aStage_{100000.0f, 1500.0f, 25.0e-6f, 34000.0f, 270.0f, 22.0e-9f, 1000000.0f};

    // AB763 Tone Stack (100k slope, 250pF treble, 100nF bass, 47nF mid)
    ToneStack toneStack_{ToneStackType::Blackface};

    // V2b: Ra = 100k, Rk = 1.5k, Ck = 25uF, Rg = 1k, Vb = 270V, Cout = 20nF, Rload = 3.3M
    wdf::TriodeStage v2bStage_{100000.0f, 1500.0f, 25.0e-6f, 1000.0f, 270.0f, 20.0e-9f, 3300000.0f};

    // Dry Shelving Filter (3.3M || 10pF / 220k leak)
    DryMixShelvingFilter dryShelving_;

    // V4b: Ra = 100k, Rk = 1.5k, Ck = 25uF, Rg = 1k, Vb = 270V, Cout = 100nF, Rload = 220k
    wdf::TriodeStage v4bStage_{100000.0f, 1500.0f, 25.0e-6f, 1000.0f, 270.0f, 100.0e-9f, 220000.0f};
};

} // namespace dsp::circuits::preamps
