#pragma once

#include "dsp/circuits/pedals/BucketBrigade.h"
#include "dsp/circuits/pedals/Compander.h"
#include "dsp/circuits/pedals/EmphasisStages.h"
#include "dsp/circuits/pedals/PedalPort.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Analog Echo: bucket-brigade delay after the Boss DM-2, first version with the MN3005.
 * Values and designators from the factory schematic (docs/reference-data/third-party-sources.md).
 *
 *  1. EmphasisInput: R1 10k, C1 47n, R4 470k, follower Q1, C2 1u, treble boost IC1.
 *  2. Dry path: R32 47k into the summing op-amp.
 *  3. Compressor (first half of the NE570, C10 220n): the dry signal enters through its R3 20k,
 *     the repeats through C8 100n and R13 22k.
 *  4. Input filter: R14 / R15 / R16 10k with C11 6.8n, C13 82n (to the emitter), C14 330p around
 *     Q2; C15 1u, R18 100k.
 *  5. MN3005 (BucketBrigade, 4096 stages). VR2 10k joins the two outputs (R19, R20 100k): the
 *     output whose turn it is drives the wiper through 5k, the other one is pulled up and
 *     cut off, so the wiper gets 105k / 110k of the signal from 4.8k.
 *  6. Output filters: R21 / R22 / R23 10k, C17 2.2n, C19 33n, C18 1n around Q3; R24 / R26 10k,
 *     C20 39n, C21 330p around Q4; C22 10u into the expander.
 *  7. Expander (second half of the NE570, C12 220n), C23 and C27 1u, then INTENSITY and ECHO
 *     (50k linear each) in parallel. INTENSITY feeds step 3, ECHO goes through C31 1u and
 *     R37 47k to the summing op-amp.
 *  8. DeEmphasisOutput: treble cut, R34 470, C30 1u, R3 100k.
 *
 * Clock: RC oscillator of the MN3101 with C39 100p, R49 22k and R2 = (VR3 + R47 100k) || (R48 18k
 * + REPEAT RATE 1M linear, as rheostat). Its data sheet gives 5.2 .. 440 kHz for R2 = 1M .. 5k,
 * which is a period of 1.92 R2 C39 + 1.3 us; the chip halves the frequency. The trimmer VR3 is set
 * for the specified longest delay of 300 ms; the shortest one then comes out at 19 ms (20 ms
 * specified). Clockwise is a faster repeat, i.e. a shorter delay.
 *
 * The expander undoes the compressor, so the level of the loop counts squared. The filters
 * peak around 1.6 kHz: at high INTENSITY the loop gain exceeds one there and the pedal
 * oscillates until the compressor's op-amp and the chip limit the level.
 *
 * Assumptions: R30 and R31 (1M) left out next to the 25k of the pots, Q2 .. Q4 linear, Q5 closed without resistance, CANCEL trimmer set to remove the
 * clock from the output.
 */
class AnalogEcho {
public:
    static constexpr float kInputResistance = static_cast<float>(EmphasisInput::inputResistance(10.0e3));
    static constexpr double kLongestDelay = 0.300;

