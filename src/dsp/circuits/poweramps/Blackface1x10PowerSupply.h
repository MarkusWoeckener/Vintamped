#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

// High-voltage supply of the Blackface '65 1x10 (Fender AA1164 drawing, values and
// sources in docs/blackface-1x10-reference.md). Original topology, no choke:
//
//   TR1 340-0-340 VAC --5U4GB (full wave)--> A: 20u  (OT centre tap, 6V6 plates)
//      A --1k 1W--> B: 20u    (6V6 screens, reverb driver via TR3, tremolo oscillator)
//      B --18k 1W--> E: 20u   (+320 V filter node, no load)
//      E --18k 1W--> D: 20u   (V1, V3, phase inverter)
//
// The bias winding is the same HV winding (100k into the bias rectifier); the
// amplifier reads the winding voltage from hvInstant().
//
// Data provenance:
//  - topology, 340-0-340 VAC, 5U4GB, four 20u/450, 1k/18k/18k, node voltages
//    A +420 / B (screens +400) / E +320 / D +240: the AA1164 drawing.
//  - 5U4GB: tube drop 44 V per plate at 225 mA (RCA receiving tube manual RC-30).
//    The law I = k V^1.5 (shape as for the 5Y3 in Tweed1x8PowerSupply) is anchored there.
//  - transformer: the drawing prints 340-0-340 VAC (loaded); no-load EMF and winding
//    resistance are not published for the 125P1B (or its Hammond drop-in 290AX). With
//    340 V as EMF the A node tops out near 404 V and the bias line (rectified from the same
//    winding) near -30 V, both below the drawing. Two values are fitted at 117 VAC mains:
//    EMF 380 V per half (bias line -34 V) and winding resistance 250 ohm per half (A node
//    420 V). B, E, D and all valve voltages are then predictions checked by the tests.
//
// Numerics: trapezoidal companions for the four capacitors. The linear ladder B/E/D is
// eliminated exactly (affine in A), leaving one scalar Newton solve at A with both
// rectifier anodes. Stage currents come from the caller (previous sample).
class Blackface1x10PowerSupply {
public:
    struct Parameters {
        double mainsRms = 117.0, referenceMainsRms = 117.0, mainsHz = 60.0;
        double highVoltageRms = 380.0;     // no-load EMF per half winding, fitted (see header)
        double windingResistance = 250.0;  // per half winding, fitted (see header)
        double capA = 20.0e-6, capB = 20.0e-6, capE = 20.0e-6, capD = 20.0e-6;
        double rAB = 1000.0, rBE = 18000.0, rED = 18000.0;
    };
    struct Loads { double plate = 0, screen = 0, preamp = 0; };
    struct Rails { double plate = 0, screen = 0, mid = 0, preamp = 0; };

    // 5U4GB: 44 V at 225 mA  ->  k = 0.225 / 44^1.5
    static constexpr double k5U4 = 0.225 / 291.86298151133607;

    struct CurrentSlope { double current = 0, conductance = 0; };
    /// One 5U4GB anode in series with @p r: Vtube + r I = total, I = k Vtube^1.5.
    static CurrentSlope anode(double total, double r) noexcept {
        if (total <= 0.0) return {};
        double v = total / (1.0 + r * k5U4 * std::sqrt(total));
        double low = 0.0, high = total;
        for (int i = 0; i < 30; ++i) {
            const double root = std::sqrt(v);
            const double f = v + r * k5U4 * v * root - total;
            if (f > 0) high = v; else low = v;
            if (std::abs(f) < 1e-11) break;
            const double next = v - f / (1.0 + 1.5 * r * k5U4 * root);
            v = (next > low && next < high) ? next : 0.5 * (low + high);
        }
        const double root = std::sqrt(std::max(v, 0.0));
        const double gt = 1.5 * k5U4 * root;
        return {k5U4 * v * root, gt / (1.0 + r * gt)};
    }

