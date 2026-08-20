#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <vector>

#if defined(__AVX2__) || (defined(_MSVC_LANG) && defined(__AVX2__))
#include <immintrin.h>
#define WDF_USE_AVX2 1
#else
#define WDF_USE_AVX2 0
#endif

namespace dsp::convolver {

/**
 * @brief High-performance, allocation-free Power-of-2 Complex FFT / IFFT (Cooley-Tukey Radix-2).
 */
template <size_t N>
class FastFFT {
public:
    static_assert((N & (N - 1)) == 0 && N >= 4, "FFT size N must be a power of 2 >= 4");

    FastFFT() noexcept {
        initTables();
    }

    /**
     * @brief Forward Complex FFT: X[k] = sum_{n=0}^{N-1} x[n] * exp(-j * 2 * pi * k * n / N)
     */
    void forward(const float* inReal, const float* inImag, float* outReal, float* outImag) const noexcept {
        // 1. Bit-reversal permutation
        for (size_t i = 0; i < N; ++i) {
            const size_t rev = bitRevTable_[i];
            outReal[i] = inReal[rev];
            outImag[i] = (inImag != nullptr) ? inImag[rev] : 0.0f;
        }

        // 2. Cooley-Tukey Butterfly Stages
        for (size_t len = 2; len <= N; len <<= 1) {
            const size_t halfLen = len >> 1;
            const size_t step = N / len;

            for (size_t i = 0; i < N; i += len) {
                for (size_t j = 0; j < halfLen; ++j) {
                    const size_t twiddleIdx = j * step;
                    const float cosW = twiddleCos_[twiddleIdx];
                    const float sinW = -twiddleSin_[twiddleIdx]; // Forward: exp(-j * ...)

                    const size_t uIdx = i + j;
                    const size_t vIdx = i + j + halfLen;

                    const float uR = outReal[uIdx];
                    const float uI = outImag[uIdx];
                    const float vR = outReal[vIdx];
                    const float vI = outImag[vIdx];

                    // Complex multiply: t = w * v
                    const float tR = vR * cosW - vI * sinW;
                    const float tI = vR * sinW + vI * cosW;

                    outReal[uIdx] = uR + tR;
                    outImag[uIdx] = uI + tI;
                    outReal[vIdx] = uR - tR;
                    outImag[vIdx] = uI - tI;
                }
            }
        }
    }

    /**
     * @brief Inverse Complex FFT: x[n] = (1/N) * sum_{k=0}^{N-1} X[k] * exp(+j * 2 * pi * k * n / N)
     */
    void inverse(const float* inReal, const float* inImag, float* outReal, float* outImag) const noexcept {
        // 1. Bit-reversal permutation
        for (size_t i = 0; i < N; ++i) {
            const size_t rev = bitRevTable_[i];
            outReal[i] = inReal[rev];
            outImag[i] = inImag[rev];
        }

        // 2. Butterfly Stages with conjugated twiddles (+sinW)
        for (size_t len = 2; len <= N; len <<= 1) {
            const size_t halfLen = len >> 1;
            const size_t step = N / len;

            for (size_t i = 0; i < N; i += len) {
                for (size_t j = 0; j < halfLen; ++j) {
                    const size_t twiddleIdx = j * step;
                    const float cosW = twiddleCos_[twiddleIdx];
                    const float sinW = twiddleSin_[twiddleIdx]; // Inverse: exp(+j * ...)

                    const size_t uIdx = i + j;
                    const size_t vIdx = i + j + halfLen;

                    const float uR = outReal[uIdx];
                    const float uI = outImag[uIdx];
                    const float vR = outReal[vIdx];
                    const float vI = outImag[vIdx];

                    const float tR = vR * cosW - vI * sinW;
                    const float tI = vR * sinW + vI * cosW;

                    outReal[uIdx] = uR + tR;
                    outImag[uIdx] = uI + tI;
                    outReal[vIdx] = uR - tR;
                    outImag[vIdx] = uI - tI;
                }
            }
        }

        // 3. Normalization by 1/N
        constexpr float invN = 1.0f / static_cast<float>(N);
        for (size_t i = 0; i < N; ++i) {
            outReal[i] *= invN;
            outImag[i] *= invN;
        }
    }

private:
    void initTables() noexcept {
        // Precalculate bit-reversal table
        size_t numBits = 0;
        while ((size_t(1) << numBits) < N) {
            ++numBits;
        }

        for (size_t i = 0; i < N; ++i) {
            size_t rev = 0;
            size_t val = i;
            for (size_t b = 0; b < numBits; ++b) {
                rev = (rev << 1) | (val & 1);
                val >>= 1;
            }
            bitRevTable_[i] = rev;
        }

        // Precalculate twiddle factors W_N^k = exp(-j * 2 * pi * k / N)
        for (size_t k = 0; k < N; ++k) {
            const double angle = 2.0 * std::numbers::pi * static_cast<double>(k) / static_cast<double>(N);
            twiddleCos_[k] = static_cast<float>(std::cos(angle));
            twiddleSin_[k] = static_cast<float>(std::sin(angle));
        }
    }