    AnalogEcho() noexcept : input_(10.0e3, 1.0e-6) { prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        T_ = 1.0 / sampleRate_;
        input_.prepare(sampleRate_);
        output_.prepare(sampleRate_);
        compressor_.prepare(sampleRate_, 220.0e-9);
        expander_.prepare(sampleRate_, 220.0e-9);
        using Q = BufferTransistor;
        {
            enum { In, N1, N2, Base, Emitter, Chip, Count };
            NetworkBuilder<Count, 4> n;
            filter3(n, In, N1, N2, Base, Emitter, 10.0e3, 6.8e-9, 82.0e-9, 330.0e-12);
            n.follower(Base, Emitter, Q::transconductance(30.0e3), Q::kHfe);
            n.capacitor(Emitter, Chip, 1.0e-6);
            n.resistor(Chip, n.kGround, 100.0e3);
            antiAlias_.prepare(sampleRate_, n, Chip);
        }
        {
            enum { In, N1, N2, Base, Emitter, N3, Base4, Emitter4, Out, Count };
            NetworkBuilder<Count, 6> n;
            filter3(n, In, N1, N2, Base, Emitter, 10.0e3 + kRTap, 2.2e-9, 33.0e-9, 1.0e-9);
            n.follower(Base, Emitter, Q::transconductance(30.0e3), Q::kHfe);
            n.resistor(Emitter, N3, 10.0e3);
            n.capacitor(N3, Emitter4, 39.0e-9);
            n.resistor(N3, Base4, 10.0e3);
            n.capacitor(Base4, n.kGround, 330.0e-12);
            n.follower(Base4, Emitter4, Q::transconductance(20.0e3), Q::kHfe);
            n.resistor(Emitter4, n.kGround, Q::kEmitterResistor);
            n.capacitor(Emitter4, Out, 10.0e-6);
            n.resistor(Out, n.kGround, 1.0 / (1.0 / CompanderCell::kR1 + 1.0 / CompanderCell::kR2));
            reconstruct_.prepare(sampleRate_, n, Out);
        }
        const double K = 2.0 * sampleRate_;
        rcS_ = 1.0 / (K * 0.5e-6);
        rcI_ = 1.0 / (K * 100.0e-9);
        rcE_ = 1.0 / (K * 1.0e-6);
        updatePots();
        reset();
    }

    void reset() noexcept {
        input_.reset();
        output_.reset();
        compressor_.reset();
        expander_.reset();
        antiAlias_.reset();
        reconstruct_.reset();
        delay_.reset();
        vComp_ = held_ = phase_ = 0.0;
        sS_ = sI_ = sE_ = 0.0;
    }

    /// REPEAT RATE [0, 1], clockwise = shorter delay.
    void setRepeatRate(float v) noexcept { rate_ = std::clamp(v, 0.0f, 1.0f); clock_ = clockFrequency(static_cast<double>(rate_)); }
    /// INTENSITY [0, 1]: number of repeats.
    void setIntensity(float v) noexcept { intensity_ = std::clamp(v, 0.0f, 1.0f); updatePots(); }
    /// ECHO [0, 1]: level of the repeats.
    void setEcho(float v) noexcept { echo_ = std::clamp(v, 0.0f, 1.0f); updatePots(); }
    [[nodiscard]] float getRepeatRate() const noexcept { return rate_; }
    [[nodiscard]] float getIntensity() const noexcept { return intensity_; }
    [[nodiscard]] float getEcho() const noexcept { return echo_; }

    void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        output_.setLoad(static_cast<double>(rLeak), static_cast<double>(rStopper), static_cast<double>(cIn));
    }

    // --- Electrical interface in the pedal chain ---
    [[nodiscard]] static float getOutputImpedance() noexcept { return static_cast<float>(DeEmphasisOutput::outputImpedance()); }
    [[nodiscard]] static OutputPort getOutputPort() noexcept { return DeEmphasisOutput::port(); }
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {kInputResistance, 0.0f}; }

    // --- Observers (tests) ---
    [[nodiscard]] double getClockFrequency() const noexcept { return clock_; }
    [[nodiscard]] double getDelaySeconds() const noexcept { return 2048.0 / clock_; }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        const double vPre = input_.process(static_cast<double>(vIn));

        // Delay line output, both filters, expander. The line is never shorter than 19 ms, so
        // the repeats of this sample do not depend on its input.
        delay_.setClock(clock_);
        reconstruct_.advanceHeld(held_);
        const double advance = clock_ * T_, first = 1.0 - phase_;   // clock periods until the next tick
        double next = first;
        for (size_t k = 0; next <= advance; ++k, next += 1.0) {
            const double out = kTapGain * delay_.peek(k);
            reconstruct_.step(out - held_, 1.0 - next / advance);
            held_ = out;
        }
        phase_ = advance + 1.0 - next;
        const double vExp = expander_.process(reconstruct_.output(held_));

        // INTENSITY and ECHO on the expander output.
        const double vP = ((vExp - sS_) / rcS_ + aI_ * sI_ * gI_ + aE_ * sE_ * gE_) * rP_;
        sS_ += 2.0 * (vExp - sS_ - vP);
        const double vI = aI_ * vP - sI_, iE = (aE_ * vP - sE_) * gE_;
        sE_ += 2.0 * rcE_ * iE;

        // Compressor, input filter, delay line input.
        const double vComp = compressor_.process(vPre / CompanderCell::kR3 + vI * gI_, 1.0 / CompanderCell::kR3 + gI_);
        sI_ += 2.0 * rcI_ * (vI - compressor_.inputNode()) * gI_;
        antiAlias_.advanceRamp(vComp_, vComp);
        vComp_ = vComp;
        for (next = first; next <= advance; next += 1.0) (void)delay_.tick(antiAlias_.at(next / advance));

        return static_cast<float>(output_.process(vPre, iE));
    }

