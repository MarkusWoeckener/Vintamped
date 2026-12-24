#pragma once
#include "dsp/circuits/PedalBoard.h"
#include "dsp/wdf/Oversampler4x.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace dsp::circuits {

/**
 * @brief The pedal on its own (the Vintamped Pedals plugin).
 *
 * Same pedal circuits, pots and oversampling as the pedal stage of RigManager, but the
 * pedal drives a fixed reference amp input instead of the amp that follows it in the
 * same plugin:
 *   - input: the guitar, 1.0 full scale = 0.35 V at the jack (PedalBoard::kVoltsPerFullScale)
 *   - output load: kReferenceLoadOhms (1 Mohm grid leak, the plain input jack), no
 *     stopper and no input capacitance: the amp plugin adds its own stopper and input
 *     capacitance behind its jack.
 *   - output: the voltage across that load, same scale, unclipped float.
 * Pedal off or "None": the dry input delayed by the reported latency (bit-identical).
 */
class PedalRig {
public:
    static constexpr float kReferenceLoadOhms = 1.0e6f;
    static constexpr size_t kSubsampleInterval = 16;

    PedalRig() noexcept { pedals_.setLoad(kReferenceLoadOhms, 0.0f, 0.0f); }

    void prepare(double sampleRate, size_t maxBlockSize) {
        sampleRate_ = std::max(sampleRate, 1000.0);
        maxBlockSize_ = std::max<size_t>(maxBlockSize, 1);
        oversampler_.prepare(sampleRate_, maxBlockSize_);
        const double rate = oversamplingEnabled_ ? sampleRate_ * dsp::wdf::Oversampler4x::factorForRate(sampleRate_) : sampleRate_;
        pedals_.prepare(rate);
        pedals_.setLoad(kReferenceLoadOhms, 0.0f, 0.0f);
        pedals_.prepareSmoothing(sampleRate_, 0.020);
        wet_.assign(maxBlockSize_, 0.0f);
        applyAll();
        reset();
        prepared_ = true;
    }

    void reset() noexcept {
        pedals_.reset();
        oversampler_.reset();
        delay_.fill(0.0f);
        delayPos_ = 0;
        subBlockPhase_ = 0;
    }

    // --- Controls (same meaning as the RigManager pedal controls) ---
    void setPedalType(PedalType t) noexcept {
        if (pedals_.getType() == t) return;
        pedals_.setTypeRaw(t);
        applyAll();
    }
    [[nodiscard]] PedalType getPedalType() const noexcept { return pedals_.getType(); }
    void setPedalBypass(bool b) noexcept { if (pedals_.isBypassed() != b) { pedals_.setBypassRaw(b); updateCoupling(); } }
    [[nodiscard]] bool getPedalBypass() const noexcept { return pedals_.isBypassed(); }

    void setPedalDrive(float v) noexcept { pedals_.drive().setCurrentAndTargetValue(v); if (pedals_.applyDrive(v)) updateCoupling(); }
    void setPedalTone(float v) noexcept { pedals_.tone().setCurrentAndTargetValue(v); if (pedals_.applyTone(v)) updateCoupling(); }
    void setPedalLevel(float v) noexcept { pedals_.level().setCurrentAndTargetValue(v); if (pedals_.applyLevel(v)) updateCoupling(); }
    void setTargetPedalDrive(float v) noexcept { pedals_.drive().setTargetValue(v); }
    void setTargetPedalTone(float v) noexcept { pedals_.tone().setTargetValue(v); }
    void setTargetPedalLevel(float v) noexcept { pedals_.level().setTargetValue(v); }

    void setGreenOD9CleanMod(bool on) noexcept { pedals_.setGreenOD9CleanMod(on); }
    void setBritBluesODFirstVersion(bool first) noexcept { pedals_.setBritBluesODFirstVersion(first); }
    void setRoundFuzzSilicon(bool si) noexcept { pedals_.setRoundFuzzSilicon(si); }
    void setSustainFuzzVersion73(bool v73) noexcept { pedals_.setSustainFuzzVersion73(v73); }
    void setOrangePhaseVersion77(bool v77) noexcept { pedals_.setOrangePhaseVersion77(v77); }

    /// Changes the rate the pedal circuits run at (re-prepares, no allocation once prepared).
    void setOversamplingEnabled(bool on) noexcept {
        if (oversamplingEnabled_ == on) return;
        oversamplingEnabled_ = on;
        if (prepared_) prepare(sampleRate_, maxBlockSize_);
    }
    [[nodiscard]] bool isOversamplingEnabled() const noexcept { return oversamplingEnabled_; }

