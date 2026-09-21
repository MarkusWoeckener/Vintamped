#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "dsp/circuits/preamps/AB763CoupledCathodeA.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace dsp::circuits::preamps {

/**
 * @brief Fender AB763 Deluxe Reverb / Twin Reverb Clean Preamp (1964/1965).
 * 
 * Physical topology:
 *  - V1a Input Stage: Ra = 100k, Rk = 1.5k || Ck = 25uF, Vb = 270V (Node D).
 *  - AB763 Tone Stack: 100k slope resistor, 250pF treble, 100nF bass, 47nF mid.
 *  - Volume Potentiometer (1M) with switchable 47pF Bright-Cap (Deluxe Reverb Vibrato channel).
 *  - Coupled V1b/V2b Recovery Stage (Node A): Ra1 = Ra2 = 100k, Rk = 820 Ohm || Ck = 25uF,
 *    Vb = 270V, Cout = 20nF into Vibrato mixer load.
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
        coupledCathodeAStage_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        updateVolumeFilter();
        reset();
    }

    void reset() noexcept {
        v1aStage_.reset();
        coupledCathodeAStage_.reset();
        toneStack_.reset();
        vol_s1_ = 0.0f;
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
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V1a Clean Input Stage: Tone stack connects directly to V1a plate (no coupling cap in AB763)
        (void)v1aStage_.processSample(vIn);
        const float v1aAcOut = v1aStage_.getPlateVoltageAC();

        // 2. AB763 Passive Tone Stack
        const float vTone = toneStack_.processSample(v1aAcOut);

        // 3. Volume Potentiometer with fixed 47pF Bright-Cap
        const float vVol = vol_b0_ * vTone + vol_s1_;
        vol_s1_ = vol_b1_ * vTone - vol_a1_ * vVol;

        // 4. Coupled V1b/V2b Recovery Stage at Node A:
        // V1b (Normal channel) is inactive (Vg1 = 0V) but actively biases shared Node A (820 Ohm || 25uF).
        // V2b (Vibrato channel) grid is driven by Volume output (vVol), AC-coupled via 20nF Cout.
        const float v2bOut = coupledCathodeAStage_.processSample(vVol);

        // 5. Authentic Fender AB763 Signal Port:
        // Returns the signal directly post-20nF coupling cap, feeding both
        // the 500pF Reverb Send and the 3.3M || 10pF Dry Mixer branch.
        return v2bOut;
    }

    [[nodiscard]] inline const AB763CoupledCathodeA& getCoupledCathodeA() const noexcept {
        return coupledCathodeAStage_;
    }
    [[nodiscard]] inline AB763CoupledCathodeA& getCoupledCathodeA() noexcept {
        return coupledCathodeAStage_;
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
    // Note: AB763 tone stack connects directly to V1a plate (bypassing Cout via getPlateVoltageAC())
    wdf::TriodeStage v1aStage_{100000.0f, 1500.0f, 25.0e-6f, 34000.0f, 270.0f, 22.0e-9f, 1000000.0f};

    // AB763 Tone Stack (100k slope, 250pF treble, 100nF bass, 47nF mid)
    ToneStack toneStack_{ToneStackType::Blackface};

    // Coupled V1b/V2b Recovery Stage at Node A: Ra1 = Ra2 = 100k, Rk = 820 Ohm || 25uF, Vb = 270V (Node D),
    // Cout1 = 47nF (Normal RL = 220k), Cout2 = 20nF (Vibrato RL = 1M).
    AB763CoupledCathodeA coupledCathodeAStage_{};
};

} // namespace dsp::circuits::preamps
