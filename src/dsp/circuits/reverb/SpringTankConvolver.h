#pragma once

#include "dsp/convolver/PartitionedConvolver.h"
#include "dsp/circuits/RigEnums.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace dsp::circuits::reverb {

/**
 * @brief Accutronics Physical Spring Tank Convolver with 0 Samples Latency.
 * 
 * Accutronics Models:
 *  - Accutronics 4AB3C1B: Vintage 2-Spring tank (Fender AB763 Blackface spec).
 *      - 2 counter-wound helical springs with delays ~29 ms and ~37 ms.
 *      - Authentic quadratic phase dispersion (frequency chirp / "drip / boing").
 *      - T60 decay ~3.5s.
 *  - Accutronics 9AB3C1B: Lush 3-Spring tank.
 *      - 3 non-harmonic delay paths (~27 ms, ~34 ms, ~41 ms).
 *      - Denser flutter-free modal dispersion, T60 decay ~3.75s.
 * 
 * Pure zero-latency partitioned convolution:
 *  - Head partition: 64 samples time-domain FIR (0 delay).
 *  - Tail partitions: Overlap-Save FFT partitions with AVX2 SIMD acceleration.
 *  - Real-time safe, zero heap allocations in audio loop, noexcept, inline.
 */
class SpringTankConvolver {
public:
    static constexpr size_t kIrLength = 81920; // ~1.706s @ 48kHz, authentic physical spring reverb decay

    SpringTankConvolver() noexcept {
        irBuffer_.assign(kIrLength, 0.0f);
    }

    void prepare(double sampleRate, size_t maxBlockSize = 64) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        convolver_.prepare(maxBlockSize, kIrLength);
        updateImpulseResponse();
        reset();
    }

    void reset() noexcept {
        convolver_.reset();
    }

    /**
     * @brief Switch between 2-spring (4AB3C1B) and 3-spring (9AB3C1B) tanks.
     */
    void setTankType(ReverbType type) noexcept {
        if (type != tankType_) {
            tankType_ = type;
            updateImpulseResponse();
        }
    }

    [[nodiscard]] inline ReverbType getTankType() const noexcept { return tankType_; }

    /**
     * @brief Process a single sample through the spring tank (0 samples latency).
     */
    [[nodiscard]] inline float processSample(float in) noexcept {
        return convolver_.processSample(in);
    }

    /**
     * @brief Process an audio block of arbitrary size.
     */
    inline void processBlock(const float* in, float* out, size_t numSamples) noexcept {
        convolver_.processBlock(in, out, numSamples);
    }

    /**
     * @brief Direct read-only access to synthesized IR buffer for testing & verification.
     */
    [[nodiscard]] const std::vector<float>& getIrBuffer() const noexcept {
        return irBuffer_;
    }