    Blackface1x10PowerSupply() noexcept { prepare(192000.0); }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); build(); }
    void setParameters(const Parameters& p) noexcept { params_ = p; build(); }
    const Parameters& getParameters() const noexcept { return params_; }

    void reset(const Rails& r, double phase = 0.0) noexcept {
        v_ = {r.plate, r.screen, r.mid, r.preamp};
        i_ = {0, 0, 0, 0};
        phase_ = phase; rectifier_ = 0.0;
        syncMains();
        trialA_ = r.plate;
    }

    Rails processSample(const Loads& load) noexcept {
        const double g[4] = {2.0 * rate_ * params_.capA, 2.0 * rate_ * params_.capB,
                             2.0 * rate_ * params_.capE, 2.0 * rate_ * params_.capD};
        double h[4];
        for (int k = 0; k < 4; ++k) h[k] = g[k] * v_[k] + i_[k];
        // Ladder B, E, D for a given A: M [B E D]^T = r + [gAB A, 0, 0]^T
        const double r[3] = {h[1] - load.screen, h[2], h[3] - load.preamp};
        double base[3];
        for (int k = 0; k < 3; ++k) base[k] = inv_[k][0] * r[0] + inv_[k][1] * r[1] + inv_[k][2] * r[2];
        const double gAB = 1.0 / params_.rAB;
        // Node A: gA A - hA + gAB (A - B(A)) + Iplate - Irect(A) = 0, B(A) = base0 + slope0 A
        const double pk = hvPeak();
        const double ac = pk * sinNext_;
        double a = trialA_, lo = -1.0e4, hi = 1.0e4;
        rectifier_ = 0.0;
        for (int it = 0; it < 40; ++it) {
            const auto d1 = anode(ac - a, params_.windingResistance);
            const auto d2 = anode(-ac - a, params_.windingResistance);
            const double f = g[0] * a - h[0] + gAB * (a - base[0] - slope_[0] * a) + load.plate - d1.current - d2.current;
            if (f > 0) hi = std::min(hi, a); else lo = std::max(lo, a);
            const double df = g[0] + gAB * (1.0 - slope_[0]) + d1.conductance + d2.conductance;
            if (std::abs(f) < 1.0e-10) { rectifier_ = d1.current + d2.current; break; }
            double next = a - f / df;
            if (!(next > lo && next < hi)) next = 0.5 * (lo + hi);
            else if (d1.current == 0.0 && d2.current == 0.0 && ac - next <= 0.0 && -ac - next <= 0.0) { a = next; break; }
            a = next;
        }
        trialA_ = a;
        const double nv[4] = {a, base[0] + slope_[0] * a, base[1] + slope_[1] * a, base[2] + slope_[2] * a};
        for (int k = 0; k < 4; ++k) { i_[k] = g[k] * (nv[k] - v_[k]) - i_[k]; v_[k] = nv[k]; }
        hvNow_ = ac;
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
    double getMainsPhase() const noexcept { return phase_; }
    /// Open-circuit peak of one half of the HV winding at the present mains voltage.
    double hvPeak() const noexcept { return params_.highVoltageRms * std::sqrt(2.0) * params_.mainsRms / params_.referenceMainsRms; }
    /// Voltage of one end of the HV winding in the last solved sample (bias rectifier feed).
    double hvInstant() const noexcept { return hvNow_; }

private:
    Parameters params_{};
    double rate_ = 192000.0, dPhase_ = 0.0, phase_ = 0.0;
    std::array<double, 4> v_{420, 410, 320, 240}, i_{};
    double trialA_ = 420.0, rectifier_ = 0.0, hvNow_ = 0.0;
    double sinNext_ = 0.0, cosNext_ = 1.0, sinStep_ = 0.0, cosStep_ = 1.0;
    double inv_[3][3] = {}, slope_[3] = {};
    void syncMains() noexcept { sinNext_ = std::sin(phase_ + dPhase_); cosNext_ = std::cos(phase_ + dPhase_); }
    void build() noexcept {
        dPhase_ = 2.0 * std::numbers::pi * params_.mainsHz / rate_;
        const double gB = 2.0 * rate_ * params_.capB, gE = 2.0 * rate_ * params_.capE, gD = 2.0 * rate_ * params_.capD;
        const double g1 = 1.0 / params_.rAB, g2 = 1.0 / params_.rBE, g3 = 1.0 / params_.rED;
        const double m[3][3] = {{gB + g1 + g2, -g2, 0.0}, {-g2, gE + g2 + g3, -g3}, {0.0, -g3, gD + g3}};
        // 3x3 inverse (cofactors)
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
        for (int k = 0; k < 3; ++k) slope_[k] = inv_[k][0] * g1;
        sinStep_ = std::sin(dPhase_); cosStep_ = std::cos(dPhase_);
        syncMains();
    }
};

} // namespace dsp::circuits::poweramps
