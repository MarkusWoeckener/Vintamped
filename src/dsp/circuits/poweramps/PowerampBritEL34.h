#pragma once

#include "PowerampEL34.h"
#include "PhaseInverterBritLead.h"
#include "NFBNetworkBritEL34.h"
#include "OutputTransformerFluxCore.h"
#include "BritEL34PowerSupply.h"
#include "dsp/circuits/preamps/BritEL34Preamp.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Brit EL34 phase inverter and output stage, 100 W (4x EL34) or 50 W (2x EL34).
 *
 * Sources: Unicord drawings 70-6-11 ("Marshall 1959") and 70-19-11 ("Marshall 1987"),
 * July 70 (see docs/brit-el34-reference.md):
 *   - V3 ECC83 long-tailed pair: .022 uF in, 1M grid resistors to the tail node, 470 Ohm
 *     cathode resistor, 10k tail to node F, .1 uF from the second grid to F, plate resistors
 *     82k / 100k, 47 pF across the plates (PhaseInverterBritLead::configureBritEL34()).
 *   - .022 uF coupling capacitors, 220k bias feed resistors.
 *   - 100 W: 4x EL34, 5.6k grid stopper and 1k screen resistor per valve.
 *     50 W: 2x EL34, no grid stoppers and no screen resistors drawn.
 *   - Feedback 47k from the 16 Ohm tap, 5k PRESENCE with .1 uF (NFBNetworkBritEL34).
 *   - HT supply BritEL34PowerSupply (bridge / 50 uF / choke / 50 uF / 20k / 100 uF on the 100 W,
 *     2-diode full wave / 100 uF / choke / 50 uF / 20k / 50 uF on the 50 W).
 *
 * Not printed (assumptions, see the reference doc): output transformers from the Hammond
 * drop-in replacements (1750U 1.75k / 8.85 H / 100 W for the 100 W, 1750N 3.2k / 18.3 H /
 * 50 W for the 50 W), mains transformers and chokes (BritEL34PowerSupply), and the bias pot
 * setting: idle at 70 % of the EL34's 25 W anode dissipation (17.5 W), the common service
 * setting. The EL34 law, the OT core model and the voice-coil loading factor are those of
 * the Brit Lead output stages.
 *
 * The amp has no master volume.
 */
class PowerampBritEL34 {
public:
    enum class Variant { Hundred = 0, Fifty = 1 };

    static constexpr double kIdleDissipation = 17.5; // W per EL34 (70 % of 25 W)
    static constexpr float kLoadImpedance = 0.40f;

    struct Spec {
        int tubesPerSide;
        float rLoadTube;        // per valve: Zaa / 4 * tubes per side
        float zaa;
        double lp, ratedPower;
        float stopperOhm;
        bool screenResistor;
        BritEL34PowerSupply::Parameters supply;
        double normalCathodeC;  // preamp V1 Normal cathode capacitor
    };
    [[nodiscard]] static Spec spec(Variant v) noexcept {
        if (v == Variant::Fifty)
            return {1, 800.0f, 3200.0f, 18.3, 50.0, 0.0f, false, BritEL34PowerSupply::fiftyWatt(), 320.0e-6};
        return {2, 875.0f, 1750.0f, 8.85, 100.0, 5600.0f, true, BritEL34PowerSupply::hundredWatt(), 250.0e-6};
    }

    explicit PowerampBritEL34(Variant v = Variant::Hundred) noexcept {
        (void)idleOperatingPoint(Variant::Fifty); // both idle points once, off the audio thread
        setVariant(v);
    }

    void setVariant(Variant v) noexcept {
        variant_ = v;
        spec_ = spec(v);
        transformer_ = OutputTransformerFluxCore{spec_.zaa, 8.0f, spec_.lp, kneeFor(spec_)};
        transformer_.prepare(sampleRate_);
        reset();
    }
    [[nodiscard]] Variant getVariant() const noexcept { return variant_; }

    void prepare(double rate) noexcept {
        sampleRate_ = std::max(rate, 1000.0);
        phaseInverter_.prepare(sampleRate_);
        supplyDiv_ = std::max(1, static_cast<int>(std::lround(sampleRate_ / 48000.0)));
        transformer_.prepare(sampleRate_);
        nfb_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        const IdlePoint& dc = idleOperatingPoint(variant_);
        vBias_ = dc.vBias;
        phaseInverter_.configureBritEL34(spec_.tubesPerSide, vBias_, static_cast<float>(NFBNetworkBritEL34::dcResistance()),
                                      spec_.stopperOhm);
        phaseInverter_.computeOperatingPoint(static_cast<float>(dc.piAverage));
        phaseInverter_.reset();
        transformer_.reset();
        nfb_.reset();
        supply_ = dc.supply;
        supply_.prepare(sampleRate_ / supplyDiv_);
        rails_ = railsPrev_ = railsNext_ = dc.supply.getRails();
        loadAcc_ = {};
        supplyPhase_ = 0;
        preampLoad_ = dc.preampCurrent;
        prevSecOut_ = 0.0f;
        prevPIReturn_ = 0.0f;
        warmVAk1_ = warmVAk2_ = dc.branch.vAk;
        warmVSk1_ = warmVSk2_ = dc.branch.vSk;
        lastBranch1_ = lastBranch2_ = dc.branch;
        cache1_ = {};
        cache2_ = {};
    }

