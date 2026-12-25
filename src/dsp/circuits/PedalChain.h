#pragma once
#include "dsp/circuits/PedalBoard.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace dsp::circuits {

/// Signal order of the pedal slots as one index (0 .. 23), in lexicographic order:
/// 0 = slots 1-2-3-4, 23 = 4-3-2-1.
namespace pedal_order {
inline constexpr int kSlots = 4;
inline constexpr int kCount = 24;
using Order = std::array<int, kSlots>;

[[nodiscard]] constexpr Order fromIndex(int index) noexcept {
    int rest = index < 0 ? 0 : index >= kCount ? kCount - 1 : index;
    Order left{0, 1, 2, 3}, order{};
    int weight = 6; // 3!
    for (int pos = 0; pos < kSlots; ++pos) {
        const int pick = rest / weight;
        rest %= weight;
        order[static_cast<size_t>(pos)] = left[static_cast<size_t>(pick)];
        for (int k = pick; k + 1 < kSlots; ++k) left[static_cast<size_t>(k)] = left[static_cast<size_t>(k + 1)];
        if (pos < 2) weight /= 3 - pos;
    }
    return order;
}
[[nodiscard]] constexpr int toIndex(const Order& order) noexcept {
    for (int i = 0; i < kCount; ++i) if (fromIndex(i) == order) return i;
    return 0;
}
/// The order after the pedal at position `from` was moved to position `to`.
[[nodiscard]] constexpr Order moved(Order order, int from, int to) noexcept {
    const int slot = order[static_cast<size_t>(from)];
    for (int k = from; k < to; ++k) order[static_cast<size_t>(k)] = order[static_cast<size_t>(k + 1)];
    for (int k = from; k > to; --k) order[static_cast<size_t>(k)] = order[static_cast<size_t>(k - 1)];
    order[static_cast<size_t>(to)] = slot;
    return order;
}
static_assert(fromIndex(0) == Order{0, 1, 2, 3} && fromIndex(23) == Order{3, 2, 1, 0} && fromIndex(8) == Order{1, 2, 0, 3});
} // namespace pedal_order

/// Removes the step a switched signal path leaves in the output: the difference between the
/// last sample before and the first sample after the switch decays with 2 ms.
class SwitchDeclick {
public:
    void prepare(double rate) noexcept {
        decay_ = static_cast<float>(std::exp(-1.0 / (rate * 0.002)));
        reset();
    }
    void reset() noexcept { running_ = pending_ = false; offset_ = 0.0f; }
    void setPending(bool p) noexcept { pending_ = p; }
    [[nodiscard]] bool isPending() const noexcept { return pending_; }
    [[nodiscard]] inline float process(float x) noexcept {
        if (pending_) [[unlikely]] { if (running_) offset_ = last_ - x; pending_ = false; }
        running_ = true;
        if (offset_ != 0.0f) [[unlikely]] {
            x += offset_;
            offset_ *= decay_;
            if (std::abs(offset_) < 1.0e-8f) offset_ = 0.0f;
        }
        last_ = x;
        return x;
    }

private:
    float decay_ = 0.99f, offset_ = 0.0f, last_ = 0.0f;
    bool running_ = false, pending_ = false;
};

/**
 * @brief Four pedal slots in series between the guitar and the amp input.
 *
 * Every slot is a PedalBoard with its own pedal, footswitch and pots. The slots are played
 * in the order set by setOrder(). Neighbours load each other as their circuits do:
 *
 *  - A high-impedance input (op-amp and buffered pedals, Sustain Fuzz, Brit Drive) is an R || C load
 *    in the output network of the pedal in front of it.
 *  - A low-impedance input (Round Fuzz, Brit Fuzz MkII, Treble Booster) is solved together
 *    with the output network of the pedal in front of it, which delivers its open-circuit
 *    voltage (pedals::SourcePort).
 *  - A pedal with a buffered bypass (Green OD 9, Yellow Asym OD, Orange Dist 1, Gold
 *    Transparent OD, Blue Chorus, Analog Echo) keeps its buffer in the path when it is switched off next to a pedal
 *    that is on: it loads the pedal in front and is a low-impedance source for the next.
 *    The buffer passes the voltage unchanged. All other pedals are wires when switched off,
 *    except the Photo Vibe, whose CANCEL switch only stops the sweep: it stays in the path.
 *  - With no pedal in the path the amp sees the guitar.
 *
 * Slots that are not in the path are not processed.
 */
