#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include "CathodeFollower.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Fender 5F6-A Tweed Bassman Preamp (1959).
 * 
 * Physical topology (Referenced from LiveSPICE 59 Bassman Preamp+Tone Stack.schx):
 *  - V1 Input Stage: 12AY7 / 12AX7 (Ra = 100k, Rk = 820 Ohm || Ck = 250uF, Vb = 325V, Cout = 20nF).
 *  - Volume Potentiometer (1M) with 100pF Bright Capacitor.
 *  - V2a Gain Stage: Ra = 100k, unbypassed Rk = 820 Ohm, Vb = 325V.
 *  - V2b 12AX7 Kathodenfolger (Cathode Follower): Rk = 100k, direct-coupled, driving Tone Stack.
 *  - Interactive 5F6-A FMV Tone Stack (56k slope, 250pF treble, 20nF bass, 20nF mid).
 *  - Output Master Level.
 * 
 * Zero-Heap in audio path, noexcept, inline.
 */
class BassmanPreamp {
public:
    BassmanPreamp() noexcept {
        updateVolumeFilter();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v1Stage_.prepare(sampleRate_);
        v2aStage_.prepare(sampleRate_);
        cathodeFollower_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        updateVolumeFilter();
        reset();
    }

    void reset() noexcept {
        v1Stage_.reset();
        v2aStage_.reset();
        cathodeFollower_.reset();
        toneStack_.reset();
        vol_s1_ = 0.0f;
    }

    // --- Controls ---

    /**
     * @brief Set Preamp Volume / Gain [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
        updateVolumeFilter();
    }

    /**
     * @brief Enable or disable bright capacitor on volume control.
     */
    inline void setBright(bool bright) noexcept {
        bright_ = bright;
        updateVolumeFilter();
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

    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }
    [[nodiscard]] inline bool isBright() const noexcept { return bright_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getMiddle() const noexcept { return toneStack_.getMiddle(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V1 Input Preamp Stage (Warm, full bandwidth cathode bypass)
        const float v1Out = v1Stage_.processSample(vIn);

        // 2. Volume Potentiometer with 100pF Bright-Cap
        const float vVol = vol_b0_ * v1Out + vol_s1_;
        vol_s1_ = vol_b1_ * v1Out - vol_a1_ * vVol;

        // 3. V2a Intermediate Gain Stage (Unbypassed 820 Ohm cathode)
        const float v2aOut = v2aStage_.processSample(vVol);

        // 4. V2b 12AX7 Cathode Follower Driver
        const float vCfOut = cathodeFollower_.processSample(v2aOut);

        // 5. Classic 5F6-A Fender Tone Stack
        const float vTone = toneStack_.processSample(vCfOut);

        return vTone;
    }

private:
    void updateVolumeFilter() noexcept {
        const double w_raw = static_cast<double>(std::clamp(volume_ * volume_, 0.0001f, 1.0f));
        const double w = w_raw + 0.05 * (1.0 - w_raw);

        if (bright_ && w_raw < 0.999) {
            constexpr double Rp = 1000000.0;    // 1 MOhm Volume Pot
            constexpr double Cb = 100.0e-12;    // 100 pF Bright Cap

            const double tau_z = (1.0 - w_raw) * Rp * Cb;
            const double tau_p = w * (1.0 - w_raw) * Rp * Cb;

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
    float volume_ = 0.6f;
    bool bright_ = true;

    // Volume filter state
    float vol_b0_ = 1.0f;
    float vol_b1_ = 0.0f;
    float vol_a1_ = 0.0f;
    float vol_s1_ = 0.0f;

    // V1: Ra = 100k, Rk = 820 Ohm, Ck = 250uF, Vb = 325V, Cout = 20nF
    wdf::TriodeStage v1Stage_{100000.0f, 820.0f, 250.0e-6f, 68000.0f, 325.0f, 20.0e-9f, 1000000.0f};

    // V2a: Ra = 100k, unbypassed Rk = 820 Ohm, Vb = 325V, Cout = 20nF
    wdf::TriodeStage v2aStage_{100000.0f, 820.0f, 1.0e-12f, 68000.0f, 325.0f, 20.0e-9f, 1000000.0f};

    // V2b Cathode Follower: Rk = 100k, Vb = 325V
    CathodeFollower cathodeFollower_{100000.0f, 325.0f, 50000.0f, 1000.0f};

    // 5F6-A Tone Stack
    ToneStack toneStack_{ToneStackType::Fender};
};

} // namespace dsp::circuits::preamps
