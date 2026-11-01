#pragma once

#include "dsp/circuits/RigEnums.h"
#include "BluesbreakerCabinet.h"
#include "BassmanCabinet.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <vector>

namespace dsp::convolver {

/**
 * @brief Struct holding stereo impulse response span views.
 */
struct StereoIRView {
    std::span<const float> leftIR;
    std::span<const float> rightIR;
    size_t length = 0;
};

/**
 * @brief Legacy synthetic cabinet approximations; these are NOT measured IRs.
 * 
 * Provides heuristic stereo coloration (no microphone calibration):
 *   - Left channel: On-axis dynamic mic (SM57 @ cap-edge) for tight punch & bite
 *   - Right channel: Off-axis ribbon mic (R-121 @ cone-center) with natural micro-delay (~0.25 ms) & smooth warmth
 * 
 * Pure C++20. The new Bluesbreaker response is prepared outside the audio callback.
 */
class EmbeddedCabinetIRs {
public:
    static constexpr size_t kIrLength = 512;

    /**
     * @brief Generate and return stereo impulse response for the specified cabinet.
     */
    static StereoIRView getStereoIR(dsp::circuits::CabType cab, double sampleRate) noexcept {
        if(cab==dsp::circuits::CabType::Tweed4x10) {
            thread_local std::array<float,BassmanCabinet::capacity> combo;
            const size_t n=BassmanCabinet::generate(sampleRate,combo.data());
            return {std::span<const float>(combo.data(),n),std::span<const float>(combo.data(),n),n};
        }
        if(cab==dsp::circuits::CabType::BluesbreakerAlnico2x12) {
            thread_local std::array<float,BluesbreakerCabinet::capacity> combo;
            const size_t n=BluesbreakerCabinet::generate(sampleRate,combo.data());
            return {std::span<const float>(combo.data(),n),std::span<const float>(combo.data(),n),n};
        }
        thread_local std::array<float, kIrLength> s_leftBuffer;
        thread_local std::array<float, kIrLength> s_rightBuffer;

        generateStereoIR(cab, sampleRate, s_leftBuffer.data(), s_rightBuffer.data(), kIrLength);

        return StereoIRView{
            .leftIR = std::span<const float>(s_leftBuffer.data(), kIrLength),
            .rightIR = std::span<const float>(s_rightBuffer.data(), kIrLength),
            .length = kIrLength
        };
    }

