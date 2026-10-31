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
    static constexpr size_t kTailBins = 72;            // 9 AVX2 vectors: bins 0..63 in vectors 0..7, bin 64 in vector 8 padded to 72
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

        // Allocate Flat Contiguous Tail Frequency Partitions (packed 72 bins)
        tailFreqRealFlat_.assign(maxTailPartitions_ * kTailBins, 0.0f);
        tailFreqImagFlat_.assign(maxTailPartitions_ * kTailBins, 0.0f);

        // Allocate Flat Contiguous Frequency-Domain Delay Line (FDL) (packed 72 bins)
        numFdlSlots_ = maxTailPartitions_ + 2;
        fdlRealFlat_.assign(numFdlSlots_ * kTailBins, 0.0f);
        fdlImagFlat_.assign(numFdlSlots_ * kTailBins, 0.0f);

        // Scratch buffers for FFT & accumulation
        timeScratchReal_.assign(kFftSize, 0.0f);
        timeScratchImag_.assign(kFftSize, 0.0f);
        accumReal_.assign(kFftSize, 0.0f);
        accumImag_.assign(kFftSize, 0.0f);

        // Time domain block buffers
        prevInputBlock_.assign(kBlockSize, 0.0f);
        currInputBlock_.assign(kBlockSize, 0.0f);
        tailOutputBlock_.assign(kBlockSize, 0.0f);

        // Circular input history (mirrored 2x for contiguous AVX loads)
        historySize_ = 256;
        historyMask_ = historySize_ - 1;
        inputHistory2x_.assign(historySize_ * 2, 0.0f);

        // Set default impulse response (clean delta impulse)
        loadDeltaImpulse();
        reset();
    }

    /**
     * @brief Reset internal delay lines and state without deallocating memory.
     */
    void reset() noexcept {
        std::fill(inputHistory2x_.begin(), inputHistory2x_.end(), 0.0f);
        std::fill(prevInputBlock_.begin(), prevInputBlock_.end(), 0.0f);
        std::fill(currInputBlock_.begin(), currInputBlock_.end(), 0.0f);
        std::fill(tailOutputBlock_.begin(), tailOutputBlock_.end(), 0.0f);
        std::fill(fdlRealFlat_.begin(), fdlRealFlat_.end(), 0.0f);
        std::fill(fdlImagFlat_.begin(), fdlImagFlat_.end(), 0.0f);

        headWriteIndex_ = 0;
        intraBlockPos_ = 0;
        fdlWriteIndex_ = 0;
    }

    /**
     * @brief Load and partition an impulse response.
     * Optionally peak-normalizes (legacy default), then transforms tail segments.
     * Set normalizePeak=false for already calibrated/sample-rate-scaled responses.
     */
    void loadImpulseResponse(const float* irData, size_t irLength, bool normalizePeak = true) noexcept {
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
        const float normFactor = (normalizePeak && peak > 1.0e-9f) ? (1.0f / peak) : 1.0f;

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

            std::array<float, kFftSize> tmpFftReal{}, tmpFftImag{};

            for (size_t k = 1; k <= numTailPartitions_; ++k) {
                std::fill(timeScratchReal_.begin(), timeScratchReal_.end(), 0.0f);
                std::fill(timeScratchImag_.begin(), timeScratchImag_.end(), 0.0f);

                const size_t startSample = k * kBlockSize;
                for (size_t m = 0; m < kBlockSize; ++m) {
                    const size_t irIdx = startSample + m;
                    if (irIdx < effectiveLength) {
                        timeScratchReal_[m] = irData[irIdx] * normFactor;
                    }
                }

                fft_.forward(timeScratchReal_.data(), timeScratchImag_.data(),
                             tmpFftReal.data(), tmpFftImag.data());

                float* dstR = &tailFreqRealFlat_[(k - 1) * kTailBins];
                float* dstI = &tailFreqImagFlat_[(k - 1) * kTailBins];
                std::copy_n(tmpFftReal.data(), 65, dstR);
                std::fill_n(dstR + 65, 7, 0.0f);
                std::copy_n(tmpFftImag.data(), 65, dstI);
                std::fill_n(dstI + 65, 7, 0.0f);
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
        currInputBlock_[intraBlockPos_] = in;
        inputHistory2x_[headWriteIndex_] = in;
        inputHistory2x_[headWriteIndex_ + historySize_] = in;

        // --- 1. Direct Time-Domain Head Convolution (AVX2 Accelerated) ---
        float headOut = 0.0f;
#if WDF_USE_AVX2
        __m256 sum256 = _mm256_setzero_ps();
        const __m256i revMask = _mm256_set_epi32(0, 1, 2, 3, 4, 5, 6, 7);
        for (size_t m = 0; m < kBlockSize; m += 8) {
            const __m256 hVec = _mm256_loadu_ps(&headIr_[m]);
            const __m256 xRaw = _mm256_loadu_ps(&inputHistory2x_[headWriteIndex_ + historySize_ - m - 7]);
            const __m256 xVec = _mm256_permutevar8x32_ps(xRaw, revMask);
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
            headOut += headIr_[m] * inputHistory2x_[idx];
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

        // 2. Forward FFT into current FDL slot
        std::array<float, kFftSize> tmpFftReal{}, tmpFftImag{};
        fft_.forward(timeScratchReal_.data(), timeScratchImag_.data(), tmpFftReal.data(), tmpFftImag.data());

        float* fdlR = &fdlRealFlat_[fdlWriteIndex_ * kTailBins];
        float* fdlI = &fdlImagFlat_[fdlWriteIndex_ * kTailBins];
        std::copy_n(tmpFftReal.data(), 65, fdlR);
        std::fill_n(fdlR + 65, 7, 0.0f);
        std::copy_n(tmpFftImag.data(), 65, fdlI);
        std::fill_n(fdlI + 65, 7, 0.0f);

        std::fill_n(accumReal_.data(), kFftSize, 0.0f);
        std::fill_n(accumImag_.data(), kFftSize, 0.0f);

        // 3. Frequency-Domain Streaming MACs
        int curFdlSlot = static_cast<int>(fdlWriteIndex_);
        const int numSlots = static_cast<int>(numFdlSlots_);

#if WDF_USE_AVX2
        __m256 a0_r = _mm256_setzero_ps(), a0_i = _mm256_setzero_ps();
        __m256 a1_r = _mm256_setzero_ps(), a1_i = _mm256_setzero_ps();
        __m256 a2_r = _mm256_setzero_ps(), a2_i = _mm256_setzero_ps();
        __m256 a3_r = _mm256_setzero_ps(), a3_i = _mm256_setzero_ps();
        __m256 a4_r = _mm256_setzero_ps(), a4_i = _mm256_setzero_ps();
        __m256 a5_r = _mm256_setzero_ps(), a5_i = _mm256_setzero_ps();
        __m256 a6_r = _mm256_setzero_ps(), a6_i = _mm256_setzero_ps();
        __m256 a7_r = _mm256_setzero_ps(), a7_i = _mm256_setzero_ps();
        __m256 a8_r = _mm256_setzero_ps(), a8_i = _mm256_setzero_ps();

        const float* hBaseR = tailFreqRealFlat_.data();
        const float* hBaseI = tailFreqImagFlat_.data();

        for (size_t k = 1; k <= numTailPartitions_; ++k) {
            const float* xSlotR = &fdlRealFlat_[curFdlSlot * kTailBins];
            const float* xSlotI = &fdlImagFlat_[curFdlSlot * kTailBins];

            #define ACCUM_BIN(idx) \
            { \
                const __m256 hr = _mm256_loadu_ps(hBaseR + (idx)*8); \
                const __m256 hi = _mm256_loadu_ps(hBaseI + (idx)*8); \
                const __m256 xr = _mm256_loadu_ps(xSlotR + (idx)*8); \
                const __m256 xi = _mm256_loadu_ps(xSlotI + (idx)*8); \
                a##idx##_r = _mm256_fmadd_ps(hr, xr, a##idx##_r); \
                a##idx##_r = _mm256_fnmadd_ps(hi, xi, a##idx##_r); \
                a##idx##_i = _mm256_fmadd_ps(hr, xi, a##idx##_i); \
                a##idx##_i = _mm256_fmadd_ps(hi, xr, a##idx##_i); \
            }

            ACCUM_BIN(0); ACCUM_BIN(1); ACCUM_BIN(2); ACCUM_BIN(3);
            ACCUM_BIN(4); ACCUM_BIN(5); ACCUM_BIN(6); ACCUM_BIN(7);
            ACCUM_BIN(8);

            #undef ACCUM_BIN

            hBaseR += kTailBins;
            hBaseI += kTailBins;

            --curFdlSlot;
            if (curFdlSlot < 0) curFdlSlot = numSlots - 1;
        }

        _mm256_storeu_ps(&accumReal_[0],  a0_r); _mm256_storeu_ps(&accumImag_[0],  a0_i);
        _mm256_storeu_ps(&accumReal_[8],  a1_r); _mm256_storeu_ps(&accumImag_[8],  a1_i);
        _mm256_storeu_ps(&accumReal_[16], a2_r); _mm256_storeu_ps(&accumImag_[16], a2_i);
        _mm256_storeu_ps(&accumReal_[24], a3_r); _mm256_storeu_ps(&accumImag_[24], a3_i);
        _mm256_storeu_ps(&accumReal_[32], a4_r); _mm256_storeu_ps(&accumImag_[32], a4_i);
        _mm256_storeu_ps(&accumReal_[40], a5_r); _mm256_storeu_ps(&accumImag_[40], a5_i);
        _mm256_storeu_ps(&accumReal_[48], a6_r); _mm256_storeu_ps(&accumImag_[48], a6_i);
        _mm256_storeu_ps(&accumReal_[56], a7_r); _mm256_storeu_ps(&accumImag_[56], a7_i);

        float a8_r_arr[8];
        _mm256_storeu_ps(a8_r_arr, a8_r);
        accumReal_[64] = a8_r_arr[0];
        accumImag_[64] = 0.0f;

        // Mirror Hermitian conjugate spectrum for real IFFT: X[128 - k] = X*[k]
        for (size_t i = 1; i < 64; ++i) {
            accumReal_[128 - i] = accumReal_[i];
            accumImag_[128 - i] = -accumImag_[i];
        }
#else
        for (size_t k = 1; k <= numTailPartitions_; ++k) {
            const float* hr = &tailFreqRealFlat_[(k - 1) * kTailBins];
            const float* hi = &tailFreqImagFlat_[(k - 1) * kTailBins];
            const float* xr = &fdlRealFlat_[curFdlSlot * kTailBins];
            const float* xi = &fdlImagFlat_[curFdlSlot * kTailBins];

            for (size_t bin = 0; bin <= 64; ++bin) {
                accumReal_[bin] += hr[bin] * xr[bin] - hi[bin] * xi[bin];
                accumImag_[bin] += hr[bin] * xi[bin] + hi[bin] * xr[bin];
            }

            --curFdlSlot;
            if (curFdlSlot < 0) curFdlSlot = numSlots - 1;
        }

        accumImag_[64] = 0.0f;
        for (size_t i = 1; i < 64; ++i) {
            accumReal_[128 - i] = accumReal_[i];
            accumImag_[128 - i] = -accumImag_[i];
        }
#endif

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

    // Tail frequency-domain partitions H_k (flat contiguous memory)
    std::vector<float> tailFreqRealFlat_;
    std::vector<float> tailFreqImagFlat_;

    // Frequency-domain delay line (FDL) (flat contiguous memory)
    size_t numFdlSlots_ = 0;
    size_t fdlWriteIndex_ = 0;
    std::vector<float> fdlRealFlat_;
    std::vector<float> fdlImagFlat_;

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
    std::vector<float> inputHistory2x_;

    size_t intraBlockPos_ = 0;
};

} // namespace dsp::convolver
