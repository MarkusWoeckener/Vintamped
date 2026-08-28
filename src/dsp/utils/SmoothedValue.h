#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace dsp::utils {

/**
 * @brief High-performance, allocation-free parameter smoother (Linear ramp).
 * 
 * Computes exact linear interpolation over a configurable ramp duration.
 * Supports O(1) multi-sample skipping for sub-sampled block processing.
 * 
 * Zero-Heap in audio path, inline, noexcept, C++20.
 */
template <typename FloatType = float>
class SmoothedValue {
public:
    SmoothedValue() noexcept = default;

    explicit SmoothedValue(FloatType initialValue) noexcept
        : currentValue_(initialValue), targetValue_(initialValue) {}

    /**
     * @brief Reset sample rate and ramp duration.
     * @param sampleRate Audio sample rate in Hz.
     * @param rampTimeInSeconds Smoothing duration in seconds.
     */
    void reset(double sampleRate, double rampTimeInSeconds) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        rampLengthInSamples_ = std::max(size_t(1), static_cast<size_t>(sampleRate_ * std::max(0.0, rampTimeInSeconds)));
        countdown_ = 0;
        step_ = FloatType(0);
    }

    /**
     * @brief Set target value to ramp towards over the configured duration.
     */
    void setTargetValue(FloatType target) noexcept {
        if (target == targetValue_) {
            return;
        }

        targetValue_ = target;
        countdown_ = rampLengthInSamples_;

        if (countdown_ > 0) {
            step_ = (targetValue_ - currentValue_) / static_cast<FloatType>(countdown_);
        } else {
            currentValue_ = targetValue_;
            step_ = FloatType(0);
        }
    }

    /**
     * @brief Instantly set both current and target values, cancelling any active ramp.
     */
    void setCurrentAndTargetValue(FloatType value) noexcept {
        currentValue_ = value;
        targetValue_ = value;
        countdown_ = 0;
        step_ = FloatType(0);
    }

    /**
     * @brief Advance by a single sample and return the next smoothed value.
     */
    [[nodiscard]] inline FloatType getNextValue() noexcept {
        if (countdown_ > 0) {
            --countdown_;
            if (countdown_ == 0) {
                currentValue_ = targetValue_;
            } else {
                currentValue_ += step_;
            }
        }
        return currentValue_;
    }

    /**
     * @brief Advance the smoother by multiple samples in O(1) time.
     * @param numSamples Number of samples to skip ahead.
     */
    inline void skip(size_t numSamples) noexcept {
        if (numSamples >= countdown_) {
            currentValue_ = targetValue_;
            countdown_ = 0;
            step_ = FloatType(0);
        } else {
            currentValue_ += step_ * static_cast<FloatType>(numSamples);
            countdown_ -= numSamples;
        }
    }

    /**
     * @brief Check if the smoother is currently ramping towards a new target.
     */
    [[nodiscard]] inline bool isSmoothing() const noexcept {
        return countdown_ > 0;
    }

    /**
     * @brief Get current smoothed value.
     */
    [[nodiscard]] inline FloatType getCurrentValue() const noexcept {
        return currentValue_;
    }

    /**
     * @brief Get destination target value.
     */
    [[nodiscard]] inline FloatType getTargetValue() const noexcept {
        return targetValue_;
    }

private:
    double sampleRate_ = 48000.0;
    size_t rampLengthInSamples_ = 960; // 20 ms @ 48kHz
    size_t countdown_ = 0;

    FloatType currentValue_ = FloatType(0);
    FloatType targetValue_ = FloatType(0);
    FloatType step_ = FloatType(0);
};

} // namespace dsp::utils