    void setPresence(float p) noexcept { nfb_.setPresence(p); }
    [[nodiscard]] float getPresence() const noexcept { return nfb_.getPresence(); }

    /// Current the preamp draws from the phase inverter node (A), from the last sample.
    void setPreampLoad(double amps) noexcept { preampLoad_ = amps; }
    /// Phase inverter node voltage (feeds the preamp's V2 / V1 nodes).
    [[nodiscard]] double getPIRail() const noexcept { return rails_.pi; }
    [[nodiscard]] const BritEL34PowerSupply::Rails& getRails() const noexcept { return rails_; }
    [[nodiscard]] float getBiasVoltage() const noexcept { return vBias_; }
    [[nodiscard]] double getIdlePIRail() const noexcept { return idleOperatingPoint(variant_).piAverage; }

    /**
     * @param vIn phase inverter input (TREBLE wiper), V
     * @param backEMF voice-coil back-EMF, V
     * @return secondary terminal voltage across the 8 Ohm load, V
     */
    [[nodiscard]] float processSample(float vIn, float backEMF = 0.0f) noexcept {
        const float vNfb = nfb_.processSample(prevSecOut_, prevPIReturn_);
        const float vPI = static_cast<float>(rails_.pi);
        const auto drive = phaseInverter_.processSample(vIn, vNfb, vPI);
        prevPIReturn_ = phaseInverter_.getReturnCurrentToNodeF(vNfb);

        const float vSupply = static_cast<float>(rails_.raw);
        const float vScreen = static_cast<float>(rails_.screen);
        const bool noRs = !spec_.screenResistor;
        const auto b1 = PowerampEL34::solveBranchLoaded(drive.drivePos, vSupply, vScreen, warmVAk1_, warmVSk1_,
                                                        spec_.rLoadTube, vBias_, spec_.tubesPerSide, noRs, &cache1_);
        const auto b2 = PowerampEL34::solveBranchLoaded(drive.driveNeg, vSupply, vScreen, warmVAk2_, warmVSk2_,
                                                        spec_.rLoadTube, vBias_, spec_.tubesPerSide, noRs, &cache2_);
        warmVAk1_ = b1.vAk; warmVSk1_ = b1.vSk;
        warmVAk2_ = b2.vAk; warmVSk2_ = b2.vSk;
        lastBranch1_ = b1; lastBranch2_ = b2;

        stepSupply({static_cast<double>(b1.iAnodeBranch) + b2.iAnodeBranch,
                    static_cast<double>(b1.iScreenBranch) + b2.iScreenBranch,
                    piCurrent(vPI) + preampLoad_});

        const float vThev = transformer_.processSample(b1.iAnodeBranch, b2.iAnodeBranch);
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;
        return vSec;
    }
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    [[nodiscard]] const PhaseInverterBritLead& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const NFBNetworkBritEL34& getNFB() const noexcept { return nfb_; }
    [[nodiscard]] const EL34BranchResult& getLastBranch1() const noexcept { return lastBranch1_; }
    [[nodiscard]] const EL34BranchResult& getLastBranch2() const noexcept { return lastBranch2_; }

    struct IdlePoint {
        float vBias = -40.0f;
        BritEL34PowerSupply supply;
        EL34BranchResult branch;
        double rawAverage = 0, screenAverage = 0, piAverage = 0, preampCurrent = 0;
    };

    /// Idle point of supply, phase inverter, preamp load and output valves, iterated to
    /// consistency (computed once per variant, not real-time).
    [[nodiscard]] static const IdlePoint& idleOperatingPoint(Variant v) noexcept {
        static const IdlePoint hundred = computeIdle(Variant::Hundred);
        static const IdlePoint fifty = computeIdle(Variant::Fifty);
        return v == Variant::Fifty ? fifty : hundred;
    }

private:
    [[nodiscard]] static double kneeFor(const Spec& s) noexcept {
        return OutputTransformerFluxCore::kneeFromRating(s.ratedPower, 70.0, s.zaa, s.lp, 0.01);
    }

    [[nodiscard]] double piCurrent(float vPI) const noexcept {
        return (static_cast<double>(vPI) - phaseInverter_.getVp1()) / 82000.0
             + (static_cast<double>(vPI) - phaseInverter_.getVp2()) / 100000.0;
    }

