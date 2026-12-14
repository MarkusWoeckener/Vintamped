#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

// High-voltage supply of the Tweed '58 1x8 (after the Fender 5F1 schematic,
// docs/tweed-1x8-reference.md). Original topology, no choke:
//
//   PT 325-0-325 VAC --5Y3GT (full wave)--> B+1: 16u   (OT primary, 6V6 plate)
//      B+1 --10k 2W--> B+2: 8u                         (6V6 screen, pin 4)
//      B+2 --22k-----> B+3: 8u                         (V1a/V1b 100k plate loads)
//
// Data provenance:
//  - topology, 325-0-325 VAC, 5Y3, 16u at the rectifier, 10k 2W, node voltages
//    B+1 360 V / B+2 325 V / B+3 250 V: 5F1 schematic as annotated by
//    R. Robinette (robrobinette.com/How_Amps_Work.htm).
//  - 22k and the two 8u: parts list of a 5F1 replica kit (StewMac "57 Mini
//    Tweed", eyelets 16-17-18), matching the three filter nodes above.
//  - 5Y3GT: tube drop 50 V at 125 mA per plate (RCA/TubePad data). The law
//    I = k V^1.5 (shape as for the GZ34 in TweedPowerSupply) is anchored at
//    that point; the data sheet's typical capacitor-input operation (350 VAC,
//    20u, 50 R per plate: 390 V at 62.5 mA, 360 V at 125 mA) is a test.
//  - transformer winding resistance: NOT published; fitted so that the idle
//    B+1 node meets the 360 V chart value at 117 VAC mains. B+2 and B+3 are
//    then predictions.
//
// Numerics: trapezoidal companions for the three capacitors. The linear
// ladder B+2/B+3 is eliminated exactly, leaving one scalar Newton solve at the
// reservoir node with both rectifier anodes. Stage currents come from the
// caller (previous sample, see Tweed1x8Amplifier).
class Tweed1x8PowerSupply {
public:
    // Defaults: the 5F1 values above. The 5E3 Deluxe has the same topology with its own
    // values (Tweed5E3Amplifier::supplyParameters()).
    struct Parameters {
        double mainsRms = 117.0, mainsHz = 60.0, highVoltageRms = 325.0;
        double windingResistance = 245.0;  // per half winding, fitted to B+1 = 360 V (see header)
        double referenceMainsRms = 117.0;  // mains voltage at which highVoltageRms applies
        double reservoir = 16.0e-6, screenCap = 8.0e-6, preampCap = 8.0e-6;
        double r12 = 10.0e3, r23 = 22.0e3;
    };
    struct Loads { double plate = 0, screen = 0, preamp = 0; };
    struct Rails { double plate = 0, screen = 0, preamp = 0; };

    // 5Y3GT: 50 V at 125 mA  ->  k = 0.125 / 50^1.5
    static constexpr double k5Y3 = 0.125 / 353.55339059327378;

    struct CurrentSlope { double current = 0, conductance = 0; };
    /// One 5Y3GT anode in series with @p r: I with Vtube + r I = total, I = k Vtube^1.5.
    static CurrentSlope anode(double total, double r) noexcept {
        if (total <= 0.0) return {};
        double v = total / (1.0 + r * k5Y3 * std::sqrt(total));
        double low = 0.0, high = total;
        for (int i = 0; i < 30; ++i) {
            const double root = std::sqrt(v);
            const double f = v + r * k5Y3 * v * root - total;
            if (f > 0) high = v; else low = v;
            if (std::abs(f) < 1e-11) break;
            const double next = v - f / (1.0 + 1.5 * r * k5Y3 * root);
            v = (next > low && next < high) ? next : 0.5 * (low + high);
        }
        const double root = std::sqrt(std::max(v, 0.0));
        const double i = k5Y3 * v * root;
        // dI/dtotal = gt / (1 + r gt) with gt = dI/dVtube
        const double gt = 1.5 * k5Y3 * root;
        return {i, gt / (1.0 + r * gt)};
    }

    Tweed1x8PowerSupply() noexcept { prepare(192000.0); }

    void prepare(double rate) noexcept { rate_ = std::max(1000.0, rate); build(); }
    void setParameters(const Parameters& p) noexcept { params_ = p; build(); }
    const Parameters& getParameters() const noexcept { return params_; }

    void reset(const Rails& r, double phase = 0.0) noexcept {
        v_ = {r.plate, r.screen, r.preamp};
        i_ = {0, 0, 0};
        phase_ = phase; rectifier_ = 0.0;
        syncMains();
        trial_ = v_;
    }

