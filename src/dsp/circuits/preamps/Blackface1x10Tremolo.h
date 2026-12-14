#pragma once

#include "TriodeNodalNetwork.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Blackface '65 1x10 tremolo oscillator V4A (Fender AA1164 drawing, values in
 *        docs/blackface-1x10-reference.md): 12AX7 phase-shift oscillator.
 *
 *   P (anode) --220k-- node B;  K (cathode) --3300 || 25u-- 0V
 *   P --.02-- Q --.01-- R --.01-- G (grid)
 *   Q --(SPEED 3M reverse audio + 100k)-- 0V
 *   R --1M-- K;  G --2.2M-- 0V
 *   VIBRATO pedal: closed shorts R to 0V (oscillation stops).
 *   P --1M-- S: the output filter node S (.02 to 0V, .1 into the INTENSITY pot) belongs to
 *   the amplifier's main network; this solve sees it through the 1M (Norton source from the
 *   last S voltage, a 1M coupling against the 220k plate load).
 *
 * Solved as a nodal network with the 12AX7 as nonlinear port (RCA data-sheet fit, as the
 * other bias-vary and phase-shift oscillators of the project) at a sub-rate of about
 * 12 kHz; the anode voltage is interpolated linearly to the amp rate. The oscillation, its
 * frequency and wave shape follow from the circuit.
 */
class Blackface1x10Tremolo {
public:
    static constexpr double kNominalNodeB = 400.0;

    Blackface1x10Tremolo() noexcept : lut_(wdf::makeDataSheet12AX7Params()) { prepare(192000.0); }

    void prepare(double ampRate) noexcept {
        ampRate_ = std::max(1000.0, ampRate);
        div_ = std::max(1, static_cast<int>(std::lround(ampRate_ / 12000.0)));
        rate_ = ampRate_ / div_;
        reset(vb_);
    }

    /// DC operating point at node-B voltage @p vb, with a start kick for the oscillator.
    void reset(double vb = kNominalNodeB) noexcept {
        vb_ = vb;
        build(true);
        net_.solveOperatingPoint(sources());
        build(false);
        net_.nudgeCapacitor(kKickCap, 0.5);
        prev_ = next_ = net_.v(P);
        phase_ = 0;
    }

    /// SPEED 3M reverse audio in series with 100k (rotation 0..1, clockwise = faster).
    void setSpeed(double rotation) noexcept {
        rotation = std::clamp(rotation, 0.0, 1.0);
        if (rotation == speed_) return;
        speed_ = rotation; build(false);
    }
    /// VIBRATO pedal: true = tremolo running (pedal open), false = pedal closed (R grounded).
    void setFootswitch(bool running) noexcept {
        if (running == running_) return;
        running_ = running; build(false);
        if (running_) net_.nudgeCapacitor(kKickCap, 0.5);
    }
    void setSupplyVoltage(double vb) noexcept { vb_ = vb; }
    void setOutputNodeVoltage(double vs) noexcept { vs_ = vs; }

    /// One amp-rate sample; returns the anode voltage (V).
    double processSample() noexcept {
        if (++phase_ >= div_) {
            phase_ = 0;
            net_.step(sources());
            prev_ = next_; next_ = net_.v(P);
        }
        const double f = static_cast<double>(phase_ + 1) / div_;
        return prev_ + f * (next_ - prev_);
    }

    [[nodiscard]] double anodeVoltage() const noexcept { return net_.v(P); }
    [[nodiscard]] double cathodeVoltage() const noexcept { return net_.v(K); }
    [[nodiscard]] double supplyCurrent() const noexcept { return (vb_ - net_.v(P)) / kRa; }
    [[nodiscard]] double getSpeed() const noexcept { return speed_; }
    [[nodiscard]] bool isRunning() const noexcept { return running_; }
    [[nodiscard]] double subRate() const noexcept { return rate_; }
    [[nodiscard]] bool converged() const noexcept { return net_.lastConverged(); }

    static constexpr double kRa = 220.0e3, kRk = 3300.0, kCk = 25.0e-6;
    static constexpr double kC1 = 0.02e-6, kC2 = 0.01e-6, kC3 = 0.01e-6;
    static constexpr double kRr = 1.0e6, kRg = 2.2e6, kSpeedPot = 3.0e6, kSpeedMin = 100.0e3;
    static constexpr double kRout = 1.0e6;

private:
    enum { P = 0, Q, R, G, K, NN };
    static constexpr int kKickCap = 2;   // R--G capacitor (order of capacitor() calls)

    std::array<double, NN> sources() const noexcept {
        std::array<double, NN> b{};
        b[P] = vb_ / kRa + vs_ / kRout;
        return b;
    }

    void build(bool dc) noexcept {
        auto& n = net_;
        n.begin();
        n.resistor(P, -1, kRa);                        // to node B (source in b)
        n.resistor(P, -1, kRout);                      // to S (source in b)
        n.resistor(Q, -1, kSpeedMin + kSpeedPot * pedals::taper::audio(1.0 - speed_));
        n.resistor(R, K, kRr);
        n.resistor(G, -1, kRg);
        n.resistor(K, -1, kRk);
        if (!running_) n.resistor(R, -1, 1.0);         // pedal contact
        n.capacitor(P, Q, kC1);
        n.capacitor(Q, R, kC2);
        n.capacitor(R, G, kC3);
        n.capacitor(K, -1, kCk);
        n.addTriode(G, K, P, &lut_, 1000.0);
        n.finalize(rate_, dc);
    }

    wdf::Triode2DLUT lut_;
    TriodeNodalNetwork<NN, 1, 4> net_;
    double ampRate_ = 192000.0, rate_ = 12000.0;
    int div_ = 16, phase_ = 0;
    double vb_ = kNominalNodeB, vs_ = 0.0, speed_ = 0.5;
    bool running_ = true;
    double prev_ = 0.0, next_ = 0.0;
};

} // namespace dsp::circuits::preamps