class PedalChain {
public:
    static constexpr int kSlots = pedal_order::kSlots;

    [[nodiscard]] PedalBoard& slot(int i) noexcept { return slots_[index(i)]; }
    [[nodiscard]] const PedalBoard& slot(int i) const noexcept { return slots_[index(i)]; }

    void prepare(double rate) noexcept {
        rate_ = rate;
        for (auto& s : slots_) s.prepare(rate);
        declick_.prepare(rate);
        updateLinks();
    }
    void prepareSmoothing(double sampleRate, double rampSeconds) noexcept {
        for (auto& s : slots_) s.prepareSmoothing(sampleRate, rampSeconds);
    }
    void reset() noexcept {
        for (auto& s : slots_) s.reset();
        for (auto& l : links_) l.s1 = 0.0f;
        declick_.reset();
    }

    /// The next sample does not continue the last one (the chain was not running).
    void restartOutput() noexcept { declick_.reset(); }

    // --- Wiring. The setters return true when the wiring changed. ---
    bool setType(int i, PedalType t) noexcept {
        if (slot(i).getType() == t) return false;
        slot(i).setTypeRaw(t);
        applyPots(slot(i));
        return rewire();
    }
    bool setBypass(int i, bool b) noexcept {
        if (slot(i).isBypassed() == b) return false;
        slot(i).setBypassRaw(b);
        return rewire();
    }
    bool setOrder(int orderIndex) noexcept {
        orderIndex = std::clamp(orderIndex, 0, pedal_order::kCount - 1);
        if (orderIndex == orderIndex_) return false;
        orderIndex_ = orderIndex;
        return rewire();
    }
    [[nodiscard]] int getOrder() const noexcept { return orderIndex_; }

    /// Input of the amp behind the last pedal.
    void setAmpLoad(float rLeak, float rStopper, float cIn) noexcept {
        ampLoad_ = {rLeak, rStopper, cIn};
        if (count_ > 0 && !bufferAtOutput_) stage(count_ - 1).setLoad(rLeak, rStopper, cIn);
    }

