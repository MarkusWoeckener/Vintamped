#pragma once
#include "BassmanPowerSupply.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

// Fender AB763 Deluxe Reverb high-voltage supply (component map:
// docs/ab763-component-map.md). Original topology:
//
//   PT 125P23 330-0-330 VAC --GZ34--> A: 2x16u in parallel (32u)
//      A -> OT 125A1A centre tap (6V6 plates)
//      A --choke 125C3A--> B: 16u   (6V6 screens via 470R, reverb driver via
//                                    reverb transformer, tremolo V5)
//      B --10k--> C: 16u            (12AT7 phase inverter)
//      C --10k--> D: 16u            (V1, V2, V4 preamp triodes)
//
// Fixed bias (-35 V on the 220k power-grid returns) is an explicit ideal rail
// here: its own rectifier/divider ripple is outside this model.
//
// Data provenance, see the component map:
//  - topology, 330-0-330 VAC, GZ34, 2x16u parallel, node voltages
//    A~420/B 415/C 325/D 280 V and -35 V bias: Fender AB763 Deluxe Reverb
//    schematic as annotated by R. Robinette.
//  - choke 4 H / 167 Ohm: published data of the Hammond 194A, sold as the
//    125C3A replacement. The original part was not measured.
//  - transformer winding resistance: NOT published. The default is an
//    explicit fit so that the idle A node meets the 420 V chart value at
//    117 VAC; nodes B, C and D are then predictions checked by tests.
//  - GZ34 law: the Mullard fit shared with BassmanPowerSupply.
//
// Numerics: trapezoidal companions for all four capacitors and the choke.
// The linear ladder B/C/D/choke is eliminated exactly, leaving one scalar
// Newton solve at the reservoir node A with both rectifier anodes. Stage
// currents are supplied by the caller (see AB763Amplifier for the coupling).
class AB763PowerSupply {
public:
    struct Parameters {
        double mainsRms = 117.0, mainsHz = 60.0, highVoltageRms = 330.0;
        double windingResistance = 75.0;    // fitted, see header
        double chokeHenries = 4.0, chokeResistance = 167.0;
        double biasVoltage = -35.0;
    };
    struct Loads { double plate = 0, screen = 0, phaseInverter = 0, preamp = 0; };
    struct Rails { double plate = 0, screen = 0, phaseInverter = 0, preamp = 0, bias = 0; };

    static constexpr double kReservoir = 32.0e-6;   // 2x16u parallel
    static constexpr double kNodeCap = 16.0e-6;     // B, C, D
    static constexpr double kRbc = 10.0e3, kRcd = 10.0e3;

