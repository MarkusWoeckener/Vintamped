#pragma once
#include "preamps/BlackfacePreamp.h"
#include "poweramps/AB763PowerSupply.h"
#include "poweramps/PhaseInverterAB763.h"
#include "poweramps/Poweramp6V6.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits {

/**
 * Complete Fender AB763 Deluxe Reverb electrical path (issues #13/#14):
 * Vibrato-channel preamp (BlackfacePreamp: V2a, tone stack, volume and the
 * coupled V1b/V2b/V4a/V4b network) -> 12AT7 long-tailed-pair phase inverter
 * with 820R/47R speaker feedback -> 2x 6V6GT -> output transformer, all fed by
 * the AB763 supply (GZ34, 32u, 4H choke, 10k/16u ladder, -35 V fixed bias).
 *
 * Coupling, per sample:
 *  - Feedback loop (secondary -> PI -> 6V6 -> OT) is part of the PI Newton
 *    solve (secondary voltage as an unknown), so the 820R feedback has no unit delay.
 *  - Supply rails use the stage currents of the previous sample (one sample at
 *    the 4x rate is 5.2 us; the fastest supply time constant, 10k x 16u, is
 *    160 ms). The rails themselves are solved implicitly.
 *  - The PI input grid sees the preamp network as a Thevenin source; its 1M
 *    return to the tail junction (bootstrap) and its grid current are solved
 *    with the PI and handed back to the preamp's output-network capacitors.
 *
 * Remaining model boundaries (see docs/ab763-component-map.md): the 6V6GT law,
 * the output transformer and the speaker load are the existing generic
 * Poweramp6V6 models; the 6V6 screen current is the RCA 6V6GT class AB1
 * zero-signal ratio (4 mA screen / 70 mA plate for the pair); the bias rail is
 * an ideal -35 V source; tremolo, the Normal-channel signal path and the
 * original spring tank are not modelled.
 */
class AB763Amplifier {
public:
    using Rails = poweramps::AB763PowerSupply::Rails;
    using Loads = poweramps::AB763PowerSupply::Loads;
    static constexpr float kLoadImpedance = poweramps::Poweramp6V6::kLoadImpedance;
    static constexpr double kScreenResistor = 470.0;
    static constexpr double kScreenRatio = 4.0 / 70.0;