    // --- Pots ---
    [[nodiscard]] bool isSmoothing() const noexcept {
        for (const auto& s : slots_) if (s.isSmoothing()) return true;
        return false;
    }
    bool setDrive(int i, float v) noexcept { slot(i).drive().setCurrentAndTargetValue(v); return written(slot(i).applyDrive(v)); }
    bool setTone(int i, float v) noexcept { slot(i).tone().setCurrentAndTargetValue(v); return written(slot(i).applyTone(v)); }
    bool setLevel(int i, float v) noexcept { slot(i).level().setCurrentAndTargetValue(v); return written(slot(i).applyLevel(v)); }
    bool setBass(int i, float v) noexcept { slot(i).bass().setCurrentAndTargetValue(v); return written(slot(i).applyBass(v)); }
    bool setMiddle(int i, float v) noexcept { slot(i).middle().setCurrentAndTargetValue(v); return written(slot(i).applyMiddle(v)); }
    // Version switches that change the pedal's input or output network.
    void setRoundFuzzSilicon(int i, bool silicon) noexcept {
        if (slot(i).getRoundFuzzSilicon() == silicon) return;
        slot(i).setRoundFuzzSilicon(silicon);
        updateLinks();
    }
    void setSustainFuzzVersion73(int i, bool v73) noexcept {
        if (slot(i).getSustainFuzzVersion73() == v73) return;
        slot(i).setSustainFuzzVersion73(v73);
        updateLinks();
    }
    void setPhotoVibeVibrato(int i, bool vibrato) noexcept {
        if (slot(i).getPhotoVibeVibrato() == vibrato) return;
        slot(i).setPhotoVibeVibrato(vibrato);
        updateLinks();
    }
    /// Advances the pot ramps; returns true when a pot was written.
    bool advanceSmoothing(size_t n) noexcept {
        bool changed = false;
        for (auto& s : slots_) {
            auto advance = [n, &s](utils::SmoothedValue<float>& pot, bool (PedalBoard::*apply)(float)) {
                if (!pot.isSmoothing()) return false;
                pot.skip(n);
                return (s.*apply)(pot.getCurrentValue());
            };
            changed |= advance(s.drive(), &PedalBoard::applyDrive);
            changed |= advance(s.tone(), &PedalBoard::applyTone);
            changed |= advance(s.level(), &PedalBoard::applyLevel);
            changed |= advance(s.bass(), &PedalBoard::applyBass);
            changed |= advance(s.middle(), &PedalBoard::applyMiddle);
        }
        if (changed) updateLinks();
        return changed;
    }
    /// Writes the current pots of every slot into its pedal.
    void applyPots() noexcept {
        for (auto& s : slots_) applyPots(s);
        updateLinks();
    }
    /// Recomputes how the pedals load each other (after a pot or a version switch).
    void updateLinks() noexcept {
        bool guitar = true;            // the source in front of the next pedal
        pedals::OutputPort source;
        int stages = 0;
        bufferAtOutput_ = false;
        for (const int i : pedal_order::fromIndex(orderIndex_)) {
            auto& s = slot(i);
            const bool buffer = s.isBypassed() && s.hasBufferedBypass();
            if (!s.isActive() && !buffer) continue;
            if (buffer) {
                // Loads the pedal in front, drives the next one.
                if (stages > 0 && !bufferAtOutput_) link(stages - 1, s.getInputLoad());
                source = s.getBypassPort();
                guitar = false;
                bufferAtOutput_ = stages > 0;
                continue;
            }
            const bool solvesSource = s.solvesItsSource();
            const bool feedsBack = solvesSource && stages > 0 && !bufferAtOutput_ && stage(stages - 1).feelsOutputCurrent();
            feedsBack_[static_cast<size_t>(stages)] = feedsBack;
            if (stages > 0 && !feedsBack) stage(stages - 1).setOutputCurrent(0.0);
            if (stages > 0 && !bufferAtOutput_) {
                if (solvesSource) unload(stages - 1);
                else link(stages - 1, s.getInputLoad());
            }
            if (solvesSource) s.setSource(guitar ? nullptr : &source);
            stages_[static_cast<size_t>(stages)] = i;
            links_[static_cast<size_t>(stages)].active = false;
            ++stages;
            source = s.getOutputPort();
            guitar = false;
            bufferAtOutput_ = false;
        }
        count_ = stages;
        if (count_ > 0) stage(count_ - 1).setOutputCurrent(0.0);
        outputOhms_ = count_ == 0 ? PedalBoard::kGuitarSourceOhms
                    : bufferAtOutput_ ? static_cast<float>(source.rs) : stage(count_ - 1).getOutputImpedance();
        if (count_ > 0 && !bufferAtOutput_) stage(count_ - 1).setLoad(ampLoad_[0], ampLoad_[1], ampLoad_[2]);
    }

    // --- Electrical interface to the amp input ---
    /// True when a pedal is in the signal path.
    [[nodiscard]] bool isActive() const noexcept { return count_ > 0; }
    /// Source resistance the amp input sees (the guitar when no pedal is on).
    [[nodiscard]] float getOutputImpedance() const noexcept { return outputOhms_; }
    /// True when the last pedal returns the voltage across the amp input.
    [[nodiscard]] bool isInternallyLoaded() const noexcept {
        return count_ > 0 && !bufferAtOutput_ && PedalBoard::loadsItsOutput(slots_[index(stages_[index(count_ - 1)])].getType());
    }