    Rails processSample(const Loads& load) noexcept {
        const double gA = 2.0 * rate_ * params_.reservoir, gB = 2.0 * rate_ * params_.screenCap, gC = 2.0 * rate_ * params_.preampCap;
        const double hA = gA * v_[0] + i_[0], hB = gB * v_[1] + i_[1], hC = gC * v_[2] + i_[2];
        // Ladder for given A:  B: (gB + g1 + g2) B - g2 C = hB - Is + g1 A
        //                      C: -g2 B + (gC + g2) C = hC - Ip
        const double rb = hB - load.screen, rc = hC - load.preamp;
        const double bBase = (rb * m11_ - m01_ * rc) / det_, cBase = (m00_ * rc - m01_ * rb) / det_;
        const double bSlope = slopeB_, cSlope = slopeC_;
        // Node A: gA A - hA + g1 (A - B(A)) + Iplate - Irect(A) = 0
        const double g1 = 1.0 / params_.r12;
        const double pk = params_.highVoltageRms * std::sqrt(2.0) * params_.mainsRms / params_.referenceMainsRms;
        const double ac = pk * sinNext_;
        double a = trial_[0], lo = -1.0e4, hi = 1.0e4;
        rectifier_ = 0.0;
        for (int it = 0; it < 40; ++it) {
            const auto d1 = anode(ac - a, params_.windingResistance);
            const auto d2 = anode(-ac - a, params_.windingResistance);
            const double f = gA * a - hA + g1 * (a - bBase - bSlope * a) + load.plate - d1.current - d2.current;
            if (f > 0) hi = std::min(hi, a); else lo = std::max(lo, a);
            const double df = gA + g1 * (1.0 - bSlope) + d1.conductance + d2.conductance;
            if (std::abs(f) < 1.0e-10) { rectifier_ = d1.current + d2.current; break; }
            double next = a - f / df;
            if (!(next > lo && next < hi)) next = 0.5 * (lo + hi);
            else if (d1.current == 0.0 && d2.current == 0.0 && ac - next <= 0.0 && -ac - next <= 0.0) { a = next; break; }
            a = next;
        }
        trial_ = {a, bBase + bSlope * a, cBase + cSlope * a};
        const double g[3] = {gA, gB, gC};
        for (int k = 0; k < 3; ++k) { i_[static_cast<std::size_t>(k)] = g[k] * (trial_[static_cast<std::size_t>(k)] - v_[static_cast<std::size_t>(k)]) - i_[static_cast<std::size_t>(k)]; }
        v_ = trial_;
        phase_ += dPhase_;
        if (phase_ >= 2.0 * std::numbers::pi) { phase_ -= 2.0 * std::numbers::pi; syncMains(); }
        else {
            const double s = sinNext_ * cosStep_ + cosNext_ * sinStep_;
            const double c = cosNext_ * cosStep_ - sinNext_ * sinStep_;
            sinNext_ = s; cosNext_ = c;
        }
        return getRails();
    }

    Rails getRails() const noexcept { return {v_[0], v_[1], v_[2]}; }
    double getRectifierCurrent() const noexcept { return rectifier_; }
    double getMainsPhase() const noexcept { return phase_; }

private:
    Parameters params_{};
    double rate_ = 192000.0, dPhase_ = 0.0, phase_ = 0.0;
    std::array<double, 3> v_{360, 325, 250}, i_{}, trial_{360, 325, 250};
    double rectifier_ = 0.0;
    double sinNext_ = 0.0, cosNext_ = 1.0, sinStep_ = 0.0, cosStep_ = 1.0;
    double m00_ = 1, m01_ = 0, m11_ = 1, det_ = 1, slopeB_ = 0, slopeC_ = 0;
    void syncMains() noexcept { sinNext_ = std::sin(phase_ + dPhase_); cosNext_ = std::cos(phase_ + dPhase_); }
    void build() noexcept {
        dPhase_ = 2.0 * std::numbers::pi * params_.mainsHz / rate_;
        const double gB = 2.0 * rate_ * params_.screenCap, gC = 2.0 * rate_ * params_.preampCap;
        const double g1 = 1.0 / params_.r12, g2 = 1.0 / params_.r23;
        m00_ = gB + g1 + g2; m01_ = -g2; m11_ = gC + g2;
        det_ = m00_ * m11_ - m01_ * m01_;
        slopeB_ = g1 * m11_ / det_;
        slopeC_ = -m01_ * g1 / det_;
        sinStep_ = std::sin(dPhase_); cosStep_ = std::cos(dPhase_);
        syncMains();
    }
};

} // namespace dsp::circuits::poweramps
