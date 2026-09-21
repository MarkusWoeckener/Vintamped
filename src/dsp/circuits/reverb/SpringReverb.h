#pragma once

#include "SpringReverbDriver.h"
#include "SpringTankConvolver.h"
#include "dsp/circuits/RigEnums.h"
#include "dsp/circuits/preamps/AB763CoupledSystem.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::reverb {

/**
 * @brief Complete Fender AB763 Physical Spring Reverb & Coupled Preamp/Mixer Core.
 * 
 * Circuit stages:
 *  1. Fender 12AT7 Twin-Triode WDF Driver & 125A20B Transformer (SpringReverbDriver).
 *  2. Accutronics Zero-Latency Partitioned Convolver Tank (SpringTankConvolver).
 *  3. Physically-exact fully-coupled AB763 Core System (AB763CoupledSystem):
 *     - Shared cathode Node A (V1b/V2b): 820 Ohm || 25 uF
 *     - Shared cathode Node E (V4a/V4b): 820 Ohm || 25 uF
 *     - Common B+ Supply Node D: 270.0 V
 *     - 100k-L Reverb pot + 470k mixing branch
 *     - 3.3M || 10pF dry branch
 *     - Loaded output network (Nodes X, Y, N1, Z)
 *     - 9x9 MNA simultaneous solution with fully-coupled V3 driver grid (Send node).
 * 
 * Causal Delay & Boundaries:
 *  - Spring tank convolution introduces causal 1-sample delay (prevDrive_) physically justified
 *    by the mechanical acoustic/spring transmission time (> 25 ms in Accutronics tanks), avoiding
 *    algebraic loop between preamp mixer and tank convolver.
 *  - Model boundary: Uncalibrated tank recovery coil to V4a grid voltage scaling factor (0.005).
 *  - Real-time safe, zero heap allocations in audio loop, noexcept, inline.
 */
class SpringReverb {
public:
    SpringReverb() noexcept = default;