    std::array<size_t, N> bitRevTable_{};
    std::array<float, N> twiddleCos_{};
    std::array<float, N> twiddleSin_{};
};

/**
 * @brief Zero-Latency Uniform Partitioned Convolution Engine (Head FIR + Tail Overlap-Save FFT).
 * 
 * Partitioning:
 *  - Head Partition (B = 64 Samples): Direct time-domain FIR convolution (0 Samples Latency).
 *  - Tail Partitions (k = 1..K-1, B = 64 Samples each): Overlap-Save frequency-domain convolution (FFT size 2B = 128).
 * 
 * Features:
 *  - Deterministic Zero-Latency (0 samples delay)
 *  - Zero heap allocations in audio thread (real-time safe, noexcept, inline)
 *  - AVX2 / FMA SIMD accelerated time-domain dot products & frequency MACs
 *  - Supports arbitrary buffer sizes (1 sample to 4096 samples)
 */
class PartitionedConvolver {
public:
    static constexpr size_t kBlockSize = 64;           // Partition block size B
    static constexpr size_t kFftSize = 2 * kBlockSize; // FFT size N = 128
    static constexpr size_t kDefaultMaxIrLength = 8192;// Default max IR length (~170ms @ 48kHz)

    PartitionedConvolver() noexcept {
        prepare(kBlockSize, kDefaultMaxIrLength);
    }

    explicit PartitionedConvolver(size_t maxBlockSize, size_t maxIrLength = kDefaultMaxIrLength) noexcept {
        prepare(maxBlockSize, maxIrLength);
    }

    /**
     * @brief Pre-allocate all ring buffers, spectra, and frequency-domain delay lines.
     * Real-time safe setup: Call once from prepareToPlay() / audio thread initialization.
     */
    void prepare(size_t /*maxBlockSize*/, size_t maxIrLength = kDefaultMaxIrLength) noexcept {
        maxIrLength_ = std::max(maxIrLength, kBlockSize);
        maxTailPartitions_ = (maxIrLength_ + kBlockSize - 1) / kBlockSize;
        if (maxTailPartitions_ > 0) {
            maxTailPartitions_ -= 1; // Tail excludes head partition
        }

        // Allocate Head Time-Domain IR buffer
        headIr_.assign(kBlockSize, 0.0f);

        // Allocate Tail Frequency Partitions
        tailFreqReal_.assign(maxTailPartitions_, std::vector<float>(kFftSize, 0.0f));
        tailFreqImag_.assign(maxTailPartitions_, std::vector<float>(kFftSize, 0.0f));

        // Allocate Frequency-Domain Delay Line (FDL)
        numFdlSlots_ = maxTailPartitions_ + 2;
        fdlReal_.assign(numFdlSlots_, std::vector<float>(kFftSize, 0.0f));
        fdlImag_.assign(numFdlSlots_, std::vector<float>(kFftSize, 0.0f));

        // Scratch buffers for FFT & accumulation
        timeScratchReal_.assign(kFftSize, 0.0f);
        timeScratchImag_.assign(kFftSize, 0.0f);
        accumReal_.assign(kFftSize, 0.0f);
        accumImag_.assign(kFftSize, 0.0f);

        // Time domain block buffers
        prevInputBlock_.assign(kBlockSize, 0.0f);
        currInputBlock_.assign(kBlockSize, 0.0f);
        tailOutputBlock_.assign(kBlockSize, 0.0f);

        // Circular input history for zero-latency head convolution
        historySize_ = 256; // Power of 2 >= 2 * kBlockSize
        historyMask_ = historySize_ - 1;
        inputHistory_.assign(historySize_, 0.0f);

        // Set default impulse response (clean delta impulse)
        loadDeltaImpulse();
        reset();
    }

