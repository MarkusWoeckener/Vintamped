#pragma once

#include "dsp/circuits/pedals/BucketBrigade.h"
#include "dsp/circuits/pedals/EmphasisStages.h"
#include "dsp/circuits/pedals/PedalPort.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Blue Chorus: bucket-brigade chorus after the Boss CE-2. Values and designators from
 * the factory schematic (docs/reference-data/third-party-sources.md), 9 V supply.
 *
 *  1. EmphasisInput: R1 1k, C1 47n, R2 470k, follower Q1, C2 470n, treble boost IC1.
 *  2. Dry path: R21 47k into the summing op-amp.
 *  3. Input filter: C5 33n, R8 100k, then R9 / R10 / R11 10k with C6 3.3n, C7 8.2n (to the
 *     emitter) and C8 470p around the follower Q2: third order, -3 dB at 6.6 kHz.
 *  4. MN3007 (BucketBrigade, 1024 stages), both outputs tied together, R14 56k.
 *  5. Output filter: C10 33n, R15 330k, R16 / R17 / R18 10k with C11 3.3n, C12 8.2n, C13 470p
 *     around Q3; C14 33n, R20 1M, R22 47k into the summing op-amp.
 *  6. DeEmphasisOutput: treble cut, R25 470, C17 1u, R26 100k.
 *  7. LFO: Schmitt trigger R29 33k / R30 47k and integrator R32 1M / C19 100n on 4.5 V give a
 *     triangle of 33 / 47 of the op-amp swing. RATE (100k linear, R31 10k at the lower end)
 *     feeds the integrator, DEPTH (100k linear) takes a share of the triangle.
 *  8. Clock: R35 220k and C21 10n, follower Q4, divider R36 / R37 4.7k and D1 set the voltage
 *     from which C22 47p is charged through R38 150k. At the threshold of the MN3101 Q5 empties
 *     it again; the MN3101 halves the frequency:
 *         1 / f_osc = R38 C22 ln((9 V - V_start) / (9 V - 4.5 V)) + t_reset,   f_cp = f_osc / 2
 *     A higher LFO voltage starts higher and makes the clock faster.
 *
 * Published measurements of a unit: clock 110 kHz with DEPTH at zero, 100 .. 128 kHz with DEPTH
 * at noon, LFO about 0.3 .. 3.5 Hz. t_reset (switching time of Q5 and the chip) is the one value
 * set from them, for the 110 kHz; the sweep and the rates follow from the parts.
 *
 * Assumptions: TL022 output 1 .. 8 V, MN3101 threshold at half the supply, D1 0.5 V, Q2 and Q3
 * linear (V_BE modulation below 0.1 %), Q9 closed without resistance. The clock residue at the
 * outputs lies above 90 kHz and is left out.
 */
class BlueChorus {
public:
    static constexpr float kInputResistance = static_cast<float>(EmphasisInput::inputResistance(1.0e3));

    BlueChorus() noexcept : input_(1.0e3, 0.47e-6) { prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        T_ = 1.0 / sampleRate_;
        input_.prepare(sampleRate_);
        output_.prepare(sampleRate_);
        using Q = BufferTransistor;
        {
            enum { In, A, N1, N2, Base, Emitter, Count };
            NetworkBuilder<Count, 4> n;
            n.capacitor(In, A, 33.0e-9);
            n.resistor(A, n.kGround, 100.0e3);
            filter(n, A, N1, N2, Base, Emitter);
            n.follower(Base, Emitter, Q::transconductance(130.0e3), Q::kHfe);
            antiAlias_.prepare(sampleRate_, n, Emitter);
        }
        {
            enum { In, A, N1, N2, Base, Emitter, Out, Count };
            NetworkBuilder<Count, 5> n;
            n.capacitor(In, A, 33.0e-9);
            n.resistor(A, n.kGround, 330.0e3);
            filter(n, A, N1, N2, Base, Emitter);
            n.follower(Base, Emitter, Q::transconductance(360.0e3), Q::kHfe);
            n.capacitor(Emitter, Out, 33.0e-9);
            n.resistor(Out, n.kGround, 1.0e6);
            n.resistor(Out, n.kGround, kRWet);
            reconstruct_.prepare(sampleRate_, n, Out);
        }
        updateRate();
        updateDepth();
        reset();
    }

    void reset() noexcept {
        input_.reset();
        output_.reset();
        antiAlias_.reset();
        reconstruct_.reset();
        delay_.reset();
        vPre_ = held_ = phase_ = 0.0;
        triangle_ = 0.0;
        rising_ = true;
        vBase_ = baseEquilibrium(0.0);
        clock_ = clockFrequency(vBase_);
    }

    /// RATE [0, 1].
    void setRate(float v) noexcept { rate_ = std::clamp(v, 0.0f, 1.0f); updateRate(); }
    /// DEPTH [0, 1].
    void setDepth(float v) noexcept { depth_ = std::clamp(v, 0.0f, 1.0f); updateDepth(); }
    [[nodiscard]] float getRate() const noexcept { return rate_; }
    [[nodiscard]] float getDepth() const noexcept { return depth_; }