    /**
     * @brief Generate calibrated stereo impulse response pair directly into provided buffers.
     */
    static void generateStereoIR(dsp::circuits::CabType cab,
                                 double sampleRate,
                                 float* outL,
                                 float* outR,
                                 size_t length = kIrLength) noexcept {
        if (outL == nullptr || outR == nullptr || length == 0) {
            return;
        }

        const size_t nSamples = std::min(length, kIrLength);
        std::fill_n(outL, length, 0.0f);
        std::fill_n(outR, length, 0.0f);

        float fRes = 110.0f;
        float qRes = 1.8f;
        float fPeak = 2800.0f;
        float qPeak = 3.2f;
        float fCut = 5000.0f;
        float decay = 180.0f;

        switch (cab) {
            case dsp::circuits::CabType::Tweed4x10:
            case dsp::circuits::CabType::BluesbreakerAlnico2x12:
                { auto view=getStereoIR(cab,sampleRate);
                  std::copy_n(view.leftIR.data(),std::min(length,view.length),outL);
                  std::copy_n(view.rightIR.data(),std::min(length,view.length),outR);
                  return; }
            case dsp::circuits::CabType::Greenback4x12:
                fRes = 110.0f; qRes = 1.8f; fPeak = 2800.0f; qPeak = 3.2f; fCut = 5000.0f; decay = 180.0f; break;
            case dsp::circuits::CabType::Deluxe1x12:
                fRes = 100.0f; qRes = 1.5f; fPeak = 3500.0f; qPeak = 2.5f; fCut = 5200.0f; decay = 200.0f; break;
            case dsp::circuits::CabType::Vintage30_4x12:
                fRes = 115.0f; qRes = 2.0f; fPeak = 2600.0f; qPeak = 3.8f; fCut = 5400.0f; decay = 170.0f; break;
            case dsp::circuits::CabType::BlueAlnico2x12:
                fRes = 105.0f; qRes = 1.6f; fPeak = 3800.0f; qPeak = 3.5f; fCut = 6000.0f; decay = 190.0f; break;
        }

        const double dt = 1.0 / std::max(sampleRate, 1000.0);
        const double wRes = 2.0 * std::numbers::pi * static_cast<double>(fRes);
        const double wPeak = 2.0 * std::numbers::pi * static_cast<double>(fPeak);
        const double wCut = 2.0 * std::numbers::pi * static_cast<double>(fCut);

        // Acoustic ribbon mic offset (~0.25 ms delay = ~12 samples @ 48kHz)
        const size_t ribbonDelaySamples = static_cast<size_t>(sampleRate * 0.00025);

        for (size_t n = 0; n < nSamples; ++n) {
            const double t = static_cast<double>(n) * dt;
            const double envL = std::exp(-static_cast<double>(decay) * t);

            // Left (SM57 on-axis direct: crisp presence, tight punch)
            const double frontL = (n == 0) ? 1.0 : (std::sin(wCut * t) / (wCut * t));
            const double bassL = 0.12 * std::sin(wRes * t) * std::exp(-t * (static_cast<double>(fRes) / static_cast<double>(qRes) * std::numbers::pi));
            const double presL = 0.85 * std::sin(wPeak * t) * std::exp(-t * (static_cast<double>(fPeak) / static_cast<double>(qPeak) * std::numbers::pi));
            outL[n] = static_cast<float>(envL * (frontL * 1.0 + bassL + presL));

            // Right (R-121 ribbon off-axis with micro-delay & warm low-mid presence)
            if (n >= ribbonDelaySamples) {
                const double tR = static_cast<double>(n - ribbonDelaySamples) * dt;
                const double envR = std::exp(-static_cast<double>(decay * 0.92f) * tR);
                const double frontR = (n == ribbonDelaySamples) ? 0.90 : (std::sin((wCut * 0.88) * tR) / ((wCut * 0.88) * tR));
                const double bassR = 0.16 * std::sin(wRes * tR) * std::exp(-tR * (static_cast<double>(fRes) / static_cast<double>(qRes) * std::numbers::pi));
                const double presR = 0.70 * std::sin((wPeak * 0.95) * tR) * std::exp(-tR * (static_cast<double>(fPeak) / static_cast<double>(qPeak) * std::numbers::pi));
                outR[n] = static_cast<float>(envR * (frontR * 0.90 + bassR + presR));
            }
        }

        // Acoustic high-pass filtering (100 Hz cutoff) and peak calibration
        normalizeAndCalibrateIR(outL, nSamples, sampleRate);
        normalizeAndCalibrateIR(outR, nSamples, sampleRate);
    }

private:
    static void normalizeAndCalibrateIR(float* buffer, size_t length, double sampleRate) noexcept {
        if (buffer == nullptr || length == 0) return;

        // 1. 2nd-order Butterworth Acoustic High-Pass Filter (fc = 100 Hz) to eliminate low-end mud
        constexpr double fc = 100.0;
        const double omega = 2.0 * std::numbers::pi * fc / std::max(sampleRate, 1000.0);
        const double cosw = std::cos(omega);
        const double sinw = std::sin(omega);
        constexpr double Q = 0.7071067811865475; // Butterworth Q
        const double alpha = sinw / (2.0 * Q);

        const double b0 = (1.0 + cosw) / 2.0;
        const double b1 = -(1.0 + cosw);
        const double b2 = (1.0 + cosw) / 2.0;
        const double a0 = 1.0 + alpha;
        const double a1 = -2.0 * cosw;
        const double a2 = 1.0 - alpha;

        const double invA0 = 1.0 / a0;
        const double nb0 = b0 * invA0;
        const double nb1 = b1 * invA0;
        const double nb2 = b2 * invA0;
        const double na1 = a1 * invA0;
        const double na2 = a2 * invA0;

        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
        for (size_t i = 0; i < length; ++i) {
            const double x = static_cast<double>(buffer[i]);
            const double y = nb0 * x + nb1 * x1 + nb2 * x2 - na1 * y1 - na2 * y2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            buffer[i] = static_cast<float>(y);
        }

        // 2. Smooth Hann window fade-out on the tail (last 32 samples)
        constexpr size_t kFadeLen = 32;
        if (length > kFadeLen) {
            const size_t fadeStart = length - kFadeLen;
            for (size_t i = 0; i < kFadeLen; ++i) {
                const double w = 0.5 * (1.0 + std::cos(std::numbers::pi * static_cast<double>(i) / static_cast<double>(kFadeLen)));
                buffer[fadeStart + i] *= static_cast<float>(w);
            }
        }

        // 3. Peak Normalization (Natural Acoustic Linearity)
        float maxVal = 0.0f;
        for (size_t i = 0; i < length; ++i) {
            maxVal = std::max(maxVal, std::abs(buffer[i]));
        }

        if (maxVal > 1.0e-6f) {
            const float scale = 0.85f / maxVal;
            for (size_t i = 0; i < length; ++i) {
                buffer[i] *= scale;
            }
        }
    }
};

} // namespace dsp::convolver