    /**
     * @brief Reset internal delay lines and state without deallocating memory.
     */
    void reset() noexcept {
        std::fill(inputHistory_.begin(), inputHistory_.end(), 0.0f);
        std::fill(prevInputBlock_.begin(), prevInputBlock_.end(), 0.0f);
        std::fill(currInputBlock_.begin(), currInputBlock_.end(), 0.0f);
        std::fill(tailOutputBlock_.begin(), tailOutputBlock_.end(), 0.0f);

        for (auto& slot : fdlReal_) {
            std::fill(slot.begin(), slot.end(), 0.0f);
        }
        for (auto& slot : fdlImag_) {
            std::fill(slot.begin(), slot.end(), 0.0f);
        }

        headWriteIndex_ = 0;
        intraBlockPos_ = 0;
        fdlWriteIndex_ = 0;
    }

    /**
     * @brief Load and partition an impulse response.
     * Peak-normalizes and transforms tail segments to frequency domain.
     * 
     * @param irData Pointer to float audio samples of the impulse response.
     * @param irLength Number of samples in the IR.
     */
    void loadImpulseResponse(const float* irData, size_t irLength) noexcept {
        if (irData == nullptr || irLength == 0) {
            loadDeltaImpulse();
            return;
        }

        const size_t effectiveLength = std::min(irLength, maxIrLength_);

        // Peak normalization
        float peak = 0.0f;
        for (size_t i = 0; i < effectiveLength; ++i) {
            peak = std::max(peak, std::abs(irData[i]));
        }
        const float normFactor = (peak > 1.0e-9f) ? (1.0f / peak) : 1.0f;

        // 1. Head Partition (Partition 0, length B = 64 samples)
        std::fill(headIr_.begin(), headIr_.end(), 0.0f);
        const size_t headCount = std::min(effectiveLength, kBlockSize);
        for (size_t i = 0; i < headCount; ++i) {
            headIr_[i] = irData[i] * normFactor;
        }

        // 2. Tail Partitions (Partition k = 1..K-1, length B = 64 samples each)
        if (effectiveLength > kBlockSize) {
            const size_t tailSamples = effectiveLength - kBlockSize;
            numTailPartitions_ = (tailSamples + kBlockSize - 1) / kBlockSize;
            numTailPartitions_ = std::min(numTailPartitions_, maxTailPartitions_);

            for (size_t k = 1; k <= numTailPartitions_; ++k) {
                // Zero-pad partition k to length N = 128 (first B samples = IR segment, rest = 0)
                std::fill(timeScratchReal_.begin(), timeScratchReal_.end(), 0.0f);
                std::fill(timeScratchImag_.begin(), timeScratchImag_.end(), 0.0f);

                const size_t startSample = k * kBlockSize;
                for (size_t m = 0; m < kBlockSize; ++m) {
                    const size_t irIdx = startSample + m;
                    if (irIdx < effectiveLength) {
                        timeScratchReal_[m] = irData[irIdx] * normFactor;
                    }
                }

                // Compute and store partition spectrum H_k
                fft_.forward(timeScratchReal_.data(), timeScratchImag_.data(),
                             tailFreqReal_[k - 1].data(), tailFreqImag_[k - 1].data());
            }
        } else {
            numTailPartitions_ = 0;
        }

        reset();
    }

    /**
     * @brief Load a synthetic unit delta impulse response (unity pass-through).
     */
    void loadDeltaImpulse() noexcept {
        std::fill(headIr_.begin(), headIr_.end(), 0.0f);
        headIr_[0] = 1.0f;
        numTailPartitions_ = 0;
        reset();
    }