    static IdlePoint computeIdle(Variant v) noexcept {
        const Spec s = spec(v);
        IdlePoint p;
        p.supply.setParameters(s.supply);
        p.supply.prepare(48000.0);
        PhaseInverterBritLead pi;
        preamps::BritEL34Preamp pre;
        pre.setNormalCathodeCapacitance(s.normalCathodeC);
        const double peak = s.supply.openRms * std::sqrt(2.0);
        double raw = peak - 30.0, screen = raw - 5.0, x = raw - 80.0;
        const bool noRs = !s.screenResistor;
        for (int round = 0; round < 6; ++round) {
            pi.configureBritEL34(s.tubesPerSide, p.vBias, static_cast<float>(NFBNetworkBritEL34::dcResistance()), s.stopperOhm);
            pi.computeOperatingPoint(static_cast<float>(x));
            const double iPi = (x - pi.getVp1DC()) / 82000.0 + (x - pi.getVp2DC()) / 100000.0;
            pre.reset(x);
            p.preampCurrent = pre.supplyCurrent();
            auto idleAt = [&](float vb) {
                return PowerampEL34::solveBranchLoaded(0.0f, static_cast<float>(raw), static_cast<float>(screen),
                                                       static_cast<float>(raw) - 40.0f, static_cast<float>(screen) - 5.0f,
                                                       s.rLoadTube, vb, s.tubesPerSide, noRs);
            };
            auto err = [&](float vb) {
                const auto r = idleAt(vb);
                return static_cast<double>(r.iAnodeSingle) * r.vAk - kIdleDissipation;
            };
            float b0 = p.vBias, b1 = p.vBias - 1.0f;
            double e0 = err(b0);
            for (int k = 0; k < 40; ++k) {
                const double e1 = err(b1);
                if (std::abs(e1) < 1.0e-6 || e1 == e0) break;
                const float b2 = b1 - static_cast<float>(e1 * (b1 - b0) / (e1 - e0));
                b0 = b1; e0 = e1; b1 = b2;
            }
            p.vBias = b1;
            p.branch = idleAt(p.vBias);
            const BritEL34PowerSupply::Loads loads{2.0 * p.branch.iAnodeBranch, 2.0 * p.branch.iScreenBranch,
                                                iPi + p.preampCurrent};
            p.supply.settle(loads, round == 0 ? 2.5 : 1.0);
            double sr = 0, ss = 0, sx = 0;
            constexpr int kPeriod = 960;
            for (int i = 0; i < kPeriod; ++i) {
                const auto r = p.supply.process(loads);
                sr += r.raw; ss += r.screen; sx += r.pi;
            }
            raw = sr / kPeriod; screen = ss / kPeriod; x = sx / kPeriod;
        }
        p.rawAverage = raw; p.screenAverage = screen; p.piAverage = x;
        return p;
    }

    void stepSupply(const BritEL34PowerSupply::Loads& l) noexcept {
        loadAcc_.plate += l.plate; loadAcc_.screen += l.screen; loadAcc_.pi += l.pi;
        if (++supplyPhase_ >= supplyDiv_) {
            const double k = 1.0 / supplyDiv_;
            railsPrev_ = railsNext_;
            railsNext_ = supply_.process({loadAcc_.plate * k, loadAcc_.screen * k, loadAcc_.pi * k});
            loadAcc_ = {};
            supplyPhase_ = 0;
        }
        const double f = static_cast<double>(supplyPhase_ + 1) / supplyDiv_;
        auto lerp = [f](double a, double b) { return a + f * (b - a); };
        rails_.raw = lerp(railsPrev_.raw, railsNext_.raw);
        rails_.screen = lerp(railsPrev_.screen, railsNext_.screen);
        rails_.pi = lerp(railsPrev_.pi, railsNext_.pi);
        rails_.chokeCurrent = railsNext_.chokeCurrent;
        rails_.rectifierCurrent = railsNext_.rectifierCurrent;
    }

    Variant variant_ = Variant::Hundred;
    Spec spec_ = spec(Variant::Hundred);
    double sampleRate_ = 48000.0;
    float vBias_ = -40.0f;
    float prevSecOut_ = 0.0f, prevPIReturn_ = 0.0f;
    double preampLoad_ = 0.0;
    float warmVAk1_ = 450.0f, warmVSk1_ = 450.0f, warmVAk2_ = 450.0f, warmVSk2_ = 450.0f;
    EL34BranchResult lastBranch1_{}, lastBranch2_{};
    PowerampEL34::EL34BranchCache cache1_{}, cache2_{};

    PhaseInverterBritLead phaseInverter_;
    NFBNetworkBritEL34 nfb_;
    BritEL34PowerSupply supply_;
    BritEL34PowerSupply::Rails rails_{}, railsPrev_{}, railsNext_{};
    BritEL34PowerSupply::Loads loadAcc_{};
    int supplyDiv_ = 1, supplyPhase_ = 0;
    OutputTransformerFluxCore transformer_{1750.0f, 8.0f, 8.85, 1.0};
};

} // namespace dsp::circuits::poweramps
