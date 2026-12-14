#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

// Dual supply of the Solid State '85 1x10 (factory drawing "SCHEMATIC-SIDEKICK-25-REVERB",
// June 1985; values and sources in docs/solid-state-25-reference.md):
//
//   power transformer, centre-tapped secondary --D15 bridge--> A: +rail, C30 3300u
//                                                          --> B: -rail, C31 3300u
//   A --R53 270 1W--> C (+15 V zener D16), B --R54 270 1W--> D (-15 V zener D17):
//   preamp rails, regulated; the zeners take the difference of the current.
//
// Every half cycle each reservoir charges through one bridge diode from its half winding.
// The rails are unregulated: the output stage pulls the rail of its half wave down.
//
// Data provenance:
//  - topology, 3300 uF / 35 V reservoirs, R53/R54 270 ohm, 15 V zeners (GZA-15Z), pilot
//    LED from A through R55 2.2k: the drawing.
//  - transformer: the parts list names it "SK-25, 20VC"; read as 20-0-20 V RMS at 120 V
//    mains (60 Hz), which fits the 35 V reservoirs. Winding plus diode resistance is not
//    published; it is fitted so that the amplifier gives its rated 25 W into 8 ohm at
//    5 % THD (docs/solid-state-25-reference.md).
//  - bridge diode drop 0.9 V (DBA-30C, 3 A bridge, one diode conducts per rail and half cycle).
class SolidState25PowerSupply {
public:
    struct Parameters {
        double mainsRms = 120.0, referenceMainsRms = 120.0, mainsHz = 60.0;
        double secondaryRms = 20.0;      // per half winding (V)
        double sourceResistance = 1.9;   // per half winding incl. diode (ohm), fitted
        double diodeDrop = 0.9;
        double capacitance = 3300.0e-6;
        double quiescent = 0.025;        // output stage idle + driver + input pair (A)
    };

    SolidState25PowerSupply() noexcept { prepare(192000.0); }

    void prepare(double rate) noexcept { rate_ = std::max(rate, 1000.0); }
    void setParameters(const Parameters& p) noexcept { params_ = p; }
    const Parameters& getParameters() const noexcept { return params_; }

    double peakEmf() const noexcept {
        return params_.secondaryRms * std::numbers::sqrt2 * params_.mainsRms / params_.referenceMainsRms;
    }

    /// Both rails at their no-load value (reservoirs charged to the winding peak).
    void reset() noexcept {
        const double v = peakEmf() - params_.diodeDrop;
        vPos_ = v; vNeg_ = -v; phase_ = 0.0;
    }

    /// Fixed preamp-rail and pilot-LED current of each rail at rail magnitude @p v.
    static double fixedLoad(double v, bool positive) noexcept {
        double i = std::max(v - 15.0, 0.0) / 270.0;
        if (positive) i += std::max(v - 2.0, 0.0) / 2200.0;
        return i;
    }

    /**
     * @param loadPos current drawn from the positive rail by the output stage (A, >= 0)
     * @param loadNeg current drawn from the negative rail by the output stage (A, >= 0)
     */
    void processSample(double loadPos, double loadNeg) noexcept {
        const double dt = 1.0 / rate_;
        phase_ += 2.0 * std::numbers::pi * params_.mainsHz * dt;
        if (phase_ > 2.0 * std::numbers::pi) phase_ -= 2.0 * std::numbers::pi;
        const double e = peakEmf() * std::abs(std::sin(phase_)) - params_.diodeDrop;
        const double rs = params_.sourceResistance, c = params_.capacitance;
        // Charging current with the rail as it is at the end of the step (implicit in the
        // diode branch, explicit in the load): stable for any rs * c.
        auto step = [&](double v, double load) {
            const double vNew = (v + dt / c * (e / rs - load)) / (1.0 + dt / (c * rs));
            if (vNew < e) return vNew;                         // diode conducts
            return std::max(v - dt / c * load, 0.0);           // diode off
        };
        vPos_ = step(vPos_, loadPos + params_.quiescent + fixedLoad(vPos_, true));
        vNeg_ = -step(-vNeg_, loadNeg + params_.quiescent + fixedLoad(-vNeg_, false));
    }

    double positiveRail() const noexcept { return vPos_; }
    double negativeRail() const noexcept { return vNeg_; }

private:
    Parameters params_{};
    double rate_ = 192000.0;
    double vPos_ = 27.4, vNeg_ = -27.4, phase_ = 0.0;
};

} // namespace dsp::circuits::poweramps