    /**
     * @brief Process a single audio sample (Zero-Heap, noexcept, inline, 0 samples latency).
     */
    [[nodiscard]] inline float processSample(float in) noexcept {
        // Store input sample
        currInputBlock_[intraBlockPos_] = in;
        inputHistory_[headWriteIndex_] = in;

        // --- 1. Direct Time-Domain Head Convolution (AVX2 Accelerated) ---
        float headOut = 0.0f;
#if WDF_USE_AVX2
        __m256 sum256 = _mm256_setzero_ps();
        for (size_t m = 0; m < kBlockSize; m += 8) {
            const __m256 hVec = _mm256_loadu_ps(&headIr_[m]);
            alignas(32) float xBuf[8];
            for (size_t j = 0; j < 8; ++j) {
                const size_t idx = (headWriteIndex_ + historySize_ - (m + j)) & historyMask_;
                xBuf[j] = inputHistory_[idx];
            }
            const __m256 xVec = _mm256_load_ps(xBuf);
            sum256 = _mm256_fmadd_ps(hVec, xVec, sum256);
        }
        __m128 lo = _mm256_castps256_ps128(sum256);
        __m128 hi = _mm256_extractf128_ps(sum256, 1);
        __m128 sum128 = _mm_add_ps(lo, hi);
        sum128 = _mm_hadd_ps(sum128, sum128);
        sum128 = _mm_hadd_ps(sum128, sum128);
        headOut = _mm_cvtss_f32(sum128);
#else
        for (size_t m = 0; m < kBlockSize; ++m) {
            const size_t idx = (headWriteIndex_ + historySize_ - m) & historyMask_;
            headOut += headIr_[m] * inputHistory_[idx];
        }
#endif

        // --- 2. Combine Head Output + Tail Output from Previous Block FFT ---
        const float tailOut = (numTailPartitions_ > 0) ? tailOutputBlock_[intraBlockPos_] : 0.0f;
        const float out = headOut + tailOut;

        // --- 3. Advance Indices ---
        headWriteIndex_ = (headWriteIndex_ + 1) & historyMask_;
        ++intraBlockPos_;

        // --- 4. Block Boundary: Trigger Frequency-Domain Tail Update ---
        if (intraBlockPos_ == kBlockSize) {
            processTailBlock();
        }

        return out;
    }

    /**
     * @brief Process an audio block of arbitrary size (Zero-Heap, noexcept, inline).
     */
    inline void processBlock(const float* in, float* out, size_t numSamples) noexcept {
        if (in == nullptr || out == nullptr || numSamples == 0) {
            return;
        }

        for (size_t i = 0; i < numSamples; ++i) {
            out[i] = processSample(in[i]);
        }
    }

