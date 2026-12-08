#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace dsp::wdf {

/**
 * @brief High-performance, zero-allocation 4x Minimum-Phase IIR Polyphase Halfband Oversampler.
 * 
 * Utilizes two cascaded stages of polyphase allpass IIR filters:
 *  - Stage 1: 1x <-> 2x
 *  - Stage 2: 2x <-> 4x
 * 
 * Decimator stopband: > 70 dB from 30 kHz up (measured at 192 kHz input),
 * passband flat to 20 kHz; up + down group delay 3.44 samples @ 1x.
 */
class Oversampler4x {
public:
    Oversampler4x() noexcept {
        reset();
    }

    void prepare(size_t maxBlockSize) {
        maxBlockSize_ = std::max<size_t>(maxBlockSize, 32);
        buffer2x_.resize(maxBlockSize_ * 2);
        buffer4x_.resize(maxBlockSize_ * 4);
        reset();
    }

    void prepare(double /*sampleRate*/, size_t maxBlockSize) {
        prepare(maxBlockSize);
    }

    void reset() noexcept {
        upS1_A0_.fill(0.0f);
        upS1_A1_.fill(0.0f);
        upS2_A0_.fill(0.0f);
        upS2_A1_.fill(0.0f);

        downS2_A0_.fill(0.0f);
        downS2_A1_.fill(0.0f);
        downS1_A0_.fill(0.0f);
        downS1_A1_.fill(0.0f);
        downS2_prevOdd_ = 0.0f;
        downS1_prevOdd_ = 0.0f;
    }

    [[nodiscard]] static constexpr float getLatencyInSamples() noexcept {
        // Low-frequency group delay of the up + down chain at the 1x base
        // rate, measured (100 Hz - 1 kHz): 3.44 samples. The former 5.25 was
        // never measured; the plugin reports round() of this for PDC.
        return 3.44f;
    }

    /**
     * @brief Upsample 1x base rate audio to 4x oversampled rate.
     * @param in Input buffer at 1x rate (numSamples).
     * @param out4x Output buffer at 4x rate (numSamples * 4).
     * @param numSamples Number of 1x input samples.
     */
    void upsample(const float* in, float* out4x, size_t numSamples) noexcept {
        if (in == nullptr || out4x == nullptr || numSamples == 0) return;
        assert(numSamples <= maxBlockSize_);

        // --- Stage 1: 1x -> 2x ---
        float* buf2x = buffer2x_.data();
        for (size_t i = 0; i < numSamples; ++i) {
            const float x = in[i];
            const float y0 = processAllpassCascade(x, kCoeffsA0, upS1_A0_);
            const float y1 = processAllpassCascade(x, kCoeffsA1, upS1_A1_);

            buf2x[2 * i]     = y0;
            buf2x[2 * i + 1] = y1;
        }

        // --- Stage 2: 2x -> 4x ---
        const size_t numSamples2x = numSamples * 2;
        for (size_t i = 0; i < numSamples2x; ++i) {
            const float x = buf2x[i];
            const float y0 = processAllpassCascade(x, kCoeffsA0, upS2_A0_);
            const float y1 = processAllpassCascade(x, kCoeffsA1, upS2_A1_);

            out4x[2 * i]     = y0;
            out4x[2 * i + 1] = y1;
        }
    }

    /**
     * @brief Downsample 4x oversampled audio back to 1x base rate.
     * @param in4x Input buffer at 4x rate (numSamples * 4).
     * @param out Output buffer at 1x rate (numSamples).
     * @param numSamples Number of 1x output samples.
     */
    void downsample(const float* in4x, float* out, size_t numSamples) noexcept {
        if (in4x == nullptr || out == nullptr || numSamples == 0) return;
        assert(numSamples <= maxBlockSize_);

        // Polyphase decimator for H(z) = 0.5 * (A0(z^2) + z^-1 * A1(z^2)),
        // the same halfband filter the upsampler uses:
        //   y[n] = 0.5 * (A0{x[2n]} + A1{x[2n-1]}).
        // The A1 branch must see the PREVIOUS odd sample. Feeding it x[2n+1]
        // instead realises A0(z^2) + z * A1(z^2), which is no halfband
        // lowpass at all (only ~4 dB rejection at 26 kHz and 60 kHz, -13 dB
        // droop at 20 kHz) and folded the amp's 4x harmonics back into the
        // audio band (JCM800 High Gain spikes at 2-2.7 kHz, issue #6).

        // --- Stage 2 Downsampling: 4x -> 2x ---
        float* buf2x = buffer2x_.data();
        const size_t numSamples2x = numSamples * 2;
        for (size_t i = 0; i < numSamples2x; ++i) {
            const float x0 = in4x[2 * i];
            const float x1 = downS2_prevOdd_;
            downS2_prevOdd_ = in4x[2 * i + 1];

            const float y0 = processAllpassCascade(x0, kCoeffsA0, downS2_A0_);
            const float y1 = processAllpassCascade(x1, kCoeffsA1, downS2_A1_);

            buf2x[i] = 0.5f * (y0 + y1);
        }

        // --- Stage 1 Downsampling: 2x -> 1x ---
        for (size_t i = 0; i < numSamples; ++i) {
            const float x0 = buf2x[2 * i];
            const float x1 = downS1_prevOdd_;
            downS1_prevOdd_ = buf2x[2 * i + 1];

            const float y0 = processAllpassCascade(x0, kCoeffsA0, downS1_A0_);
            const float y1 = processAllpassCascade(x1, kCoeffsA1, downS1_A1_);

            out[i] = 0.5f * (y0 + y1);
        }
    }

    [[nodiscard]] std::vector<float>& getOversampledBuffer(size_t numSamples) {
        if (buffer4x_.size() < numSamples * 4) {
            buffer4x_.resize(numSamples * 4);
        }
        return buffer4x_;
    }

private:
    // Optimal 4-pole elliptic halfband polyphase allpass filter coefficients (> 75 dB stopband rejection)
    static constexpr std::array<float, 2> kCoeffsA0 = { 0.07986642623635751f, 0.5453536455471415f };
    static constexpr std::array<float, 2> kCoeffsA1 = { 0.28382934487410993f, 0.8344117904359058f };

    /**
     * @brief Process a cascade of 2 first-order allpass sections using Direct Form II Transposed.
     */
    static inline float processAllpassCascade(float in, const std::array<float, 2>& coeffs, std::array<float, 2>& states) noexcept {
        float x = in;
        // Section 1
        const float y1 = coeffs[0] * x + states[0];
        states[0] = x - coeffs[0] * y1;
        x = y1;

        // Section 2
        const float y2 = coeffs[1] * x + states[1];
        states[1] = x - coeffs[1] * y2;
        return y2;
    }

    size_t maxBlockSize_ = 64;

    std::vector<float> buffer2x_;
    std::vector<float> buffer4x_;

    // Upsampler filter states
    std::array<float, 2> upS1_A0_{};
    std::array<float, 2> upS1_A1_{};
    std::array<float, 2> upS2_A0_{};
    std::array<float, 2> upS2_A1_{};

    // Downsampler filter states
    std::array<float, 2> downS2_A0_{};
    std::array<float, 2> downS2_A1_{};
    std::array<float, 2> downS1_A0_{};
    std::array<float, 2> downS1_A1_{};
    // One-sample delay of the odd polyphase branch (z^-1 in the decimator).
    float downS2_prevOdd_ = 0.0f;
    float downS1_prevOdd_ = 0.0f;
};

} // namespace dsp::wdf
