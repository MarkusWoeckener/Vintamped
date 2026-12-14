#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

// High-voltage supply of the Blackface '65 2x12 (Fender AB763 Twin drawing, values and
// sources in docs/blackface-2x12-reference.md). Original topology:
//
//   TR1 (125P34A) HV winding with centre tap --two silicon diodes (full wave)--> A:
//      2x 70u / 350 V in series (35 uF) with 2x 220k balancing resistors (440k bleed)
//      A = OT centre tap (6L6GC anodes)
//      A --choke TR2 (125C1A)--> B: 20u   (6L6GC screens via 470R, reverb driver via
//                                           TR4, tremolo V5)
//      B --1k--> C: 20u                    (12AT7 phase inverter)
//      C --4.7k--> D: 20u                  (V1, V2, V4 preamp triodes)
//
// Data provenance:
//  - topology, capacitors, resistors, node voltages A/B +460, C +450, D +410: the drawing.
//  - power transformer: Hammond 290FX, sold as the 125P34A replacement: 640 V CT at
//    517.5 mA, 665.26 V CT no load at 120 V mains, HV DCR 20.82 ohm (end to end), primary
//    DCR 0.765 ohm. Per half winding: EMF 332.63 V, resistance 10.41 ohm plus the primary
//    referred to the half winding (0.765 x 2.772^2 = 5.88 ohm), 16.29 ohm in all.
//    Nothing is fitted.
//  - choke: Hammond 194B, sold as the 125C1A replacement: 4 H at 90 mA DC, 108.0 ohm.
//  - silicon diode: 0.8 V forward drop, conducting only forward (ideal switch).
//
// Numerics: trapezoidal companions for the four capacitors and the choke. The ladder
// B/C/D with the choke is eliminated exactly (affine in A), leaving one scalar solve at A
// with both rectifier halves (piecewise linear, at most four state changes per sample).
// Stage currents come from the caller (previous sample).
class Blackface2x12PowerSupply {
public:
    struct Parameters {
        double mainsRms = 120.0, referenceMainsRms = 120.0, mainsHz = 60.0;
        double highVoltageRms = 332.63;     // no-load EMF per half winding (290FX)
        double windingResistance = 16.29;   // per half winding incl. referred primary
        double diodeDrop = 0.8;
        double capA = 35.0e-6, capB = 20.0e-6, capC = 20.0e-6, capD = 20.0e-6;
        double bleed = 440.0e3;
        double chokeHenries = 4.0, chokeResistance = 108.0;
        double rBC = 1000.0, rCD = 4700.0;
    };
    struct Loads { double plate = 0, screen = 0, phaseInverter = 0, preamp = 0; };
    struct Rails { double plate = 0, screen = 0, phaseInverter = 0, preamp = 0; };

