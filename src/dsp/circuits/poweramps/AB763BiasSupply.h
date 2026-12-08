#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * Fender AB763 Deluxe Reverb fixed-bias supply (component map:
 * docs/ab763-component-map.md, "Biasnetz"). Original topology, read from the
 * AB763 Deluxe Reverb schematic (R. Robinette annotation):
 *
 *   PT bias tap --470R 1W--|<|-- F (25u/50V to ground) --10k-L bias pot--> W --> 10k BIAS --> ground
 *                         diode                                    (wiper W = "FIXED BIAS -35V",
 *                                                                   feeds both 220k 6V6 grid returns)
 *   F is also the "-55 V" tap for the tremolo jump start (2.2M, see AB763Tremolo).
 *
 * The 10k-L pot sits between F and the 10k BIAS resistor; its wiper is W. The
 * bias tap voltage is not printed on the schematic: 50 VAC from the centre tap
 * at 120 VAC mains is the published value of the Hammond 290BX, the drop-in
 * replacement listed for the Deluxe Reverb PT (125P23B/022749). Its winding
 * resistance is not published either: the HV winding's fitted 75 Ohm per 330 V
 * scaled to 50 V (11 Ohm, assumption, small against 470 Ohm). Diode: 1N4007
 * SPICE parameters (Is 7.03 nA, N 1.808), the silicon type Fender fitted.
 *
 * The bias pot is a service adjustment: reset() sets it so that W sits at the
 * schematic's -35 V at idle (Fender: "set to -35 V"). F (printed -55 V) is then
 * a prediction, checked in ab763_tests.
 *
 * Coupling: the two 220k grid returns carry the current (o1 + o2 - 2W)/220k
 * from the 6V6 grid nodes of the previous sample (one sample at the
 * oversampled rate; the network's fastest time constant is ~25u*3.5k = 90 ms).
 * Under grid conduction this current shifts the bias, as in the original.
 */
class AB763BiasSupply {
public:
    struct Parameters {
        double mainsRms = 117.0, mainsHz = 60.0;
        double tapRms = 50.0 * 117.0 / 120.0;   // Hammond 290BX: 50 VAC at 120 VAC mains
        double seriesResistance = 470.0 + 11.0;  // 470R 1W + winding (assumption)
        double filterCap = 25.0e-6, potOhms = 10.0e3, biasResistor = 10.0e3, gridReturn = 220.0e3;
        double targetBias = -35.0;
        bool ideal = false;   // diagnostics only: W held at targetBias, F at targetBias * 55/35 (no ripple)
    };
    static constexpr double kIs = 7.02767e-9, kNVt = 1.80803 * 0.025852;

    AB763BiasSupply() noexcept { prepare(192000.0); }
    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        dPhase_ = 2.0 * std::numbers::pi * p_.mainsHz / rate_;
        sinStep_ = std::sin(dPhase_); cosStep_ = std::cos(dPhase_);
        sync();
    }
    void setParameters(const Parameters& p) noexcept { p_ = p; prepare(rate_); }
    const Parameters& getParameters() const noexcept { return p_; }

    /// Runs the supply to its idle periodic state with zero grid current and
    /// adjusts the bias pot so that the mean wiper voltage is the target.
    void reset(double mainsPhase) noexcept {
        phase_ = mainsPhase;
        sync();
        if (p_.ideal) { w_ = p_.targetBias; f_ = p_.targetBias * 55.0 / 35.0; return; }
        pot_ = 0.5;
        f_ = 1.6 * p_.targetBias; w_ = p_.targetBias; iC_ = 0.0; u_ = 0.5;
        const int cycle = static_cast<int>(rate_ / p_.mainsHz + 0.5);
        for (int pass = 0; pass < 20; ++pass) {
            const int n = cycle * (pass == 0 ? 40 : 10);
            double sumF = 0.0, sumW = 0.0;
            for (int k = 0; k < n; ++k) {
                process(2.0 * w_, phaseAdvance());
                if (k >= n - 2 * cycle) { sumF += f_; sumW += w_; }
            }
            const double meanF = sumF / (2 * cycle), meanW = sumW / (2 * cycle);
            if (std::abs(meanW - p_.targetBias) < 1.0e-3) break;
            // W = F (Rlow + Rb) / (Rpot + Rb) with open grid returns: adjust Rlow.
            const double ratio = std::clamp(p_.targetBias / std::min(meanF, -1.0), 0.0, 1.0);
            pot_ = std::clamp((ratio * (p_.potOhms + p_.biasResistor) - p_.biasResistor) / p_.potOhms, 0.0, 1.0);
        }
    }

    /**
     * One time step. @p gridSum = o1 + o2 (the two power-grid node voltages of
     * the previous sample). Returns the wiper voltage W.
     */
    double processSample(double gridSum) noexcept {
        if (p_.ideal) { (void)phaseAdvance(); w_ = p_.targetBias; f_ = p_.targetBias * 55.0 / 35.0; return w_; }
        process(gridSum, phaseAdvance());
        return w_;
    }

    double getBias() const noexcept { return w_; }
    double getFilter() const noexcept { return f_; }
    double getPotPosition() const noexcept { return pot_; }   // fraction of 10k between W and the 10k BIAS resistor
    double getDiodeCurrent() const noexcept { return iD_; }
    double getMainsPhase() const noexcept { return phase_; }

private:
    Parameters p_{};
    double rate_ = 192000.0, dPhase_ = 0.0, phase_ = 0.0, pot_ = 0.5;
    double sin_ = 0.0, cos_ = 1.0, sinStep_ = 0.0, cosStep_ = 1.0;
    double f_ = -55.0, w_ = -35.0, iC_ = 0.0, iD_ = 0.0, u_ = 0.0;
    // Advances the mains phase and returns sin(phase): rotation per sample,
    // exact resync once per mains cycle (no sin() call per sample).
    double phaseAdvance() noexcept {
        phase_ += dPhase_;
        if (phase_ >= 2.0 * std::numbers::pi) { phase_ -= 2.0 * std::numbers::pi; sync(); }
        else {
            const double s = sin_ * cosStep_ + cos_ * sinStep_;
            const double c = cos_ * cosStep_ - sin_ * sinStep_;
            sin_ = s; cos_ = c;
        }
        return sin_;
    }
    void sync() noexcept { sin_ = std::sin(phase_); cos_ = std::cos(phase_); }

    void process(double gridSum, double sinPhase) noexcept {
        // Tap in phase with the HV half that the AB763PowerSupply calls +ac.
        const double tap = p_.tapRms * std::sqrt(2.0) * (p_.mainsRms / 117.0) * sinPhase;
        const double rUp = std::max(p_.potOhms * (1.0 - pot_), 1.0e-3);
        const double rDown = p_.potOhms * pot_ + p_.biasResistor;
        const double gG = 2.0 / p_.gridReturn;
        // W linear in F: (W-F)/rUp + W/rDown + gG*W - gridSum/R = 0
        const double gw = 1.0 / rUp + 1.0 / rDown + gG;
        const double wSlope = (1.0 / rUp) / gw, wBase = (gridSum / p_.gridReturn) / gw;
        // F: gc*F - h + (F - W(F))/rUp + iDiode = 0; trapezoidal capacitor
        const double gc = 2.0 * rate_ * p_.filterCap;
        const double h = gc * f_ + iC_;
        const double gF = gc + (1.0 - wSlope) / rUp;
        const double rhs = h + wBase / rUp;
        // Without diode current: F0 = rhs / gF.
        double f = rhs / gF, i = 0.0;
        const double R = p_.seriesResistance;
        if (f - tap > 0.1) {
            // Diode conducts: unknown junction voltage u, i = Is(e^{u/nVt}-1), F = tap + u + R i.
            // KCL: gF*(tap + u + R i) + i - rhs = 0, monotone in u.
            double u = std::clamp(u_, 0.2, 1.2);
            double lo = -1.0, hi = std::min(f - tap, 2.0) + 1e-9;
            for (int it = 0; it < 60; ++it) {
                const double e = std::exp(u / kNVt);
                const double id = kIs * (e - 1.0), did = kIs * e / kNVt;
                const double g = gF * (tap + u + R * id) + id - rhs;
                if (g > 0) hi = u; else lo = u;
                const double dg = gF * (1.0 + R * did) + did;
                double next = u - g / dg;
                if (!(next > lo && next < hi)) next = 0.5 * (lo + hi);
                if (std::abs(next - u) < 1.0e-12) { u = next; break; }
                u = next;
            }
            i = kIs * (std::exp(u / kNVt) - 1.0);
            f = tap + u + R * i;
            u_ = u;
        }
        iC_ = gc * (f - f_) - iC_;
        f_ = f; iD_ = i;
        w_ = wBase + wSlope * f;
    }
};

} // namespace dsp::circuits::poweramps
