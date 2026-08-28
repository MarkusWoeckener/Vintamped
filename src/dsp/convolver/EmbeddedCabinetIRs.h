#pragma once

#include "dsp/circuits/RigEnums.h"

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
 * @brief Embedded reference cabinet impulse responses for all 5 factory rigs.
 * 
 * Provides calibrated dual-mic acoustic imaging:
 *   - Left channel: On-axis dynamic mic (SM57 @ cap-edge) for tight punch & bite
 *   - Right channel: Off-axis ribbon mic (R-121 @ cone-center) with natural micro-delay (~0.25 ms) & smooth warmth
 * 
 * Pure C++20, Zero-Heap, allocation-free, inlined.
 */
class EmbeddedCabinetIRs {
public:
    static constexpr size_t kIrLength = 512;

    /**
     * @brief Generate and return stereo impulse response for the specified cabinet.
     */
    static StereoIRView getStereoIR(dsp::circuits::CabType cab, double sampleRate) noexcept {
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

        float fRes = 95.0f;
        float qRes = 3.5f;
        float fPeak = 2600.0f;
        float qPeak = 3.5f;
        float fCut = 4800.0f;
        float decay = 140.0f;

        switch (cab) {
            case dsp::circuits::CabType::Greenback4x12:
                fRes = 95.0f;  qRes = 3.5f; fPeak = 2600.0f; qPeak = 3.5f; fCut = 4800.0f; decay = 140.0f; break;
            case dsp::circuits::CabType::Tweed4x10:
                fRes = 115.0f; qRes = 2.5f; fPeak = 3200.0f; qPeak = 3.0f; fCut = 5400.0f; decay = 180.0f; break;
            case dsp::circuits::CabType::Deluxe1x12:
                fRes = 80.0f;  qRes = 2.0f; fPeak = 3600.0f; qPeak = 2.8f; fCut = 5100.0f; decay = 160.0f; break;
            case dsp::circuits::CabType::Vintage30_4x12:
                fRes = 105.0f; qRes = 4.0f; fPeak = 2400.0f; qPeak = 4.5f; fCut = 5200.0f; decay = 130.0f; break;
            case dsp::circuits::CabType::BlueAlnico2x12:
                fRes = 85.0f;  qRes = 2.8f; fPeak = 3800.0f; qPeak = 4.0f; fCut = 5800.0f; decay = 150.0f; break;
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

            // Left (SM57 on-axis direct)
            const double frontL = (n == 0) ? 1.0 : (std::sin(wCut * t) / (wCut * t));
            const double bassL = 0.45 * std::sin(wRes * t) * std::exp(-t * (static_cast<double>(fRes) / static_cast<double>(qRes) * std::numbers::pi));
            const double presL = 0.65 * std::sin(wPeak * t) * std::exp(-t * (static_cast<double>(fPeak) / static_cast<double>(qPeak) * std::numbers::pi));
            outL[n] = static_cast<float>(envL * (frontL * 0.80 + bassL + presL));

            // Right (R-121 ribbon off-axis with micro-delay & warm low-mid presence)
            if (n >= ribbonDelaySamples) {
                const double tR = static_cast<double>(n - ribbonDelaySamples) * dt;
                const double envR = std::exp(-static_cast<double>(decay * 0.90f) * tR);
                const double frontR = (n == ribbonDelaySamples) ? 0.90 : (std::sin((wCut * 0.85) * tR) / ((wCut * 0.85) * tR));
                const double bassR = 0.55 * std::sin(wRes * tR) * std::exp(-tR * (static_cast<double>(fRes) / static_cast<double>(qRes) * std::numbers::pi));
                const double presR = 0.45 * std::sin((wPeak * 0.92) * tR) * std::exp(-tR * (static_cast<double>(fPeak) / static_cast<double>(qPeak) * std::numbers::pi));
                outR[n] = static_cast<float>(envR * (frontR * 0.75 + bassR + presR));
            }
        }

        // DC offset removal and peak normalization
        normalizeAndRemoveDC(outL, nSamples);
        normalizeAndRemoveDC(outR, nSamples);
    }

private:
    static void normalizeAndRemoveDC(float* buffer, size_t length) noexcept {
        if (buffer == nullptr || length == 0) return;

        double sum = 0.0;
        for (size_t i = 0; i < length; ++i) {
            sum += buffer[i];
        }
        const float dc = static_cast<float>(sum / static_cast<double>(length));

        float maxPeak = 0.0f;
        for (size_t i = 0; i < length; ++i) {
            buffer[i] -= dc;
            maxPeak = std::max(maxPeak, std::abs(buffer[i]));
        }

        if (maxPeak > 1.0e-6f) {
            const float invPeak = 1.0f / maxPeak;
            for (size_t i = 0; i < length; ++i) {
                buffer[i] *= invPeak;
            }
        }
    }
};

} // namespace dsp::convolver