    AB763PowerSupply() noexcept { prepare(192000.0); }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        build();
    }
    void setParameters(const Parameters& p) noexcept { params_ = p; build(); }
    const Parameters& getParameters() const noexcept { return params_; }

    void reset(const Rails& r, double chokeCurrent, double phase = 0.0) noexcept {
        v_ = {r.plate, r.screen, r.phaseInverter, r.preamp};
        i_ = {0, 0, 0, 0};
        iL_ = chokeCurrent; vL_ = r.plate - r.screen;
        phase_ = phase; rectifier_ = 0.0;
        syncMains();
        trial_ = v_; trialIL_ = iL_; converged_ = true;
    }

    // Solve one time step for the given stage currents without committing.
    Rails solveTrial(const Loads& load) noexcept {
        const double gA = 2.0 * rate_ * kReservoir, gN = 2.0 * rate_ * kNodeCap;
        const double hA = gA * v_[0] + i_[0];
        const double hB = gN * v_[1] + i_[1], hC = gN * v_[2] + i_[2], hD = gN * v_[3] + i_[3];
        // Choke: L di/dt = vA - vB - R i  (trapezoidal): i = gL*(vA - vB) + hL
        const double hL = gL_ * (vL_ + (2.0 * rate_ * params_.chokeHenries - params_.chokeResistance) * iL_);
        // Linear ladder, unknowns B,C,D given vA:
        //  B: gN*B - hB - iL + (B-C)/Rbc + Is = 0 with iL = gL*(A-B)+hL
        //  C: gN*C - hC + (C-B)/Rbc + (C-D)/Rcd + Ipi = 0
        //  D: gN*D - hD + (D-C)/Rcd + Ipre = 0
        // Solve as affine function of A: [B,C,D] = base + slope*A.
        const double rB = hB + hL - load.screen, rC = hC - load.phaseInverter, rD = hD - load.preamp;
        double base[3];
        const double* slope = slope_;
        solveLadder(rB, rC, rD, base);
        const double iLbase = gL_ * (-base[0]) + hL, iLslope = gL_ * (1.0 - slope[0]);
        // Node A: gA*A - hA + iL(A) + Iplate - Irect(A) = 0
        const double pk = params_.highVoltageRms * std::sqrt(2.0) * params_.mainsRms / 117.0;
        const double ac = pk * sinNext_;
        double a = trial_[0];
        converged_ = false;
        double lo = -1.0e4, hi = 1.0e4;
        for (int it = 0; it < 40; ++it) {
            const auto d1 = BassmanPowerSupply::gz34Anode(ac - a, params_.windingResistance);
            const auto d2 = BassmanPowerSupply::gz34Anode(-ac - a, params_.windingResistance);
            const double f = gA * a - hA + iLbase + iLslope * a + load.plate - d1.current - d2.current;
            if (f > 0) hi = std::min(hi, a); else lo = std::max(lo, a);
            const double df = gA + iLslope + d1.conductance + d2.conductance;
            if (std::abs(f) < 1.0e-10) { converged_ = true; rectifier_ = d1.current + d2.current; break; }
            double next = a - f / df;
            if (!(next > lo && next < hi)) next = 0.5 * (lo + hi);
            // Neither anode conducts at a nor at next: f is affine there, so
            // the Newton step is exact and needs no further evaluation.
            else if (d1.current == 0.0 && d2.current == 0.0 && ac - next <= 0.0 && -ac - next <= 0.0) {
                a = next;
                converged_ = true;
                rectifier_ = 0.0;
                break;
            }
            a = next;
        }
        trial_ = {a, base[0] + slope[0] * a, base[1] + slope[1] * a, base[2] + slope[2] * a};
        trialIL_ = iLbase + iLslope * a;
        return getTrialRails();
    }

    void commit() noexcept {
        const double gA = 2.0 * rate_ * kReservoir, gN = 2.0 * rate_ * kNodeCap;
        const double g[4] = {gA, gN, gN, gN};
        for (int k = 0; k < 4; ++k) { i_[k] = g[k] * (trial_[k] - v_[k]) - i_[k]; v_[k] = trial_[k]; }
        iL_ = trialIL_; vL_ = v_[0] - v_[1];
        phase_ += dPhase_;
        if (phase_ >= 2.0 * std::numbers::pi) {
            phase_ -= 2.0 * std::numbers::pi;
            syncMains();   // exact once per mains cycle, no drift of the rotation below
        } else {
            // sin(phase + dPhase) by rotation instead of a sin() call per sample.
            const double s = sinNext_ * cosStep_ + cosNext_ * sinStep_;
            const double c = cosNext_ * cosStep_ - sinNext_ * sinStep_;
            sinNext_ = s; cosNext_ = c;
        }
    }

    Rails processSample(const Loads& load) noexcept { const auto r = solveTrial(load); commit(); return r; }

    Rails getRails() const noexcept { return {v_[0], v_[1], v_[2], v_[3], params_.biasVoltage}; }
    Rails getTrialRails() const noexcept { return {trial_[0], trial_[1], trial_[2], trial_[3], params_.biasVoltage}; }
    double getChokeCurrent() const noexcept { return iL_; }
    double getRectifierCurrent() const noexcept { return rectifier_; }
    double getMainsPhase() const noexcept { return phase_; }
    bool converged() const noexcept { return converged_; }

private:
    Parameters params_{};
    double rate_ = 192000.0, dPhase_ = 0.0, phase_ = 0.0;
    double gL_ = 0.0;
    std::array<double, 4> v_{420, 415, 325, 280}, i_{}, trial_{420, 415, 325, 280};
    double iL_ = 0.0, vL_ = 0.0, trialIL_ = 0.0, rectifier_ = 0.0;
    double sinNext_ = 0.0, cosNext_ = 1.0, sinStep_ = 0.0, cosStep_ = 1.0;
    double slope_[3]{};   // ladder response to node A (constant per rate)
    void syncMains() noexcept { sinNext_ = std::sin(phase_ + dPhase_); cosNext_ = std::cos(phase_ + dPhase_); }
    bool converged_ = true;
    // Tridiagonal ladder matrix (B,C,D), factored once per rate.
    double m00_ = 0, m01_ = 0, m11_ = 0, m12_ = 0, m22_ = 0;

    void build() noexcept {
        dPhase_ = 2.0 * std::numbers::pi * params_.mainsHz / rate_;
        const double z = 2.0 * rate_ * params_.chokeHenries + params_.chokeResistance;
        gL_ = 1.0 / z;
        const double gN = 2.0 * rate_ * kNodeCap, g1 = 1.0 / kRbc, g2 = 1.0 / kRcd;
        m00_ = gN + gL_ + g1; m01_ = -g1;
        m11_ = gN + g1 + g2;  m12_ = -g2;
        m22_ = gN + g2;
        solveLadder(gL_, 0.0, 0.0, slope_);
        sinStep_ = std::sin(dPhase_); cosStep_ = std::cos(dPhase_);
        syncMains();
    }
    // Solves the symmetric tridiagonal ladder for right-hand side (b, c, d).
    void solveLadder(double b, double c, double d, double out[3]) const noexcept {
        const double c11 = m11_ - m01_ * m01_ / m00_;
        const double c22 = m22_ - m12_ * m12_ / c11;
        const double cc = c - m01_ * b / m00_;
        const double dd = d - m12_ * cc / c11;
        out[2] = dd / c22;
        out[1] = (cc - m12_ * out[2]) / c11;
        out[0] = (b - m01_ * out[1]) / m00_;
    }
};

} // namespace dsp::circuits::poweramps
