#pragma once

#include "SpringReverbDriver.h"
#include "SpringTankConvolver.h"
#include "dsp/circuits/RigEnums.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::reverb {

/**
 * @brief Complete Fender AB763 Physical Spring Reverb Module.
 * 
 * Circuit stages:
 *  1. Fender 12AT7 Twin-Triode WDF Driver & 125A20B Transformer (SpringReverbDriver).
 *  2. Accutronics Zero-Latency Partitioned Convolver Tank (SpringTankConvolver).
 *  3. 12AX7 recovery stage & 100k Reverb mix potentiometer.
 *  4. Fender AB763 passive 3.3M || 10pF dry/wet peaking & summing network.
 * 
 * Features:
 *  - Deterministic 0 Samples Latency.
 *  - Zero-CPU bypass when reverb_mix == 0.0f.
 *  - Real-time safe, zero heap allocations in audio loop, noexcept, inline.
 */
class SpringReverb {
public:
    SpringReverb() noexcept {
        updateDryFilter();
    }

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
        updateDryFilter();
        reset();
    }

    void reset() noexcept {
        driver_.reset();
        tank_.reset();
        dry_s1_ = 0.0;
        downsampleAccum_ = 0.0f;
        downsampleCount_ = 0;
        prevTankOut_ = 0.0f;
        currTankOut_ = 0.0f;
    }

    // --- Parameter Controls ---

    /**
     * @brief Set Reverb Mix [0.0 .. 1.0] (Dry/Wet blend via 100k Reverb potentiometer).
     */
    inline void setMix(float mix) noexcept {
        mix_ = std::clamp(mix, 0.0f, 1.0f);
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

    /**
     * @brief Process a single sample through the spring reverb (0 samples latency).
     * @param vIn Preamp output voltage in Volts.
     * @param isBlackface When true, applies Fender AB763 3.3M || 10pF dry filter even when mix is 0.
     * @return Summed Dry/Wet output voltage in Volts feeding the poweramp.
     */
    [[nodiscard]] inline float processSample(float vIn, bool isBlackface = true) noexcept {
        // Zero-CPU Bypass check: If mix is completely 0, bypass unless Blackface AB763 dry peaking is needed
        if (mix_ <= 1.0e-5f) [[unlikely]] {
            if (!isBlackface) {
                return vIn;
            }
            const double x = static_cast<double>(vIn);
            const double yDry = dry_b0_ * x + dry_s1_;
            dry_s1_ = dry_b1_ * x - dry_a1_ * yDry;
            return static_cast<float>(yDry);
        }

        // 1. Process Dry Signal through authentic Fender AB763 3.3M || 10pF peaking network
        const double x = static_cast<double>(vIn);
        const double yDry = dry_b0_ * x + dry_s1_;
        dry_s1_ = dry_b1_ * x - dry_a1_ * yDry;
        const float vDry = static_cast<float>(yDry);

        // 2. Driver Stage: 12AT7 WDF Driver + 125A20B Transformer Saturation & HF Cut
        const float vDrive = driver_.processSample(vIn);

        // 3. Spring Tank Convolver: Accutronics multi-reflection dispersive convolution (0 latency)
        // Decoupled to base sample rate (~48 kHz) to maintain full physical decay time without 4x memory/time penalty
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

        // 4. 12AX7 Recovery Stage & 100k-A Reverb Mix Potentiometer
        // Authentic audio/logarithmic pot taper (mix^2) matching 100k-A in Fender AB763
        // Calibrated gain staging: prevents overpowering the dry signal while providing
        // a smooth, musical sweep across the entire 0.0 to 1.0 knob range.
        const float potTaper = mix_ * mix_;
        constexpr float kRecoveryGain = 0.38f;
        const float vWet = vTankRaw * (potTaper * kRecoveryGain);

        // 5. Passive summation into V4B mixer grid
        return vDry + vWet;
    }

    /**
     * @brief Process an audio block of arbitrary size.
     */
    inline void processBlock(const float* in, float* out, size_t numSamples) noexcept {
        if (in == nullptr || out == nullptr || numSamples == 0) return;

        for (size_t i = 0; i < numSamples; ++i) {
            out[i] = processSample(in[i]);
        }
    }

    [[nodiscard]] inline const SpringReverbDriver& getDriver() const noexcept { return driver_; }
    [[nodiscard]] inline const SpringTankConvolver& getTank() const noexcept { return tank_; }

private:
    void updateDryFilter() noexcept {
        // Fender AB763 3.3M || 10pF Dry Path transfer function:
        // R = 3.3 MOhm, C = 10 pF, RL = 1.0 MOhm (mixer grid leak)
        constexpr double R = 3300000.0;
        constexpr double C = 10.0e-12;
        constexpr double RL = 1000000.0;

        constexpr double tau_z = R * C;                  // 33 us (Zero ~4.82 kHz)
        constexpr double tau_p = (R * RL / (R + RL)) * C;// 7.67 us (Pole ~20.75 kHz)
        constexpr double g0 = RL / (R + RL);             // DC attenuation ~0.23256

        const double K = 2.0 * sampleRate_;
        const double a0 = 1.0 + K * tau_p;
        const double invA0 = 1.0 / a0;

        // Normalize DC gain so passband remains nominal unity, adding +3dB high shelf above 5kHz
        const double norm = 1.0 / g0;

        dry_b0_ = (g0 * norm * (1.0 + K * tau_z)) * invA0;
        dry_b1_ = (g0 * norm * (1.0 - K * tau_z)) * invA0;
        dry_a1_ = (1.0 - K * tau_p) * invA0;
    }

    double sampleRate_ = 48000.0;
    double tankSampleRate_ = 48000.0;
    size_t decimationFactor_ = 1;
    size_t downsampleCount_ = 0;
    float downsampleAccum_ = 0.0f;
    float prevTankOut_ = 0.0f;
    float currTankOut_ = 0.0f;

    float mix_ = 0.0f;
    float dwell_ = 0.50f;

    SpringReverbDriver driver_;
    SpringTankConvolver tank_;

    // Dry 3.3M || 10pF filter coefficients and state
    double dry_b0_ = 1.0, dry_b1_ = 0.0, dry_a1_ = 0.0;
    double dry_s1_ = 0.0;
};

} // namespace dsp::circuits::reverb