    /// One sample in volts at the guitar jack; returns the output of the last pedal in volts.
    [[nodiscard]] inline float processSample(float v) noexcept {
        for (int k = 0; k < count_; ++k) {
            const auto n = static_cast<size_t>(k);
            auto& s = slots_[static_cast<size_t>(stages_[n])];
            v = s.processSample(v);
            if (feedsBack_[n]) slots_[static_cast<size_t>(stages_[n - 1])].setOutputCurrent(s.getSourceCurrent());
            Link& l = links_[n];
            if (l.active) {
                const float y = l.b0 * v + l.s1;
                l.s1 = l.b1 * v - l.a1 * y;
                v = y;
            }
        }
        if (declick_.isPending()) [[unlikely]] heardWiring_ = wiring_;
        return declick_.process(v);
    }

private:
    /// Divider and low-pass between a pedal that does not solve its load and the next input.
    struct Link {
        bool active = false;
        float b0 = 1.0f, b1 = 0.0f, a1 = 0.0f, s1 = 0.0f;
    };
    static constexpr float kOpenOhms = 1.0e9f;

    [[nodiscard]] static constexpr size_t index(int i) noexcept {
        return static_cast<size_t>(i < 0 ? 0 : i >= kSlots ? kSlots - 1 : i);
    }
    [[nodiscard]] PedalBoard& stage(int k) noexcept { return slot(stages_[index(k)]); }

    static void applyPots(PedalBoard& s) noexcept {
        s.applyDrive(s.drive().getCurrentValue());
        s.applyTone(s.tone().getCurrentValue());
        s.applyLevel(s.level().getCurrentValue());
        s.applyBass(s.bass().getCurrentValue());
        s.applyMiddle(s.middle().getCurrentValue());
    }
    bool rewire() noexcept {
        updateLinks();
        for (auto& l : links_) l.s1 = 0.0f;
        // Heard as a switch only if the path differs from the one of the last sample.
        wiring_ = 0;
        for (const int i : pedal_order::fromIndex(orderIndex_)) {
            const auto& p = slot(i);
            const bool buffer = p.isBypassed() && p.hasBufferedBypass();
            if (p.isActive() || buffer)
                wiring_ = wiring_ * 256 + static_cast<unsigned>((buffer ? 128 : 0) + i * 32 + static_cast<int>(p.getType()));
        }
        declick_.setPending(wiring_ != heardWiring_);
        return true;
    }
    bool written(bool changed) noexcept {
        if (changed) updateLinks();
        return changed;
    }
    /// Stage k drives an input that is an R || C load.
    void link(int k, const pedals::InputLoad& load) noexcept {
        auto& s = stage(k);
        if (PedalBoard::loadsItsOutput(s.getType())) { s.setLoad(load.r, 0.0f, load.c); return; }
        const double rOut = static_cast<double>(s.getOutputImpedance()), r = static_cast<double>(load.r);
        const double divider = r / (rOut + r);
        const double kTau = 2.0 * rate_ * divider * rOut * static_cast<double>(load.c);
        auto& l = links_[index(k)];
        l.active = true;
        l.b0 = static_cast<float>(divider / (1.0 + kTau));
        // Without capacitance a plain divider (the bilinear pole would sit at z = -1).
        l.b1 = kTau > 0.0 ? l.b0 : 0.0f;
        l.a1 = kTau > 0.0 ? static_cast<float>((1.0 - kTau) / (1.0 + kTau)) : 0.0f;
    }
    /// Stage k delivers its open-circuit voltage: the next pedal solves the junction.
    void unload(int k) noexcept { stage(k).setLoad(kOpenOhms, 0.0f, 0.0f); }

    std::array<PedalBoard, kSlots> slots_;
    std::array<int, kSlots> stages_{};   // slots in the signal path, in signal order
    std::array<bool, kSlots> feedsBack_{};   // stage k reports its input current to stage k - 1
    std::array<Link, kSlots> links_{};   // links_[k]: behind stage k
    int count_ = 0;
    int orderIndex_ = 0;
    bool bufferAtOutput_ = false;        // a switched-off buffered pedal drives the amp
    float outputOhms_ = PedalBoard::kGuitarSourceOhms;
    std::array<float, 3> ampLoad_{1.0e6f, 34000.0f, 200.0e-12f};
    double rate_ = 48000.0;
    unsigned long long wiring_ = 0, heardWiring_ = 0; // selected path now / at the last sample
    SwitchDeclick declick_;
};

} // namespace dsp::circuits
