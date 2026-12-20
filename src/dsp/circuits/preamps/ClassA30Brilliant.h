#pragma once

#include "TriodeNodalNetwork.h"
#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Class-A 30 Brilliant channel as one nodal solve: V1a, C3, the Brilliant volume VR2 and
 *        the Top Boost valve V2 (JMI OS/065 issue 4, OS/010 issue 3).
 *
 *   input --68k (R1/R2)-- G1; V1a cathode K1 --3k || 12.5 uF-- 0V (R4 1k5 || C1 25 uF shared with
 *   the idling V1b); anode A1 --R5 220k-- 290 V; A1 --C3 500p-- VT; VR2 500k log: VT -- W -- 0V
 *   with 100p across VT-W; W = V2a grid.
 *   V2a: cathode K2 --1k5 || 25 uF-- 0V; anode A2 --100k-- 290 V, direct to the grid of the
 *   cathode follower V2b: anode 290 V, cathode K3 --56k-- 0V (output).
 *
 * The grid current of V2a loads the pot and C3: a driven grid is held near its cathode and
 * charges C3, which shifts the bias of V2a (blocking).
 */
class ClassA30Brilliant {
public:
    enum Node : int { G1 = 0, K1, A1, VT, W, K2, A2, K3, S, kNodes };

    void prepare(double rate) noexcept { rate_ = std::max(rate, 1000.0); reset(); }

    void reset() noexcept {
        build(true);
        net_.solveOperatingPoint(sources(0.0));
        build(false);
        outDc_ = net_.v(K3);
        double ia = 0.0, gm = 0.0, gp = 0.0;
        lut_.lookupIaAndDerivativesDouble(net_.v(A2) - net_.v(K3), kSupply - net_.v(K3), ia, gm, gp);
        outputResistance_ = 1.0 / (gm + gp + 1.0 / 56.0e3);
        currentV1_ = net_.anodeCurrent(0);
        currentV2_ = net_.anodeCurrent(1) + net_.anodeCurrent(2);
    }

    /// Brilliant volume rotation [0..1], 500k log.
    void setVolume(double x) noexcept {
        x = std::clamp(x, 0.0, 1.0);
        if (x == volume_) return;
        volume_ = x;
        build(false);
    }

    /// @param vIn voltage at the input jack (V). @return AC voltage at the cathode of V2b (V).
    double processSample(double vIn) noexcept {
        net_.step(sources(vIn));
        return net_.v(K3) - outDc_;
    }

    [[nodiscard]] double nodeVoltage(int n) const noexcept { return net_.v(n); }
    /// Grid current of V2a (A).
    [[nodiscard]] double v2aGridCurrent() const noexcept { return net_.gridCurrent(1); }
    [[nodiscard]] double v2bGridCurrent() const noexcept { return net_.gridCurrent(2); }
    [[nodiscard]] unsigned getFailures() const noexcept { return net_.getFailures(); }
    /// Quiescent values: source resistance of the follower, anode current of V1a, of V2a + V2b.
    [[nodiscard]] double outputResistance() const noexcept { return outputResistance_; }
    [[nodiscard]] double currentV1() const noexcept { return currentV1_; }
    [[nodiscard]] double currentV2() const noexcept { return currentV2_; }

private:
    static constexpr double kSupply = 290.0;   // printed 290 V nodes
    static constexpr double kSupplyR = 1.0;    // anode feed of V2b as a Norton source

    void build(bool dc) noexcept {
        auto& n = net_;
        n.begin();
        n.resistor(G1, -1, 68.0e3);
        n.resistor(K1, -1, 3.0e3);
        n.resistor(A1, -1, 220.0e3);
        const double w = volume_ * volume_ * volume_;
        n.resistor(VT, W, std::max((1.0 - w) * 500.0e3, 1.0));
        n.resistor(W, -1, std::max(w * 500.0e3, 1.0));
        n.resistor(K2, -1, 1.5e3);
        n.resistor(A2, -1, 100.0e3);
        n.resistor(K3, -1, 56.0e3);
        n.resistor(S, -1, kSupplyR);
        n.capacitor(K1, -1, 12.5e-6);
        n.capacitor(A1, VT, 500.0e-12);
        n.capacitor(VT, W, 100.0e-12);
        n.capacitor(K2, -1, 25.0e-6);
        n.addTriode(G1, K1, A1, &lut_, 1000.0);
        n.addTriode(W, K2, A2, &lut_, 1000.0);
        n.addTriode(A2, K3, S, &lut_, 1000.0);
        n.finalize(rate_, dc);
    }

    std::array<double, kNodes> sources(double vIn) const noexcept {
        std::array<double, kNodes> b{};
        b[G1] = vIn / 68.0e3;
        b[A1] = kSupply / 220.0e3;
        b[A2] = kSupply / 100.0e3;
        b[S] = kSupply / kSupplyR;
        return b;
    }

    wdf::Triode2DLUT lut_{wdf::TriodeKorenParameters{}};
    TriodeNodalNetwork<kNodes, 3, 4> net_;
    double rate_ = 192000.0, volume_ = 0.6;
    double outDc_ = 0.0, outputResistance_ = 650.0, currentV1_ = 0.0, currentV2_ = 0.0;
};

} // namespace dsp::circuits::preamps