    /// Latency reported to the host, whole samples (the dry path is delayed by the same).
    [[nodiscard]] int getLatencyInSamples() const noexcept {
        return oversamplingEnabled_
            ? static_cast<int>(std::lround(dsp::wdf::Oversampler4x::getLatencyInSamples(dsp::wdf::Oversampler4x::factorForRate(sampleRate_))))
            : 0;
    }

    [[nodiscard]] PedalBoard& getPedalBoard() noexcept { return pedals_; }
    /// Gain of the output divider (pedal output resistance into the reference load); tests.
    [[nodiscard]] float getOutputDividerGain() const noexcept { return dividerGain_; }

    /// In-place mono processing; numSamples may exceed the prepared block size.
    void processBlock(float* io, size_t numSamples) noexcept {
        size_t done = 0;
        while (done < numSamples) {
            if (subBlockPhase_ == 0 && pedals_.isSmoothing()) advanceSmoothing(kSubsampleInterval);
            const size_t room = kSubsampleInterval - subBlockPhase_;
            const size_t n = std::min({numSamples - done, room, maxBlockSize_});
            processChunk(io + done, n);
            done += n;
            subBlockPhase_ = (subBlockPhase_ + n) % kSubsampleInterval;
        }
    }

private:
    void processChunk(float* io, size_t n) noexcept {
        const bool active = pedals_.isActive();
        const int latency = getLatencyInSamples();
        float* wet = wet_.data();
        if (active) {
            constexpr float kV = PedalBoard::kVoltsPerFullScale;
            constexpr float kInvV = 1.0f / PedalBoard::kVoltsPerFullScale;
            if (oversamplingEnabled_) {
                auto& buf = oversampler_.getOversampledBuffer(n);
                oversampler_.upsample(io, buf.data(), n);
                const size_t nOs = n * static_cast<size_t>(oversampler_.getFactor());
                for (size_t i = 0; i < nOs; ++i) buf[i] = dividerGain_ * pedals_.processSample(buf[i] * kV) * kInvV;
                oversampler_.downsample(buf.data(), wet, n);
            } else {
                for (size_t i = 0; i < n; ++i) wet[i] = dividerGain_ * pedals_.processSample(io[i] * kV) * kInvV;
            }
        } else if (oversamplingEnabled_) {
            // Keep the resampler history running so switching the pedal on does not click.
            auto& buf = oversampler_.getOversampledBuffer(n);
            oversampler_.upsample(io, buf.data(), n);
            oversampler_.downsample(buf.data(), wet, n);
        }
        // Dry path: delayed by the reported latency so bypass is bit-identical.
        for (size_t i = 0; i < n; ++i) {
            const float x = io[i];
            float dry = x;
            if (latency > 0) {
                const size_t readPos = (delayPos_ + kDelaySize - static_cast<size_t>(latency)) % kDelaySize;
                dry = delay_[readPos];
                delay_[delayPos_] = x;
                delayPos_ = (delayPos_ + 1) % kDelaySize;
            }
            io[i] = active ? wet[i] : dry;
        }
    }

    void advanceSmoothing(size_t n) noexcept {
        if (pedals_.drive().isSmoothing()) { pedals_.drive().skip(n); if (pedals_.applyDrive(pedals_.drive().getCurrentValue())) updateCoupling(); }
        if (pedals_.tone().isSmoothing()) { pedals_.tone().skip(n); if (pedals_.applyTone(pedals_.tone().getCurrentValue())) updateCoupling(); }
        if (pedals_.level().isSmoothing()) { pedals_.level().skip(n); if (pedals_.applyLevel(pedals_.level().getCurrentValue())) updateCoupling(); }
    }

    void applyAll() noexcept {
        pedals_.applyDrive(pedals_.drive().getCurrentValue());
        pedals_.applyTone(pedals_.tone().getCurrentValue());
        pedals_.applyLevel(pedals_.level().getCurrentValue());
        updateCoupling();
    }

    // Pedals that already return the voltage across their load pass straight through;
    // the others drive the reference load through their output resistance (a divider:
    // the reference load has no capacitance).
    void updateCoupling() noexcept {
        if (!pedals_.isActive() || pedals_.isInternallyLoaded()) { dividerGain_ = 1.0f; return; }
        const float rOut = pedals_.getOutputImpedance();
        dividerGain_ = kReferenceLoadOhms / std::max(rOut + kReferenceLoadOhms, 1.0f);
    }

    static constexpr size_t kDelaySize = 8;
    PedalBoard pedals_;
    dsp::wdf::Oversampler4x oversampler_;
    bool oversamplingEnabled_ = true;
    double sampleRate_ = 48000.0;
    size_t maxBlockSize_ = 64;
    size_t subBlockPhase_ = 0;
    float dividerGain_ = 1.0f;
    std::vector<float> wet_;
    std::array<float, kDelaySize> delay_{};
    size_t delayPos_ = 0;
    bool prepared_ = false;
};

} // namespace dsp::circuits