private:
    static constexpr double kPot = 50.0e3, kRTap = 5.0e3 * 105.0 / 110.0, kTapGain = 105.0 / 110.0;
    // MN3101 oscillator: period = kCharge R2 C39 + kSwitch (data sheet table, 100p and 22k).
    static constexpr double kC39 = 100.0e-12;
    static constexpr double kCharge = (1.0 / 5.2e3 - 1.0 / 440.0e3) / (995.0e3 * kC39);
    static constexpr double kSwitch = 1.0 / 440.0e3 - kCharge * 5.0e3 * kC39;
    static constexpr double kR48 = 18.0e3, kRatePot = 1.0e6;
    /// VR3 + R47 for the longest delay with the pot at 1M.
    static constexpr double kTrimmed = [] {
        const double r2 = (0.5 * kLongestDelay / 2048.0 - kSwitch) / (kCharge * kC39);
        return 1.0 / (1.0 / r2 - 1.0 / (kR48 + kRatePot));
    }();
    static_assert(kTrimmed > 100.0e3 && kTrimmed < 1100.0e3, "within the range of VR3");

    [[nodiscard]] static double clockFrequency(double rate) noexcept {
        const double r2 = 1.0 / (1.0 / kTrimmed + 1.0 / (kR48 + (1.0 - rate) * kRatePot));
        return 0.5 / (kCharge * r2 * kC39 + kSwitch);
    }

    /// Third-order low-pass around a follower with 10k at its emitter.
    template <class Net>
    static void filter3(Net& n, int from, int n1, int n2, int base, int emitter, double r1, double c1, double c2, double c3) noexcept {
        n.resistor(from, n1, r1);
        n.capacitor(n1, Net::kGround, c1);
        n.resistor(n1, n2, 10.0e3);
        n.capacitor(n2, emitter, c2);
        n.resistor(n2, base, 10.0e3);
        n.capacitor(base, Net::kGround, c3);
        n.resistor(emitter, Net::kGround, BufferTransistor::kEmitterResistor);
    }

    void updatePots() noexcept {
        aI_ = static_cast<double>(intensity_);
        aE_ = static_cast<double>(echo_);
        gI_ = 1.0 / (aI_ * (1.0 - aI_) * kPot + 22.0e3 + rcI_);
        gE_ = 1.0 / (aE_ * (1.0 - aE_) * kPot + DeEmphasisOutput::kRSum + rcE_);
        rP_ = 1.0 / (1.0 / rcS_ + 2.0 / kPot + aI_ * aI_ * gI_ + aE_ * aE_ * gE_);
    }

    double sampleRate_ = 48000.0, T_ = 1.0 / 48000.0;
    float rate_ = 0.5f, intensity_ = 0.5f, echo_ = 0.5f;

    EmphasisInput input_;
    DeEmphasisOutput output_;
    Compressor compressor_;
    Expander expander_;
    SteppedNetwork<4> antiAlias_;
    SteppedNetwork<6> reconstruct_;
    BucketBrigade<4096> delay_{9.0};
    double clock_ = clockFrequency(0.5), vComp_ = 0.0, held_ = 0.0, phase_ = 0.0;
    // C23 + C27, C8 (INTENSITY), C31 (ECHO): companion resistances and states.
    double rcS_ = 1.0, rcI_ = 1.0, rcE_ = 1.0, sS_ = 0.0, sI_ = 0.0, sE_ = 0.0;
    double aI_ = 0.5, aE_ = 0.5, gI_ = 1.0, gE_ = 1.0, rP_ = 1.0;
};

} // namespace dsp::circuits::pedals