    [[nodiscard]] inline size_t getNumTailPartitions() const noexcept { return numTailPartitions_; }
    [[nodiscard]] inline size_t getMaxIrLength() const noexcept { return maxIrLength_; }

private:
    /**
     * @brief Compute frequency-domain Overlap-Save convolution for tail partitions.
     * Evaluates X_curr = FFT([prevInputBlock, currInputBlock]), accumulates H_k * X_{p-k},
     * and IFFTs to produce the next block's tailOutputBlock_.
     */
    inline void processTailBlock() noexcept {
        if (numTailPartitions_ == 0) {
            prevInputBlock_ = currInputBlock_;
            intraBlockPos_ = 0;
            return;
        }

        // 1. Prepare Overlap-Save 2B time block: [prevInputBlock, currInputBlock]
        std::copy_n(prevInputBlock_.data(), kBlockSize, timeScratchReal_.data());
        std::copy_n(currInputBlock_.data(), kBlockSize, timeScratchReal_.data() + kBlockSize);
        std::fill_n(timeScratchImag_.data(), kFftSize, 0.0f);

        // 2. Forward FFT: X_p = FFT([x_{p-1}, x_p])
        fft_.forward(timeScratchReal_.data(), timeScratchImag_.data(),
                     fdlReal_[fdlWriteIndex_].data(), fdlImag_[fdlWriteIndex_].data());

        // 3. Frequency-domain multiplication and accumulation: Y = sum_{k=1}^{K-1} H_k * X_{p - k + 1}
        std::fill_n(accumReal_.data(), kFftSize, 0.0f);
        std::fill_n(accumImag_.data(), kFftSize, 0.0f);

        for (size_t k = 1; k <= numTailPartitions_; ++k) {
            const size_t delay = k - 1;
            const size_t fdlIdx = (fdlWriteIndex_ + numFdlSlots_ - delay) % numFdlSlots_;

            const float* hr = tailFreqReal_[k - 1].data();
            const float* hi = tailFreqImag_[k - 1].data();
            const float* xr = fdlReal_[fdlIdx].data();
            const float* xi = fdlImag_[fdlIdx].data();
            float* ar = accumReal_.data();
            float* ai = accumImag_.data();

#if WDF_USE_AVX2
            for (size_t bin = 0; bin < kFftSize; bin += 8) {
                const __m256 h_r = _mm256_loadu_ps(&hr[bin]);
                const __m256 h_i = _mm256_loadu_ps(&hi[bin]);
                const __m256 x_r = _mm256_loadu_ps(&xr[bin]);
                const __m256 x_i = _mm256_loadu_ps(&xi[bin]);

                __m256 a_r = _mm256_loadu_ps(&ar[bin]);
                __m256 a_i = _mm256_loadu_ps(&ai[bin]);

                // Complex multiply: (hr * xr - hi * xi) + j (hr * xi + hi * xr)
                const __m256 prod_r = _mm256_fmsub_ps(h_r, x_r, _mm256_mul_ps(h_i, x_i));
                const __m256 prod_i = _mm256_fmadd_ps(h_r, x_i, _mm256_mul_ps(h_i, x_r));

                a_r = _mm256_add_ps(a_r, prod_r);
                a_i = _mm256_add_ps(a_i, prod_i);

                _mm256_storeu_ps(&ar[bin], a_r);
                _mm256_storeu_ps(&ai[bin], a_i);
            }
#else
            for (size_t bin = 0; bin < kFftSize; ++bin) {
                ar[bin] += hr[bin] * xr[bin] - hi[bin] * xi[bin];
                ai[bin] += hr[bin] * xi[bin] + hi[bin] * xr[bin];
            }
#endif
        }

        // 4. Inverse FFT
        fft_.inverse(accumReal_.data(), accumImag_.data(),
                     timeScratchReal_.data(), timeScratchImag_.data());

        // 5. Overlap-Save: Second half [B..2B-1] contains the exact linear convolution tail for next block
        std::copy_n(timeScratchReal_.data() + kBlockSize, kBlockSize, tailOutputBlock_.data());

        // 6. Update FDL & intra-block state
        prevInputBlock_ = currInputBlock_;
        fdlWriteIndex_ = (fdlWriteIndex_ + 1) % numFdlSlots_;
        intraBlockPos_ = 0;
    }

    FastFFT<kFftSize> fft_{};

    size_t maxIrLength_ = kDefaultMaxIrLength;
    size_t maxTailPartitions_ = 0;
    size_t numTailPartitions_ = 0;

    // Head partition FIR
    std::vector<float> headIr_;

    // Tail frequency-domain partitions H_k
    std::vector<std::vector<float>> tailFreqReal_;
    std::vector<std::vector<float>> tailFreqImag_;

    // Frequency-domain delay line (FDL)
    size_t numFdlSlots_ = 0;
    size_t fdlWriteIndex_ = 0;
    std::vector<std::vector<float>> fdlReal_;
    std::vector<std::vector<float>> fdlImag_;

    // Scratch buffers
    std::vector<float> timeScratchReal_;
    std::vector<float> timeScratchImag_;
    std::vector<float> accumReal_;
    std::vector<float> accumImag_;

    // Block buffers
    std::vector<float> prevInputBlock_;
    std::vector<float> currInputBlock_;
    std::vector<float> tailOutputBlock_;

    // Direct head convolution circular history
    size_t historySize_ = 256;
    size_t historyMask_ = 255;
    size_t headWriteIndex_ = 0;
    std::vector<float> inputHistory_;

    size_t intraBlockPos_ = 0;
};

} // namespace dsp::convolver