    AB763Amplifier() noexcept {
        transformer_.setPrimaryImpedance(6600.0f);   // 125A1A 6.6k : 8 Ohm
        transformer_.setSecondaryImpedance(8.0f);
        transformer_.setSaturationVoltage(320.0f);
        transformer_.setNominalSupplyVoltage(410.0f);
    }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        supply_.prepare(rate_);
        pi_.prepare(rate_);
        transformer_.prepare(rate_);
    }

    /**
     * Brings supply, preamp DC, PI DC and coupling caps to a common idle
     * equilibrium (fixed-point over the stage currents; the supply ripple is
     * simulated, not assumed).
     */
    void reset(preamps::BlackfacePreamp& preamp) noexcept {
        Rails rails{420.0, 415.0, 325.0, 280.0, supply_.getParameters().biasVoltage};
        Loads loads{};
        double phase = 0.0;
        for (int pass = 0; pass < 4; ++pass) {
            preamp.setNominalSupplyVoltage(rails.preamp);
            pi_.reset(rails.phaseInverter, rails.bias);
            double ip = 0.024;
            for (int k = 0; k < 6; ++k) {
                const double screen = rails.screen - kScreenResistor * kScreenRatio * ip;
                ip = poweramps::Poweramp6V6::compute6V6CurrentAtGridExact(rails.bias, screen, rails.plate);
            }
            loads = {2.0 * ip, 2.0 * kScreenRatio * ip + preamp.getDriverSupplyCurrent(),
                     pi_.getDC().supplyCurrent, preamp.getSupplyCurrent()};
            supply_.reset(rails, loads.screen + loads.phaseInverter + loads.preamp, phase);
            const int steps = static_cast<int>(rate_ * (pass == 0 ? 2.0 : 0.5));
            for (int n = 0; n < steps; ++n) (void)supply_.processSample(loads);
            phase = supply_.getMainsPhase();
            rails = supply_.getRails();
            quiescentPlate_ = ip;
        }
        // Final stage equilibria at the settled rails; the supply keeps its state.
        preamp.setNominalSupplyVoltage(rails.preamp);
        pi_.reset(rails.phaseInverter, rails.bias);
        transformer_.reset();
        lastLoads_ = loads;
        idleRails_ = rails;
        secondary_ = 0.0;
        ipA_ = ipB_ = quiescentPlate_;
        failures_ = 0;
        iterations_ = 0;
    }

    /**
     * @param input  Voltage at the V2a grid network (after the amp input coupling).
     * @param backEMF Speaker back-EMF held from the base-rate acoustic stage.
     * @return OT secondary terminal voltage (Thevenin + load * back-EMF), like Poweramp6V6.
     */
    float processSample(float input, float backEMF, preamps::BlackfacePreamp& preamp) noexcept {
        // 1. Supply rails from the previous sample's stage currents.
        const Rails rails = supply_.processSample(lastLoads_);

        // 2. Preamp up to the PI grid, fed by node D.
        preamp.setPICoupled(true);
        preamp.setSupplyVoltage(rails.preamp);
        (void)preamp.processSample(input);
        // Plugin MASTER (not on the original amp): an ideal attenuator of ratio
        // m between node Z and the PI grid (voltage m*V, resistance m^2*R, grid
        // current reflected as m*I). m = 1 is the original circuit.
        const double m = master_;
        const double es = m * preamp.getPIGridSourceVoltage();
        const double rs = std::max(m * m * preamp.getPIGridSourceResistance(), 1.0);

        // 3. PI, 6V6 pair and OT with the 820R speaker feedback in one Newton solve.
        poweramps::PhaseInverterAB763::OutputLoop loop;
        const auto ot = transformer_.getLoopParameters(static_cast<float>(rails.plate));
        loop.plateSupply = rails.plate;
        loop.screenA = rails.screen - kScreenResistor * kScreenRatio * ipA_;
        loop.screenB = rails.screen - kScreenResistor * kScreenRatio * ipB_;
        loop.lpState = ot.lp; loop.lpCoeff = ot.c; loop.halfPrimary = ot.halfPrimary;
        loop.vSat = ot.vSatDynamic; loop.invTurns = ot.invTurns;
        loop.emf = static_cast<double>(kLoadImpedance) * backEMF;
        const auto& r = pi_.solveClosedLoop(es, rs, rails.phaseInverter, rails.bias, loop);
        converged_ = pi_.converged();
        iterations_ = pi_.getIterations();
        if (!converged_) ++failures_;

        // 4. Commit.
        pi_.commit();
        transformer_.commitLowpassState(r.secondary - loop.emf);
        secondary_ = r.secondary;
        ipA_ = r.plateCurrentA; ipB_ = r.plateCurrentB;
        preamp.commitPIGridCurrent(m * pi_.getSourceInjection());
        lastLoads_ = {ipA_ + ipB_, kScreenRatio * (ipA_ + ipB_) + preamp.getDriverSupplyCurrent(),
                      r.supplyCurrent, preamp.getSupplyCurrent()};
        return static_cast<float>(secondary_);
    }

    /** Plugin MASTER, 0..1 (see processSample); 1 = original AB763 without master. */
    void setMaster(double m) noexcept { master_ = std::clamp(m, 0.0, 1.0); }
    double getMaster() const noexcept { return master_; }

    const poweramps::AB763PowerSupply& getSupply() const noexcept { return supply_; }
    poweramps::AB763PowerSupply& getSupplyMutable() noexcept { return supply_; }
    const poweramps::PhaseInverterAB763& getPhaseInverter() const noexcept { return pi_; }
    const Loads& getLoads() const noexcept { return lastLoads_; }
    const Rails& getIdleRails() const noexcept { return idleRails_; }
    double getPlateCurrentA() const noexcept { return ipA_; }
    double getPlateCurrentB() const noexcept { return ipB_; }
    double getQuiescentPlateCurrent() const noexcept { return quiescentPlate_; }
    double getSecondary() const noexcept { return secondary_; }
    bool converged() const noexcept { return converged_; }
    unsigned getFailures() const noexcept { return failures_; }
    int getIterations() const noexcept { return iterations_ + 1; }

private:
    double rate_ = 192000.0;
    poweramps::AB763PowerSupply supply_;
    poweramps::PhaseInverterAB763 pi_;
    poweramps::OutputTransformer transformer_{6600.0f, 8.0f, 320.0f};
    Loads lastLoads_{};
    Rails idleRails_{};
    double master_ = 1.0;
    double secondary_ = 0.0;
    double ipA_ = 0.024, ipB_ = 0.024, quiescentPlate_ = 0.024;
    bool converged_ = true;
    unsigned failures_ = 0;
    int iterations_ = 0;
};

} // namespace dsp::circuits