    void prepare(double sampleRate, size_t maxBlockSize = 64) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);

        // Decouple tank convolver from oversampling to base rate (~48 kHz).
        // Mechanical spring tank bandwidth is < 6 kHz, so base rate provides
        // authentic full-length impulse response (> 1.36s) with low CPU footprint.
        if (sampleRate_ >= 176400.0) {
            decimationFactor_ = 4;
            tankSampleRate_ = sampleRate_ * 0.25;
        } else if (sampleRate_ >= 88200.0) {
            decimationFactor_ = 2;
            tankSampleRate_ = sampleRate_ * 0.5;
        } else {
            decimationFactor_ = 1;
            tankSampleRate_ = sampleRate_;
        }

        driver_.prepare(sampleRate_);
        tank_.prepare(tankSampleRate_, maxBlockSize);
        coupledSystem_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        driver_.reset();
        tank_.reset();
        coupledSystem_.reset();
        prevDrive_ = 0.0f;
        downsampleAccum_ = 0.0f;
        downsampleCount_ = 0;
        prevTankOut_ = 0.0f;
        currTankOut_ = 0.0f;
    }

    // --- Parameter Controls ---

    /**
     * @brief Set Reverb Mix [0.0 .. 1.0] (Dry/Wet blend via 100k-L Reverb potentiometer).
     */
    inline void setMix(float mix) noexcept {
        mix_ = std::clamp(mix, 0.0f, 1.0f);
        coupledSystem_.setReverbPot(mix_);
    }

    /**
     * @brief Set Reverb Dwell [0.0 .. 1.0] (12AT7 driver grid drive).
     */
    inline void setDwell(float dwell) noexcept {
        dwell_ = std::clamp(dwell, 0.0f, 1.0f);
        driver_.setDwell(dwell_);
    }

    /**
     * @brief Switch Spring Tank Model (2-Spring Vintage 4AB3C1B vs 3-Spring Lush 9AB3C1B).
     */
    inline void setTankType(ReverbType type) noexcept {
        tank_.setTankType(type);
    }

    [[nodiscard]] inline float getMix() const noexcept { return mix_; }
    [[nodiscard]] inline float getDwell() const noexcept { return dwell_; }
    [[nodiscard]] inline ReverbType getTankType() const noexcept { return tank_.getTankType(); }
    [[nodiscard]] inline preamps::AB763CoupledSystem& getCoupledSystem() noexcept { return coupledSystem_; }
    [[nodiscard]] inline const preamps::AB763CoupledSystem& getCoupledSystem() const noexcept { return coupledSystem_; }

    // Backward-compatibility alias
    [[nodiscard]] inline preamps::AB763CoupledSystem& getCoupledMixer() noexcept { return coupledSystem_; }
    [[nodiscard]] inline const preamps::AB763CoupledSystem& getCoupledMixer() const noexcept { return coupledSystem_; }

    /**
     * @brief Process a single sample through the spring reverb (0 samples latency).
     * @param vIn Preamp output voltage in Volts (Vibrato channel volume pot feeding V2b grid).
     * @param isBlackface When true, solves the fully-coupled AB763 system (V1b, V2b, V4a, V4b, Send, Dry, Output).
     * @return Summed Dry/Wet output voltage in Volts at Phase Inverter grid.
     */
    [[nodiscard]] inline float processSample(float vIn, bool isBlackface = true) noexcept {
        if (isBlackface) {
            // 1. Spring Tank Convolver: Accutronics multi-reflection dispersive convolution (0 latency)
            // Continues processing at all times so tank state evolves naturally even when mix is 0
            float vTankRaw = 0.0f;
            if (decimationFactor_ == 1) {
                vTankRaw = tank_.processSample(prevDrive_);
            } else {
                downsampleAccum_ += prevDrive_;
                ++downsampleCount_;
                if (downsampleCount_ >= decimationFactor_) {
                    downsampleCount_ = 0;
                    const float drive1x = downsampleAccum_ / static_cast<float>(decimationFactor_);
                    downsampleAccum_ = 0.0f;
                    prevTankOut_ = currTankOut_;
                    currTankOut_ = tank_.processSample(drive1x);
                }
                const float frac = static_cast<float>(downsampleCount_) / static_cast<float>(decimationFactor_);
                vTankRaw = prevTankOut_ + frac * (currTankOut_ - prevTankOut_);
            }

            // Model boundary: Accutronics 4AB3C1B electromechanical transducer insertion loss (~ -46 dB to -50 dB).
            // Convolver IR is internally peak-normalized to 1.0; kTransducerScale translates ~1-3V secondary drive
            // into realistic ~5-15mV recovery coil signal feeding the V4a (12AX7) grid.
            // Absolute mechanical transfer function without lab measurements remains an explicit model boundary.
            constexpr float kTransducerScale = 0.005f;
            const float vTankGrid = vTankRaw * kTransducerScale;

            // 2. Fully coupled AB763 network (V1b, V2b, V4a, V4b, Send, Dry, Output network)
            // Solves dynamic V3 Reverb Driver stage simultaneously with Send port (Vs)
            const auto out = coupledSystem_.processSample(0.0f, vIn, vTankGrid, driver_.getDriverStageMutable());

            // 3. Fender 125A20B Transformer (TR4) direct-coupled linear anode port & secondary drive
            prevDrive_ = driver_.commitHistoricalTransformerStep();

            return out.vPI;
        }

        // Fallback for non-Blackface preamps: preserve original bypass and mix^2 * 0.38 gain staging
        if (mix_ <= 1.0e-5f) [[unlikely]] {
            return vIn;
        }

        const float vDrive = driver_.processSample(vIn);
        float vTankRaw = 0.0f;
        if (decimationFactor_ == 1) {
            vTankRaw = tank_.processSample(vDrive);
        } else {
            downsampleAccum_ += vDrive;
            ++downsampleCount_;
            if (downsampleCount_ >= decimationFactor_) {
                downsampleCount_ = 0;
                const float drive1x = downsampleAccum_ / static_cast<float>(decimationFactor_);
                downsampleAccum_ = 0.0f;
                prevTankOut_ = currTankOut_;
                currTankOut_ = tank_.processSample(drive1x);
            }
            const float frac = static_cast<float>(downsampleCount_) / static_cast<float>(decimationFactor_);
            vTankRaw = prevTankOut_ + frac * (currTankOut_ - prevTankOut_);
        }

        const float potTaper = mix_ * mix_;
        constexpr float kRecoveryGain = 0.38f;
        const float vWet = vTankRaw * (potTaper * kRecoveryGain);

        return vIn + vWet;
    }

    /**
     * @brief Process an audio block of arbitrary size.
     */
    inline void processBlock(const float* in, float* out, size_t numSamples, bool isBlackface = true) noexcept {
        if (in == nullptr || out == nullptr || numSamples == 0) return;

        for (size_t i = 0; i < numSamples; ++i) {
            out[i] = processSample(in[i], isBlackface);
        }
    }

    [[nodiscard]] inline const SpringReverbDriver& getDriver() const noexcept { return driver_; }
    [[nodiscard]] inline SpringReverbDriver& getDriverMutable() noexcept { return driver_; }
    [[nodiscard]] inline const SpringTankConvolver& getTank() const noexcept { return tank_; }
    [[nodiscard]] inline SpringTankConvolver& getTankMutable() noexcept { return tank_; }
    [[nodiscard]] inline float getPrevDrive() const noexcept { return prevDrive_; }

private:
    SpringReverbDriver driver_;
    SpringTankConvolver tank_;
    preamps::AB763CoupledSystem coupledSystem_;

    double sampleRate_ = 48000.0;
    double tankSampleRate_ = 48000.0;
    size_t decimationFactor_ = 1;
    size_t downsampleCount_ = 0;
    float downsampleAccum_ = 0.0f;
    float prevTankOut_ = 0.0f;
    float currTankOut_ = 0.0f;
    float prevDrive_ = 0.0f;

    float mix_ = 0.0f;
    float dwell_ = 0.50f;
};

} // namespace dsp::circuits::reverb