    Blackface2x12PowerSupply() noexcept { prepare(192000.0); }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); build(); }
    void setParameters(const Parameters& p) noexcept { params_ = p; build(); }
    const Parameters& getParameters() const noexcept { return params_; }

    void reset(const Rails& r, double chokeCurrent, double phase = 0.0) noexcept {
        v_ = {r.plate, r.screen, r.phaseInverter, r.preamp};
        i_ = {0, 0, 0, 0};
        iL_ = chokeCurrent;
        vAB_ = params_.chokeResistance * chokeCurrent;
        phase_ = phase; rectifier_ = 0.0;
        syncMains();
    }

    Rails processSample(const Loads& load) noexcept {
        const double g[4] = {2.0 * rate_ * params_.capA, 2.0 * rate_ * params_.capB,
                             2.0 * rate_ * params_.capC, 2.0 * rate_ * params_.capD};
        double h[4];
        for (int k = 0; k < 4; ++k) h[k] = g[k] * v_[k] + i_[k];
        // Choke (L in series with R), trapezoidal: iL = gL (vA - vB) + jL.
        const double kL = 0.5 / (rate_ * params_.chokeHenries);
        const double den = 1.0 + kL * params_.chokeResistance;
        const double gL = kL / den;
        const double jL = (iL_ * (1.0 - kL * params_.chokeResistance) + kL * vAB_) / den;
        // Ladder B, C, D for a given A: M [B C D]^T = r + [gL A, 0, 0]^T
        const double r[3] = {h[1] - load.screen + jL, h[2] - load.phaseInverter, h[3] - load.preamp};
        double base[3];
        for (int k = 0; k < 3; ++k) base[k] = inv_[k][0] * r[0] + inv_[k][1] * r[1] + inv_[k][2] * r[2];
        // Node A: gA A - hA + gBleed A + (gL (A - B(A)) + jL) + Iplate - Irect(A) = 0
        const double ac = hvPeak() * sinNext_;
        const double gR = 1.0 / params_.windingResistance, vf = params_.diodeDrop;
        const double gBase = g[0] + 1.0 / params_.bleed + gL * (1.0 - slope_[0]);
        const double rhsBase = h[0] - jL + gL * base[0] - load.plate;
        // Try the conduction states in turn: the solution is the one consistent with its state.
        const double drive[2] = {ac - vf, -ac - vf};
        double a = rhsBase / gBase;
        rectifier_ = 0.0;
        for (int it = 0; it < 4; ++it) {
            double gs = gBase, rs = rhsBase, irect = 0.0;
            bool on[2];
            for (int k = 0; k < 2; ++k) {
                on[k] = drive[k] - a > 0.0;
                if (on[k]) { gs += gR; rs += gR * drive[k]; }
            }
            const double next = rs / gs;
            bool same = true;
            for (int k = 0; k < 2; ++k) {
                const bool onNext = drive[k] - next > 0.0;
                if (onNext != on[k]) same = false;
                if (on[k]) irect += gR * (drive[k] - next);
            }
            a = next;
            if (same) { rectifier_ = irect; break; }
        }
        const double nv[4] = {a, base[0] + slope_[0] * a, base[1] + slope_[1] * a, base[2] + slope_[2] * a};
        for (int k = 0; k < 4; ++k) { i_[k] = g[k] * (nv[k] - v_[k]) - i_[k]; v_[k] = nv[k]; }
        iL_ = gL * (nv[0] - nv[1]) + jL;
        vAB_ = nv[0] - nv[1];
        phase_ += dPhase_;
        if (phase_ >= 2.0 * std::numbers::pi) { phase_ -= 2.0 * std::numbers::pi; syncMains(); }
        else {
            const double s = sinNext_ * cosStep_ + cosNext_ * sinStep_;
            const double c = cosNext_ * cosStep_ - sinNext_ * sinStep_;
            sinNext_ = s; cosNext_ = c;
        }
        return getRails();
    }

    Rails getRails() const noexcept { return {v_[0], v_[1], v_[2], v_[3]}; }
    double getRectifierCurrent() const noexcept { return rectifier_; }
    double getChokeCurrent() const noexcept { return iL_; }
    double getMainsPhase() const noexcept { return phase_; }
    /// Open-circuit peak of one half of the HV winding at the present mains voltage.
    double hvPeak() const noexcept { return params_.highVoltageRms * std::sqrt(2.0) * params_.mainsRms / params_.referenceMainsRms; }

private:
    Parameters params_{};
    double rate_ = 192000.0, dPhase_ = 0.0, phase_ = 0.0;
    std::array<double, 4> v_{460, 458, 450, 410}, i_{};
    double iL_ = 0.0, vAB_ = 0.0, rectifier_ = 0.0;
    double sinNext_ = 0.0, cosNext_ = 1.0, sinStep_ = 0.0, cosStep_ = 1.0;
    double inv_[3][3] = {}, slope_[3] = {};
    void syncMains() noexcept { sinNext_ = std::sin(phase_ + dPhase_); cosNext_ = std::cos(phase_ + dPhase_); }
    void build() noexcept {
        dPhase_ = 2.0 * std::numbers::pi * params_.mainsHz / rate_;
        const double kL = 0.5 / (rate_ * params_.chokeHenries);
        const double gL = kL / (1.0 + kL * params_.chokeResistance);
        const double gB = 2.0 * rate_ * params_.capB, gC = 2.0 * rate_ * params_.capC, gD = 2.0 * rate_ * params_.capD;
        const double g2 = 1.0 / params_.rBC, g3 = 1.0 / params_.rCD;
        const double m[3][3] = {{gB + gL + g2, -g2, 0.0}, {-g2, gC + g2 + g3, -g3}, {0.0, -g3, gD + g3}};
        const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]);
        inv_[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) / det;
        inv_[0][1] = -(m[0][1] * m[2][2] - m[0][2] * m[2][1]) / det;
        inv_[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det;
        inv_[1][0] = -(m[1][0] * m[2][2] - m[1][2] * m[2][0]) / det;
        inv_[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det;
        inv_[1][2] = -(m[0][0] * m[1][2] - m[0][2] * m[1][0]) / det;
        inv_[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) / det;
        inv_[2][1] = -(m[0][0] * m[2][1] - m[0][1] * m[2][0]) / det;
        inv_[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det;
        for (int k = 0; k < 3; ++k) slope_[k] = inv_[k][0] * gL;
        sinStep_ = std::sin(dPhase_); cosStep_ = std::cos(dPhase_);
        syncMains();
    }
};

} // namespace dsp::circuits::poweramps
