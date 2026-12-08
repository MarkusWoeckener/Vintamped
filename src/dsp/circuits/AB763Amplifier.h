#pragma once
#include "preamps/BlackfacePreamp.h"
#include "poweramps/AB763PowerSupply.h"
#include "poweramps/PhaseInverterAB763.h"
#include "poweramps/Poweramp6V6.h"
#include "poweramps/AB763BiasSupply.h"
#include "poweramps/OutputTransformerFluxCore.h"
#include "poweramps/Tube6V6GT.h"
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
 * Output stage (package 8, docs/ab763-component-map.md):
 *  - 6V6GT: Tube6V6GT, fitted to the RCA table values; the anode voltage is a
 *    real circuit quantity (B+ minus primary copper minus/plus half the
 *    anode-to-anode voltage), the screen current comes from the same law and
 *    drops across the 470R screen resistors (previous sample's current).
 *  - Output transformer 125A1A: Hammond 1750H drop-in data (6.6k CT : 8 Ohm,
 *    primary DCR 428 Ohm, Lp 21.4 H at 1 kHz, 20 W, < 1 % THD at 70 Hz) in
 *    OutputTransformerFluxCore (flux-dependent core saturation, knee from the
 *    rating as for the JCM800).
 *  - Bias: AB763BiasSupply (bias tap, 470R, diode, 25u, 10k-L pot, 10k) instead
 *    of an ideal -35 V rail; its filter node is the tremolo's -55 V tap.
 * Remaining boundaries: speaker load (the plugin's speaker/cabinet chain),
 * secondary DCR (0.41 Ohm) and leakage beyond the 16 kHz low-pass, 6V6 grid
 * current law (generic square law), heater/standby not modelled.
 */
class AB763Amplifier {
public:
    using Rails = poweramps::AB763PowerSupply::Rails;
    using Loads = poweramps::AB763PowerSupply::Loads;
    static constexpr float kLoadImpedance = poweramps::Poweramp6V6::kLoadImpedance;
    static constexpr double kScreenResistor = 470.0;
    // Hammond 1750H (drop-in for the 125A1A), hammfg.com/files/parts/pdf/1750H.pdf
    static constexpr double kPrimaryImpedance = 6600.0, kSecondaryImpedance = 8.0;
    static constexpr double kPrimaryDCR = 428.0;            // Brown-Blue
    static constexpr double kPrimaryInductance = 21.4;      // H, 1 kHz 1 V OC
    static constexpr double kRatedPower = 20.0, kRatedDistortionFrequency = 70.0, kRatedDistortion = 0.01;
    static double coreKneeFluxLinkage() noexcept {
        return poweramps::OutputTransformerFluxCore::kneeFromRating(kRatedPower, kRatedDistortionFrequency,
                                                                   kPrimaryImpedance, kPrimaryInductance, kRatedDistortion);
    }

    AB763Amplifier() noexcept = default;

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        supply_.prepare(rate_);
        bias_.prepare(rate_);
        pi_.prepare(rate_);
        transformer_.prepare(rate_);
    }

    /**
     * Brings supply, preamp DC, PI DC and coupling caps to a common idle
     * equilibrium (fixed-point over the stage currents; the supply ripple is
     * simulated, not assumed).
     */
    void reset(preamps::BlackfacePreamp& preamp) noexcept {
        bias_.reset(0.0);
        Rails rails{420.0, 415.0, 325.0, 280.0, bias_.getBias()};
        Loads loads{};
        double phase = 0.0;
        poweramps::Tube6V6GT::Loaded q{};
        for (int pass = 0; pass < 4; ++pass) {
            rails.bias = bias_.getBias();
            preamp.setNominalSupplyVoltageB(rails.screen);
            preamp.setNominalSupplyVoltage(rails.preamp);
            preamp.setBiasTapVoltage(bias_.getFilter());
            pi_.reset(rails.phaseInverter, rails.bias);
            double ig2 = 0.002;
            for (int k = 0; k < 20; ++k) {
                q = poweramps::Tube6V6GT::solveLoaded(rails.bias, rails.screen - kScreenResistor * ig2, rails.plate,
                                                      0.5 * kPrimaryDCR, q.ia, false);
                ig2 = q.ig2;
            }
            loads = {2.0 * q.ia, 2.0 * q.ig2 + preamp.getDriverSupplyCurrent(),
                     pi_.getDC().supplyCurrent, preamp.getSupplyCurrent()};
            supply_.reset(rails, loads.screen + loads.phaseInverter + loads.preamp, phase);
            const int steps = static_cast<int>(rate_ * (pass == 0 ? 2.0 : 0.5));
            for (int n = 0; n < steps; ++n) (void)supply_.processSample(loads);
            phase = supply_.getMainsPhase();
            rails = supply_.getRails();
            quiescentPlate_ = q.ia;
            quiescentScreen_ = q.ig2;
            idleDriverCurrent_ = preamp.getDriverSupplyCurrent();
            idlePreampCurrent_ = preamp.getSupplyCurrent();
        }
        // The bias supply restarts in phase with the HV supply (same winding).
        bias_.reset(phase);
        rails.bias = bias_.getBias();
        preamp.setNominalSupplyVoltageB(rails.screen);
        preamp.setNominalSupplyVoltage(rails.preamp);
        preamp.setBiasTapVoltage(bias_.getFilter());
        pi_.reset(rails.phaseInverter, rails.bias);
        transformer_.prepare(rate_);
        lastLoads_ = loads;
        idleRails_ = rails;
        secondary_ = 0.0;
        ipA_ = ipB_ = quiescentPlate_;
        ig2A_ = ig2B_ = quiescentScreen_;
        gridSum_ = 2.0 * rails.bias;
        failures_ = 0;
        iterations_ = 0;
    }

    /**
     * @param input  Voltage at the V2a grid network (after the amp input coupling).
     * @param backEMF Speaker back-EMF held from the base-rate acoustic stage.
     * @return OT secondary terminal voltage (Thevenin + load * back-EMF), like Poweramp6V6.
     */
    float processSample(float input, float backEMF, preamps::BlackfacePreamp& preamp) noexcept {
        // 1. Supply rails and bias from the previous sample's stage currents.
        Rails rails = supply_.processSample(lastLoads_);
        rails.bias = bias_.processSample(gridSum_);

        // 2. Preamp up to the PI grid, fed by node D.
        preamp.setPICoupled(true);
        preamp.setSupplyVoltage(rails.preamp);
        preamp.setSupplyVoltageB(rails.screen);
        preamp.setBiasTapVoltage(bias_.getFilter());
        (void)preamp.processSample(input);
        const double es = preamp.getPIGridSourceVoltage();
        const double rs = preamp.getPIGridSourceResistance();

        const double piGridCurrent = solveOutput(es, rs, backEMF, rails);
        preamp.commitPIGridCurrent(piGridCurrent);
        lastLoads_ = {ipA_ + ipB_, ig2A_ + ig2B_ + preamp.getDriverSupplyCurrent(),
                      pi_.getResult().supplyCurrent, preamp.getSupplyCurrent()};
        return static_cast<float>(secondary_);
    }

    /**
     * Bench measurement entry: the power section (PI, 6V6 pair, OT, feedback,
     * supply and bias) driven by an ideal source of @p sourceVoltage (AC, at the
     * PI input grid) behind @p sourceResistance instead of the preamp. The
     * preamp's supply currents are held at their idle values from reset(). Used
     * by the rated-power reference test (an amp is rated at the speaker output;
     * this isolates the stage that sets that rating).
     */
    float processPowerSection(double sourceVoltage, double sourceResistance, float backEMF) noexcept {
        Rails rails = supply_.processSample(lastLoads_);
        rails.bias = bias_.processSample(gridSum_);
        (void)solveOutput(sourceVoltage, sourceResistance, backEMF, rails);
        lastLoads_ = {ipA_ + ipB_, ig2A_ + ig2B_ + idleDriverCurrent_, pi_.getResult().supplyCurrent, idlePreampCurrent_};
        return static_cast<float>(secondary_);
    }

    const poweramps::AB763PowerSupply& getSupply() const noexcept { return supply_; }
    poweramps::AB763PowerSupply& getSupplyMutable() noexcept { return supply_; }
    const poweramps::PhaseInverterAB763& getPhaseInverter() const noexcept { return pi_; }
    const Loads& getLoads() const noexcept { return lastLoads_; }
    const poweramps::AB763BiasSupply& getBiasSupply() const noexcept { return bias_; }
    poweramps::AB763BiasSupply& getBiasSupplyMutable() noexcept { return bias_; }
    const poweramps::OutputTransformerFluxCore& getTransformer() const noexcept { return transformer_; }
    double getScreenCurrentA() const noexcept { return ig2A_; }
    double getScreenCurrentB() const noexcept { return ig2B_; }
    double getQuiescentScreenCurrent() const noexcept { return quiescentScreen_; }
    const Rails& getIdleRails() const noexcept { return idleRails_; }
    double getPlateCurrentA() const noexcept { return ipA_; }
    double getPlateCurrentB() const noexcept { return ipB_; }
    double getQuiescentPlateCurrent() const noexcept { return quiescentPlate_; }
    double getSecondary() const noexcept { return secondary_; }
    bool converged() const noexcept { return converged_; }
    unsigned getFailures() const noexcept { return failures_; }
    int getIterations() const noexcept { return iterations_ + 1; }

private:
    // PI + 6V6 + OT loop for one sample; commits the PI, OT and stage state.
    // Returns the current to hand back to the source at the PI input grid.
    double solveOutput(double es, double rs, float backEMF, const Rails& rails) noexcept {
        // PI, 6V6 pair and OT with the 820R speaker feedback in one Newton solve.
        poweramps::PhaseInverterAB763::OutputLoop loop;
        loop.plateSupply = rails.plate;
        loop.screenA = rails.screen - kScreenResistor * ig2A_;
        loop.screenB = rails.screen - kScreenResistor * ig2B_;
        loop.lpState = transformer_.getLowpassState();
        loop.lpCoeff = transformer_.getLowpassCoeff();
        loop.turns = transformer_.getTurnsRatio();
        loop.invTurns = 1.0 / loop.turns;
        loop.copperHalf = 0.5 * kPrimaryDCR;
        loop.core = transformer_.loopState();
        loop.emf = static_cast<double>(kLoadImpedance) * backEMF;
        const auto& r = pi_.solveClosedLoop(es, rs, rails.phaseInverter, rails.bias, loop);
        converged_ = pi_.converged();
        iterations_ = pi_.getIterations();
        if (!converged_) ++failures_;

        // Commit.
        pi_.commit();
        const auto& os = pi_.getOutputState();
        transformer_.commitLoop(os.lambda, os.primary, r.secondary - loop.emf);
        secondary_ = r.secondary;
        ipA_ = r.plateCurrentA; ipB_ = r.plateCurrentB;
        ig2A_ = os.screenCurrentA; ig2B_ = os.screenCurrentB;
        gridSum_ = r.power1 + r.power2;
        return pi_.getSourceInjection();
    }

    double rate_ = 192000.0;
    poweramps::AB763PowerSupply supply_;
    poweramps::PhaseInverterAB763 pi_;
    poweramps::AB763BiasSupply bias_;
    poweramps::OutputTransformerFluxCore transformer_{static_cast<float>(kPrimaryImpedance), static_cast<float>(kSecondaryImpedance),
                                                      kPrimaryInductance, coreKneeFluxLinkage()};
    Loads lastLoads_{};
    Rails idleRails_{};
    double secondary_ = 0.0;
    double ipA_ = 0.024, ipB_ = 0.024, quiescentPlate_ = 0.024;
    double idleDriverCurrent_ = 0.0, idlePreampCurrent_ = 0.0;
    double ig2A_ = 0.002, ig2B_ = 0.002, quiescentScreen_ = 0.002, gridSum_ = -70.0;
    bool converged_ = true;
    unsigned failures_ = 0;
    int iterations_ = 0;
};

} // namespace dsp::circuits
