#pragma once
#include "dsp/circuits/PedalChain.h"
#include "dsp/wdf/Oversampler4x.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace dsp::circuits {

/**
 * @brief The pedal chain on its own (the Vintamped Pedals plugin).
 *
 * Same pedal chain, pots and oversampling as the pedal stage of RigManager, but the last
 * pedal drives a fixed reference amp input instead of the amp that follows it in the
 * same plugin:
 *   - input: the guitar, 1.0 full scale = 0.35 V at the jack (PedalBoard::kVoltsPerFullScale)
 *   - output load: kReferenceLoadOhms (1 Mohm grid leak, the plain input jack), no
 *     stopper and no input capacitance: the amp plugin adds its own stopper and input
 *     capacitance behind its jack.
 *   - output: the voltage across that load, same scale, unclipped float.
 * No pedal switched on: the dry input delayed by the reported latency (bit-identical).
 */
class PedalRig {
public:
    static constexpr float kReferenceLoadOhms = 1.0e6f;
    static constexpr size_t kSubsampleInterval = 16;

    PedalRig() noexcept { pedals_.setAmpLoad(kReferenceLoadOhms, 0.0f, 0.0f); }

    void prepare(double sampleRate, size_t maxBlockSize) {
        sampleRate_ = std::max(sampleRate, 1000.0);
        maxBlockSize_ = std::max<size_t>(maxBlockSize, 1);
        oversampler_.prepare(sampleRate_, maxBlockSize_);
        const double rate = oversamplingEnabled_ ? sampleRate_ * dsp::wdf::Oversampler4x::factorForRate(sampleRate_) : sampleRate_;
        pedals_.prepare(rate);
        pedals_.setAmpLoad(kReferenceLoadOhms, 0.0f, 0.0f);
        pedals_.prepareSmoothing(sampleRate_, 0.020);
        declick_.prepare(sampleRate_);
        wet_.assign(maxBlockSize_, 0.0f);
        pedals_.applyPots();
        updateCoupling();
        reset();
        prepared_ = true;
    }

    void reset() noexcept {
        pedals_.reset();
        oversampler_.reset();
        delay_.fill(0.0f);
        delayPos_ = 0;
        subBlockPhase_ = 0;
        wasActive_ = pedals_.isActive();
        declick_.reset();
    }

    // --- Controls (same meaning as the RigManager pedal controls) ---
    void setPedalType(PedalType t, int slot = 0) noexcept { if (pedals_.setType(slot, t)) updateCoupling(); }
    [[nodiscard]] PedalType getPedalType(int slot = 0) const noexcept { return pedals_.slot(slot).getType(); }
    void setPedalBypass(bool b, int slot = 0) noexcept { if (pedals_.setBypass(slot, b)) updateCoupling(); }
    [[nodiscard]] bool getPedalBypass(int slot = 0) const noexcept { return pedals_.slot(slot).isBypassed(); }
    void setPedalOrder(int orderIndex) noexcept { if (pedals_.setOrder(orderIndex)) updateCoupling(); }

    void setPedalDrive(float v, int slot = 0) noexcept { if (pedals_.setDrive(slot, v)) updateCoupling(); }
    void setPedalTone(float v, int slot = 0) noexcept { if (pedals_.setTone(slot, v)) updateCoupling(); }
    void setPedalLevel(float v, int slot = 0) noexcept { if (pedals_.setLevel(slot, v)) updateCoupling(); }
    void setPedalBass(float v, int slot = 0) noexcept { if (pedals_.setBass(slot, v)) updateCoupling(); }
    void setPedalMiddle(float v, int slot = 0) noexcept { if (pedals_.setMiddle(slot, v)) updateCoupling(); }
    void setTargetPedalDrive(float v, int slot = 0) noexcept { pedals_.slot(slot).drive().setTargetValue(v); }
    void setTargetPedalTone(float v, int slot = 0) noexcept { pedals_.slot(slot).tone().setTargetValue(v); }
    void setTargetPedalLevel(float v, int slot = 0) noexcept { pedals_.slot(slot).level().setTargetValue(v); }
    void setTargetPedalBass(float v, int slot = 0) noexcept { pedals_.slot(slot).bass().setTargetValue(v); }
    void setTargetPedalMiddle(float v, int slot = 0) noexcept { pedals_.slot(slot).middle().setTargetValue(v); }

    void setGreenOD9CleanMod(bool on, int slot = 0) noexcept { pedals_.slot(slot).setGreenOD9CleanMod(on); }
    void setBritBluesODFirstVersion(bool first, int slot = 0) noexcept { pedals_.slot(slot).setBritBluesODFirstVersion(first); }
    void setRoundFuzzSilicon(bool si, int slot = 0) noexcept { pedals_.setRoundFuzzSilicon(slot, si); }
    void setSustainFuzzVersion73(bool v73, int slot = 0) noexcept { pedals_.setSustainFuzzVersion73(slot, v73); }
    void setPhotoVibeVibrato(bool vibrato, int slot = 0) noexcept { pedals_.setPhotoVibeVibrato(slot, vibrato); }
    void setOrangePhaseVersion77(bool v77, int slot = 0) noexcept { pedals_.slot(slot).setOrangePhaseVersion77(v77); }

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

    [[nodiscard]] PedalBoard& getPedalBoard(int slot = 0) noexcept { return pedals_.slot(slot); }
    [[nodiscard]] PedalChain& getPedalChain() noexcept { return pedals_; }
    /// Gain of the output divider (pedal output resistance into the reference load); tests.
    [[nodiscard]] float getOutputDividerGain() const noexcept { return dividerGain_; }

    /// In-place mono processing; numSamples may exceed the prepared block size.
    void processBlock(float* io, size_t numSamples) noexcept {
        size_t done = 0;
        while (done < numSamples) {
            if (subBlockPhase_ == 0 && pedals_.isSmoothing() && pedals_.advanceSmoothing(kSubsampleInterval)) updateCoupling();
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
        if (active != wasActive_) {
            wasActive_ = active;
            pedals_.restartOutput();
            declick_.setPending(true);
        }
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
            io[i] = declick_.process(active ? wet[i] : dry);
        }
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
    PedalChain pedals_;
    SwitchDeclick declick_;   // between the dry path and the chain
    bool wasActive_ = false;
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