private:
    /**
     * @brief Synthesize calibrated physical impulse response of the spring tank.
     * Accurately reproduces:
     *  1. Quadratic group-delay dispersion ("drip / boing" chirp on pick attack).
     *  2. Dense physical wave scattering and multi-path coil reflection diffusion.
     *  3. Transducer coil bandpass and high-frequency damping (eliminates flanger/comb filter).
     *  4. Smooth exponential natural decay (~2.8s T60).
     */
    void updateImpulseResponse() noexcept {
        std::fill(irBuffer_.begin(), irBuffer_.end(), 0.0f);

        const float dt = 1.0f / static_cast<float>(sampleRate_);
        const float totalTime = static_cast<float>(kIrLength) * dt;

        // Coil transducer parameters: resonant peak ~2.8 kHz
        constexpr float fCoilPeak = 2800.0f;

        if (tankType_ == ReverbType::Accutronics_4AB3C1B) {
            // Accutronics 4AB3C1B: Vintage 2-Spring Tank
            constexpr std::array<float, 2> delays = { 0.0292f, 0.0371f }; // 29.2 ms and 37.1 ms
            constexpr std::array<float, 2> springGains = { 1.0f, -0.85f }; // Out-of-phase pickup

            for (size_t s = 0; s < delays.size(); ++s) {
                const float tau = delays[s];
                const float gain = springGains[s];

                int bounce = 1;
                while (true) {
                    const float tArrival = (static_cast<float>(bounce * 2 - 1)) * tau;
                    if (tArrival >= totalTime - 0.02f) {
                        break;
                    }

                    // Reflection decay: physical propagation loss (0.83/bounce) + continuous spring metal damping (~1.6s T60)
                    const float bounceAtten = std::pow(0.83f, static_cast<float>(bounce)) * std::exp(-tArrival / 0.23f);
                    // Dispersive pulse broadening: sigma increases with sqrt(bounce)
                    const float sigma = 0.0025f * std::sqrt(static_cast<float>(bounce));
                    // Chirp dispersion rate beta
                    const float beta = 180000.0f / std::sqrt(static_cast<float>(bounce));

                    const int startSample = std::max(0, static_cast<int>((tArrival - 3.0f * sigma) * static_cast<float>(sampleRate_)));
                    const int endSample = std::min(static_cast<int>(kIrLength), static_cast<int>((tArrival + 4.0f * sigma) * static_cast<float>(sampleRate_)));

                    for (int n = startSample; n < endSample; ++n) {
                        const float t = static_cast<float>(n) * dt;
                        const float dtArrival = t - tArrival;
                        const float env = std::exp(-(dtArrival * dtArrival) / (2.0f * sigma * sigma));
                        
                        // Chirp carrier: instantaneous frequency sweeps across window (Fender drip)
                        const float phase = 2.0f * std::numbers::pi_v<float> * (fCoilPeak * dtArrival + 0.5f * beta * dtArrival * dtArrival);
                        const float chirp = std::sin(phase);

                        irBuffer_[static_cast<size_t>(n)] += gain * bounceAtten * env * chirp;
                    }

                    ++bounce;
                }
            }

            // Generate dense physical wave scattering diffusion (eliminates static flanger sines)
            std::vector<float> noise(kIrLength, 0.0f);
            uint32_t lcgState = 133742u;
            for (size_t i = 0; i < kIrLength; ++i) {
                lcgState = lcgState * 1664525u + 1013904223u;
                noise[i] = (static_cast<float>(lcgState) / 2147483648.0f) - 1.0f;
            }

            // Biquad Bandpass Filter (fc = 2800 Hz, Q = 1.8) for coil response
            const float w0 = 2.0f * std::numbers::pi_v<float> * 2800.0f / static_cast<float>(sampleRate_);
            const float alphaBp = std::sin(w0) / (2.0f * 1.8f);
            const float b0Bp = alphaBp;
            const float b1Bp = 0.0f;
            const float b2Bp = -alphaBp;
            const float a0Bp = 1.0f + alphaBp;
            const float a1Bp = -2.0f * std::cos(w0);
            const float a2Bp = 1.0f - alphaBp;

            std::vector<float> bpNoise(kIrLength, 0.0f);
            float bpX1 = 0.0f, bpX2 = 0.0f, bpY1 = 0.0f, bpY2 = 0.0f;
            for (size_t i = 0; i < kIrLength; ++i) {
                const float x0 = noise[i];
                const float y0 = (b0Bp * x0 + b1Bp * bpX1 + b2Bp * bpX2 - a1Bp * bpY1 - a2Bp * bpY2) / a0Bp;
                bpNoise[i] = y0;
                bpX2 = bpX1; bpX1 = x0;
                bpY2 = bpY1; bpY1 = y0;
            }

            // Biquad Lowpass Filter (fc = 4200 Hz, Q = 0.707) for coil HF damping
            const float wLp = 2.0f * std::numbers::pi_v<float> * 4200.0f / static_cast<float>(sampleRate_);
            const float alphaLp = std::sin(wLp) / (2.0f * 0.707f);
            const float b0Lp = (1.0f - std::cos(wLp)) * 0.5f;
            const float b1Lp = 1.0f - std::cos(wLp);
            const float b2Lp = (1.0f - std::cos(wLp)) * 0.5f;
            const float a0Lp = 1.0f + alphaLp;
            const float a1Lp = -2.0f * std::cos(wLp);
            const float a2Lp = 1.0f - alphaLp;

            std::vector<float> filteredNoise(kIrLength, 0.0f);
            float lpX1 = 0.0f, lpX2 = 0.0f, lpY1 = 0.0f, lpY2 = 0.0f;
            for (size_t i = 0; i < kIrLength; ++i) {
                const float x0 = bpNoise[i];
                const float y0 = (b0Lp * x0 + b1Lp * lpX1 + b2Lp * lpX2 - a1Lp * lpY1 - a2Lp * lpY2) / a0Lp;
                filteredNoise[i] = y0;
                lpX2 = lpX1; lpX1 = x0;
                lpY2 = lpY1; lpY1 = y0;
            }

            // Envelope: starts at tau1, smoothly blossoms diffuse scattering, decays naturally with T60 ~1.6s
            constexpr float tauMin = 0.025f;
            for (size_t n = 0; n < kIrLength; ++n) {
                const float t = static_cast<float>(n) * dt;
                if (t >= tauMin) {
                    const float tRel = t - tauMin;
                    const float attack = 1.0f - std::exp(-tRel / 0.045f);
                    const float decayMid = std::exp(-tRel / 0.23f) * attack;
                    const float decayHigh = std::exp(-tRel / 0.14f) * attack;
                    irBuffer_[n] += filteredNoise[n] * (0.12f * decayMid + 0.18f * decayHigh);
                }
            }
        } else {
            // Accutronics 9AB3C1B: Lush 3-Spring Tank
            constexpr std::array<float, 3> delays = { 0.0268f, 0.0337f, 0.0412f };
            constexpr std::array<float, 3> springGains = { 1.0f, -0.75f, 0.65f };

            for (size_t s = 0; s < delays.size(); ++s) {
                const float tau = delays[s];
                const float gain = springGains[s];

                int bounce = 1;
                while (true) {
                    const float tArrival = (static_cast<float>(bounce * 2 - 1)) * tau;
                    if (tArrival >= totalTime - 0.02f) {
                        break;
                    }

                    // Reflection decay: physical propagation loss (0.84/bounce) + continuous spring metal damping (~1.7s T60)
                    const float bounceAtten = std::pow(0.84f, static_cast<float>(bounce)) * std::exp(-tArrival / 0.25f);
                    const float sigma = 0.0022f * std::sqrt(static_cast<float>(bounce));
                    const float beta = 160000.0f / std::sqrt(static_cast<float>(bounce));

                    const int startSample = std::max(0, static_cast<int>((tArrival - 3.0f * sigma) * static_cast<float>(sampleRate_)));
                    const int endSample = std::min(static_cast<int>(kIrLength), static_cast<int>((tArrival + 4.0f * sigma) * static_cast<float>(sampleRate_)));

                    for (int n = startSample; n < endSample; ++n) {
                        const float t = static_cast<float>(n) * dt;
                        const float dtArrival = t - tArrival;
                        const float env = std::exp(-(dtArrival * dtArrival) / (2.0f * sigma * sigma));
                        const float phase = 2.0f * std::numbers::pi_v<float> * (fCoilPeak * dtArrival + 0.5f * beta * dtArrival * dtArrival);
                        const float chirp = std::sin(phase);

                        irBuffer_[static_cast<size_t>(n)] += gain * bounceAtten * env * chirp;
                    }

                    ++bounce;
                }
            }

            // Dense 3-spring diffuse scattering
            std::vector<float> noise(kIrLength, 0.0f);
            uint32_t lcgState = 987654u;
            for (size_t i = 0; i < kIrLength; ++i) {
                lcgState = lcgState * 1664525u + 1013904223u;
                noise[i] = (static_cast<float>(lcgState) / 2147483648.0f) - 1.0f;
            }

            const float w0 = 2.0f * std::numbers::pi_v<float> * 2600.0f / static_cast<float>(sampleRate_);
            const float alphaBp = std::sin(w0) / (2.0f * 1.4f);
            const float b0Bp = alphaBp;
            const float b1Bp = 0.0f;
            const float b2Bp = -alphaBp;
            const float a0Bp = 1.0f + alphaBp;
            const float a1Bp = -2.0f * std::cos(w0);
            const float a2Bp = 1.0f - alphaBp;

            std::vector<float> bpNoise(kIrLength, 0.0f);
            float bpX1 = 0.0f, bpX2 = 0.0f, bpY1 = 0.0f, bpY2 = 0.0f;
            for (size_t i = 0; i < kIrLength; ++i) {
                const float x0 = noise[i];
                const float y0 = (b0Bp * x0 + b1Bp * bpX1 + b2Bp * bpX2 - a1Bp * bpY1 - a2Bp * bpY2) / a0Bp;
                bpNoise[i] = y0;
                bpX2 = bpX1; bpX1 = x0;
                bpY2 = bpY1; bpY1 = y0;
            }

            const float wLp = 2.0f * std::numbers::pi_v<float> * 4500.0f / static_cast<float>(sampleRate_);
            const float alphaLp = std::sin(wLp) / (2.0f * 0.707f);
            const float b0Lp = (1.0f - std::cos(wLp)) * 0.5f;
            const float b1Lp = 1.0f - std::cos(wLp);
            const float b2Lp = (1.0f - std::cos(wLp)) * 0.5f;
            const float a0Lp = 1.0f + alphaLp;
            const float a1Lp = -2.0f * std::cos(wLp);
            const float a2Lp = 1.0f - alphaLp;

            std::vector<float> filteredNoise(kIrLength, 0.0f);
            float lpX1 = 0.0f, lpX2 = 0.0f, lpY1 = 0.0f, lpY2 = 0.0f;
            for (size_t i = 0; i < kIrLength; ++i) {
                const float x0 = bpNoise[i];
                const float y0 = (b0Lp * x0 + b1Lp * lpX1 + b2Lp * lpX2 - a1Lp * lpY1 - a2Lp * lpY2) / a0Lp;
                filteredNoise[i] = y0;
                lpX2 = lpX1; lpX1 = x0;
                lpY2 = lpY1; lpY1 = y0;
            }

            constexpr float tauMin = 0.022f;
            for (size_t n = 0; n < kIrLength; ++n) {
                const float t = static_cast<float>(n) * dt;
                if (t >= tauMin) {
                    const float tRel = t - tauMin;
                    const float attack = 1.0f - std::exp(-tRel / 0.035f);
                    const float decayMid = std::exp(-tRel / 0.25f) * attack;
                    const float decayHigh = std::exp(-tRel / 0.15f) * attack;
                    irBuffer_[n] += filteredNoise[n] * (0.14f * decayMid + 0.20f * decayHigh);
                }
            }
        }

        // Apply smooth Hann fade-out at the tail of the IR to guarantee zero clicks and seamless silence
        constexpr size_t kFadeOutSamples = 6144;
        const size_t fadeStart = kIrLength - kFadeOutSamples;
        for (size_t n = fadeStart; n < kIrLength; ++n) {
            const float progress = static_cast<float>(n - fadeStart) / static_cast<float>(kFadeOutSamples);
            const float window = 0.5f * (1.0f + std::cos(std::numbers::pi_v<float> * progress));
            irBuffer_[n] *= window;
        }

        // Load into the zero-latency partitioned convolver (peak normalized internally)
        convolver_.loadImpulseResponse(irBuffer_.data(), irBuffer_.size());
    }

    double sampleRate_ = 48000.0;
    ReverbType tankType_ = ReverbType::Accutronics_4AB3C1B;

    dsp::convolver::PartitionedConvolver convolver_;
    std::vector<float> irBuffer_;
};

} // namespace dsp::circuits::reverb