    void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        output_.setLoad(static_cast<double>(rLeak), static_cast<double>(rStopper), static_cast<double>(cIn));
    }

    // --- Electrical interface in the pedal chain ---
    [[nodiscard]] static float getOutputImpedance() noexcept { return static_cast<float>(DeEmphasisOutput::outputImpedance()); }
    [[nodiscard]] static OutputPort getOutputPort() noexcept { return DeEmphasisOutput::port(); }
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {kInputResistance, 0.0f}; }

    // --- Observers (tests) ---
    [[nodiscard]] double getClockFrequency() const noexcept { return clock_; }
    /// LFO triangle relative to the 4.5 V reference.
    [[nodiscard]] double getTriangle() const noexcept { return triangle_; }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        stepClock();
        const double vPre = input_.process(static_cast<double>(vIn));

        antiAlias_.advanceRamp(vPre_, vPre);
        vPre_ = vPre;
        reconstruct_.advanceHeld(held_);
        delay_.setClock(clock_);
        const double advance = clock_ * T_;
        double next = 1.0 - phase_;                 // clock periods until the next tick
        while (next <= advance) {
            const double f = next / advance;
            const double out = delay_.tick(antiAlias_.at(f));
            reconstruct_.step(out - held_, 1.0 - f);
            held_ = out;
            next += 1.0;
        }
        phase_ = advance + 1.0 - next;

        return static_cast<float>(output_.process(vPre, reconstruct_.output(held_) * (1.0 / kRWet)));
    }

private:
    static constexpr double kRWet = 47.0e3;
    static constexpr double kReference = 4.5, kSquare = 3.5;             // TL022: 1 .. 8 V
    static constexpr double kTriangle = kSquare * 33.0 / 47.0;           // R29 / R30
    static constexpr double kRPot = 100.0e3, kR31 = 10.0e3, kR32 = 1.0e6, kC19 = 100.0e-9;
    static constexpr double kR35 = 220.0e3, kC21 = 10.0e-9, kVbe4 = 0.62;
    static constexpr double kRBase4 = 301.0 * 9.4e3;                     // hFE 300, R36 + R37
    static constexpr double kCharge = 150.0e3 * 47.0e-12;                // R38 C22
    static constexpr double kSupply = 9.0, kThreshold = 4.5, kVd1 = 0.5;
    static constexpr double kRestClock = 110.0e3;

    /// The filter around a follower: 10k each, 3.3n, 8.2n to the emitter, 470p, 10k load.
    template <class Net>
    static void filter(Net& n, int from, int n1, int n2, int base, int emitter) noexcept {
        n.resistor(from, n1, 10.0e3);
        n.capacitor(n1, Net::kGround, 3.3e-9);
        n.resistor(n1, n2, 10.0e3);
        n.capacitor(n2, emitter, 8.2e-9);
        n.resistor(n2, base, 10.0e3);
        n.capacitor(base, Net::kGround, 470.0e-12);
        n.resistor(emitter, Net::kGround, BufferTransistor::kEmitterResistor);
    }

    [[nodiscard]] static double chargeTime(double vBase) noexcept {
        const double vStart = std::max(0.5 * (vBase - kVbe4) - kVd1, -0.6);
        return kCharge * std::log((kSupply - vStart) / (kSupply - kThreshold));
    }
    [[nodiscard]] static double resetTime() noexcept {
        static const double t = 0.5 / kRestClock - chargeTime(restBase());
        return t;
    }
    [[nodiscard]] static constexpr double restBase() noexcept {
        return (kReference * kRBase4 + kVbe4 * kR35) / (kRBase4 + kR35);
    }
    [[nodiscard]] double clockFrequency(double vBase) const noexcept { return 0.5 / (chargeTime(vBase) + tReset_); }
    [[nodiscard]] double baseEquilibrium(double lfo) const noexcept {
        return ((kReference + lfo) * kRBase4 + kVbe4 * rWiper_) / (kRBase4 + rWiper_);
    }

    void updateRate() noexcept {
        const double total = kRPot + kR31, low = kR31 + static_cast<double>(rate_) * kRPot;
        slope_ = kSquare * (low / total) / ((kR32 + low * (total - low) / total) * kC19);
    }
    void updateDepth() noexcept {
        const double d = static_cast<double>(depth_);
        rWiper_ = kR35 + d * (1.0 - d) * kRPot;
        smooth_ = 1.0 - std::exp(-T_ * (1.0 / rWiper_ + 1.0 / kRBase4) / kC21);
    }
    inline void stepClock() noexcept {
        triangle_ += (rising_ ? slope_ : -slope_) * T_;
        if (std::abs(triangle_) > kTriangle) {
            triangle_ = (rising_ ? 2.0 : -2.0) * kTriangle - triangle_;
            rising_ = !rising_;
        }
        vBase_ += smooth_ * (baseEquilibrium(static_cast<double>(depth_) * triangle_) - vBase_);
        clock_ = clockFrequency(vBase_);
    }

    double sampleRate_ = 48000.0, T_ = 1.0 / 48000.0;
    float rate_ = 0.5f, depth_ = 0.5f;

    EmphasisInput input_;
    DeEmphasisOutput output_;
    SteppedNetwork<4> antiAlias_;
    SteppedNetwork<5> reconstruct_;
    BucketBrigade<1024> delay_{kSupply};
    double vPre_ = 0.0, held_ = 0.0, phase_ = 0.0;

    double tReset_ = resetTime();
    double slope_ = 1.0, rWiper_ = kR35, smooth_ = 0.0;
    double triangle_ = 0.0, vBase_ = kReference, clock_ = kRestClock;
    bool rising_ = true;
};

} // namespace dsp::circuits::pedals
