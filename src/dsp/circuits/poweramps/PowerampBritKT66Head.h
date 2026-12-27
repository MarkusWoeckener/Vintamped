#pragma once

#include "TubeKT66.h"
#include "PhaseInverterBritLead.h"
#include "NFBNetworkBritEL34.h"
#include "OutputTransformerFluxCore.h"
#include "BritEL34PowerSupply.h"
#include "dsp/circuits/preamps/BritKT66HeadPreamp.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Brit KT66 '65 head: phase inverter, 2x KT66 push-pull, output transformer, feedback
 *        and GZ34 supply.
 *
 * Source: Marshall "JTM 45 / Basic schematic for Marshall trem amps, types 1961, 1962, 1987/T"
 * (drtube.com/schematics/marshall/jtm45tr.gif, see docs/brit-kt66-head-reference.md):
 *   - ECC83 long-tailed pair: .02 uF in, 1M grid resistors to the tail node, 470 Ohm cathode
 *     resistor, 10k tail to node F, .1 uF from the second grid to F, plates 82k / 100k with
 *     47 pF across the plates (PhaseInverterBritLead::configureBritEL34()).
 *   - .1 uF coupling capacitors and 220k bias feed resistors to the KT66 grids, no grid stoppers.
 *   - 2x KT66; screens fed from the choke output through 1k 2 W and 470 Ohm 1 W per valve.
 *   - Output transformer centre tap on the choke output (as drawn).
 *   - Feedback 27k from the 16 Ohm tap, 5k PRESENCE with .1 uF (NFBNetworkBritKT66Head).
 *   - Supply: GZ34 full wave from a 350-0-350 V winding, reservoir 32 uF, 20 H choke, 32 uF at
 *     the anode / screen node, 8.2k 1 W to the phase inverter node (16 uF), 10k 1 W to the
 *     preamp node (16 uF, part of BritKT66HeadPreamp).
 *
 * Not printed (assumptions, see the reference doc):
 *   - Output transformer: Drake 784-103, 8k a-a (as the Brit KT66 '62); core data of its drop-in
 *     replacement Hammond 1750Q (38 H, 50 W, < 1 % at 70 Hz).
 *   - Mains transformer: Hammond 291KX (listed replacement for this amp): 707.1 V CT no load at
 *     240 V, DCR RED-RED 51.54 Ohm, primary 4.862 Ohm.
 *   - Choke resistance: Hammond 159Q (listed replacement), 100.2 Ohm; the inductance is the
 *     printed 20 H.
 *   - Bias: idle at 17.5 W anode dissipation per KT66 (70 % of 25 W), as on the Brit EL34 '69.
 *
 * Valve law: TubeKT66 (GEC table values). The pair is solved jointly with the transformer
 * primary (anodes at B+ -/+ Vaa / 2, Vaa from the flux-core primary for the differential
 * current) and with both screen voltages behind the shared 1k and the 470 Ohm resistors:
 * a 3x3 Newton per sample (Vaa, Vg2 of each valve).
 *
 * The feedback loop is closed with a one-sample delay. With the 27k feedback resistor this
 * needs at least 176.4 kHz (at 96 kHz the loop oscillates at half the sample rate). The
 * plugin's internal rate with oversampling is 176.4 or 192 kHz; at lower rates (oversampling
 * off) the stage runs substeps at rate * n >= 176.4 kHz.
 *
 * The amp has no master volume.
 */
class PowerampBritKT66Head {
public:
    using Tube = TubeKT66;
    using NFB = NFBNetworkBritKT66Head;

    static constexpr double kIdleDissipation = 17.5;   // W per KT66 (70 % of 25 W)
    static constexpr float kLoadImpedance = 0.50f;     // voice-coil loading factor (as the Brit KT66 '62)
    static constexpr double kScreenCommon = 1000.0;    // 1k 2 W
    static constexpr double kScreenEach = 470.0;       // 470 Ohm 1 W per valve
    static constexpr float kZaa = 8000.0f;             // Drake 784-103
    static constexpr double kLp = 38.0;                // H, Hammond 1750Q
    static constexpr double kRatedPower = 50.0;        // W, Hammond 1750Q
    static constexpr double kRatedZ = 7371.0;          // Ohm, Hammond 1750Q
    static constexpr float kCoupling = 0.1e-6f;        // .1 uF to the KT66 grids

    [[nodiscard]] static BritEL34PowerSupply::Parameters supplyParameters() noexcept {
        BritEL34PowerSupply::Parameters p;
        p.bridge = false;
        p.gz34 = true;
        p.openRms = 707.1 / 2.0;
        p.sourceOhm = 51.54 / 2.0 + 4.862 * (353.55 / 240.0) * (353.55 / 240.0);
        p.mainsHz = 50.0;
        p.cReservoir = 32.0e-6;
        p.chokeH = 20.0; p.chokeOhm = 100.2;
        p.cScreen = 32.0e-6;
        p.rPI = 8.2e3; p.cPI = 16.0e-6;
        return p;
    }

    PowerampBritKT66Head() noexcept {
        (void)idleOperatingPoint();
        (void)Tube::SpaceTable::instance(); // built here, not at the first sample on the audio thread
        reset();
    }

    /// Lowest rate at which the one-sample-delayed feedback loop is solved (see class note).
    static constexpr double kMinInternalRate = 176400.0;

    void prepare(double rate) noexcept {
        rate = std::max(rate, 1000.0);
        substeps_ = rate < kMinInternalRate ? static_cast<int>(std::ceil(kMinInternalRate / rate - 1.0e-9)) : 1;
        sampleRate_ = rate * substeps_;
        phaseInverter_.prepare(sampleRate_);
        supplyDiv_ = std::max(1, static_cast<int>(std::lround(sampleRate_ / 48000.0)));
        transformer_.prepare(sampleRate_);
        nfb_.prepare(sampleRate_);
        reset();
    }

    void reset() noexcept {
        const IdlePoint& dc = idleOperatingPoint();
        vBias_ = dc.vBias;
        phaseInverter_.configureBritEL34(1, vBias_, static_cast<float>(NFB::dcResistance()), 0.0f, kCoupling);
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
        prevIn_ = 0.0f;
        vaa_ = 0.0;
        vs_[0] = vs_[1] = dc.vScreen;
        ia_[0] = ia_[1] = dc.ia;
        is_[0] = is_[1] = dc.is;
        va_[0] = va_[1] = dc.screenAverage;
    }

    void setPresence(float p) noexcept { nfb_.setPresence(p); }
    [[nodiscard]] float getPresence() const noexcept { return nfb_.getPresence(); }

    void setPreampLoad(double amps) noexcept { preampLoad_ = amps; }
    [[nodiscard]] double getPIRail() const noexcept { return rails_.pi; }
    [[nodiscard]] const BritEL34PowerSupply::Rails& getRails() const noexcept { return rails_; }
    [[nodiscard]] float getBiasVoltage() const noexcept { return vBias_; }
    [[nodiscard]] double getIdlePIRail() const noexcept { return idleOperatingPoint().piAverage; }

    /**
     * @param vIn phase inverter input (TREBLE wiper), V
     * @param backEMF voice-coil back-EMF, V
     * @return secondary terminal voltage across the 8 Ohm load, V
     */
    [[nodiscard]] float processSample(float vIn, float backEMF = 0.0f) noexcept {
        if (substeps_ == 1) return step(vIn, backEMF);
        // Below the minimum internal rate (oversampling off): substeps at rate * substeps_,
        // input interpolated linearly, output of the last substep.
        float out = 0.0f;
        int iterations = 0;
        const float d = (vIn - prevIn_) / static_cast<float>(substeps_);
        for (int k = 1; k <= substeps_; ++k) {
            out = step(prevIn_ + d * static_cast<float>(k), backEMF);
            iterations = std::max(iterations, iterations_);
        }
        prevIn_ = vIn;
        iterations_ = iterations;
        return out;
    }
    [[nodiscard]] int getSubsteps() const noexcept { return substeps_; }
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    [[nodiscard]] const PhaseInverterBritLead& getPhaseInverter() const noexcept { return phaseInverter_; }
    [[nodiscard]] const NFB& getNFB() const noexcept { return nfb_; }
    [[nodiscard]] double anodeCurrent(int k) const noexcept { return ia_[k & 1]; }
    [[nodiscard]] double screenCurrent(int k) const noexcept { return is_[k & 1]; }
    [[nodiscard]] double anodeVoltage(int k) const noexcept { return va_[k & 1]; }
    [[nodiscard]] double screenVoltage(int k) const noexcept { return vs_[k & 1]; }
    [[nodiscard]] int lastIterations() const noexcept { return iterations_; }

    struct IdlePoint {
        float vBias = -45.0f;
        BritEL34PowerSupply supply;
        double ia = 0, is = 0, vScreen = 0;
        double rawAverage = 0, screenAverage = 0, piAverage = 0, preampCurrent = 0;
    };

    /// Idle point of supply, phase inverter, preamp load and output valves, iterated to
    /// consistency (computed once, not real-time).
    [[nodiscard]] static const IdlePoint& idleOperatingPoint() noexcept {
        static const IdlePoint p = computeIdle();
        return p;
    }

    /// One valve at idle: anode at vb, screen behind 470 Ohm from the junction vj.
    struct ValveIdle { double ia, is, vs; };
    [[nodiscard]] static ValveIdle idleValve(double vg, double vb, double vj) noexcept {
        double vs = vj - 1.0;
        Law l{};
        for (int it = 0; it < 60; ++it) {
            l = law(vg, vs, vb);
            const double f = (vj - vs) / kScreenEach - l.is;
            const double df = -1.0 / kScreenEach - l.dIsVs;
            const double step = f / df;
            vs = std::clamp(vs - step, 1.0, vj);
            if (std::abs(step) < 1.0e-9) break;
        }
        l = law(vg, vs, vb);
        return {l.ia, l.is, vs};
    }

    /// KT66 currents and slopes at (Vg1, Vg2, Va), exact space current (also used by tests).
    struct Law { double ia = 0, is = 0, dIaVa = 0, dIaVs = 0, dIsVa = 0, dIsVs = 0, dIaVg = 0; };
    [[nodiscard]] static Law law(double vg, double vs, double va, bool table = false) noexcept {
        Law r;
        double ik, dik;
        if (table) Tube::SpaceTable::instance().eval(vg + vs / Tube::kMu, ik, dik);
        else Tube::spaceCurrentExact(vg + vs / Tube::kMu, ik, dik);
        if (!(ik > 0.0)) return r;
        const double k = Tube::kKv, kv2 = k * k, A = 1.0 - Tube::kR0;
        const double rr = std::sqrt(va * va + 0.25);
        const double vp = 0.5 * (va + rr), dvp = vp / rr;
        const double q = vp * vp + kv2 * vs * vs, sq = std::sqrt(q), q32 = q * sq;
        const double kn = vp / sq;
        const double dknVa = kv2 * vs * vs / q32 * dvp;
        const double dknVs = -vp * kv2 * vs / q32;
        const double vl = Tube::kKl * vs;
        const double lin = 1.0 + va / vl;
        const double dlinVa = 1.0 / vl, dlinVs = -va / (vl * vs);
        const double a = A * kn * lin;
        const double daVa = A * (dknVa * lin + kn * dlinVa);
        const double daVs = A * (dknVs * lin + kn * dlinVs);
        const double dikVs = dik / Tube::kMu;
        r.ia = ik * a;
        r.is = ik * (1.0 - A * kn);
        r.dIaVa = ik * daVa;
        r.dIaVs = dikVs * a + ik * daVs;
        r.dIaVg = dik * a;
        r.dIsVa = -ik * A * dknVa;
        r.dIsVs = dikVs * (1.0 - A * kn) - ik * A * dknVs;
        return r;
    }

private:
    /// One sample at the internal rate.
    [[nodiscard]] float step(float vIn, float backEMF) noexcept {
        const float vNfb = nfb_.processSample(prevSecOut_, prevPIReturn_);
        const float vPI = static_cast<float>(rails_.pi);
        const auto drive = phaseInverter_.processSample(vIn, vNfb, vPI);
        prevPIReturn_ = phaseInverter_.getReturnCurrentToNodeF(vNfb);

        const auto loop = transformer_.loopState();
        double lambda = 0.0;
        const double vaa = solvePair(drive.vG1, drive.vG2, rails_.screen, loop, lambda);
        transformer_.commitLoop(lambda, vaa, transformer_.getLowpassState()
                                + transformer_.getLowpassCoeff() * (vaa / transformer_.getTurnsRatio() - transformer_.getLowpassState()));

        stepSupply({0.0, ia_[0] + ia_[1] + is_[0] + is_[1], piCurrent(vPI) + preampLoad_});

        const float vThev = static_cast<float>(transformer_.getLowpassState());
        const float vSec = vThev + kLoadImpedance * backEMF;
        prevSecOut_ = vSec;
        return vSec;
    }

    [[nodiscard]] static double kneeFlux() noexcept {
        return OutputTransformerFluxCore::kneeFromRating(kRatedPower, 70.0, kRatedZ, kLp, 0.01);
    }

    /**
     * Joint solve of the pair: unknowns Vaa (anode to anode) and both screen voltages.
     *   R0 = Vaa - Vprimary(iD),   iD = (ia1 - ia2) / 2,  va1 = vb - Vaa/2,  va2 = vb + Vaa/2
     *   Rk = (vj - vs_k) / 470 - is_k,  vj = (vb / 1k + (vs1 + vs2) / 470) / (1/1k + 2/470)
     */
    double solvePair(double vg1, double vg2, double vb, const OutputTransformerFluxCore::LoopState& loop,
                     double& lambda) noexcept {
        constexpr double gC = 1.0 / kScreenCommon, gE = 1.0 / kScreenEach, den = gC + 2.0 * gE;
        double V = vaa_, s1 = vs_[0], s2 = vs_[1];
        Law l1{}, l2{};
        double vPrim = 0.0, dVdiD = 0.0;
        int it = 0;
        for (; it < 20; ++it) {
            const double va1 = vb - 0.5 * V, va2 = vb + 0.5 * V;
            l1 = law(vg1, s1, va1, true);
            l2 = law(vg2, s2, va2, true);
            const double vj = (vb * gC + (s1 + s2) * gE) / den;
            const double iD = 0.5 * (l1.ia - l2.ia);
            vPrim = OutputTransformerFluxCore::solvePrimary(loop, iD, lambda, dVdiD);
            const double r0 = V - vPrim;
            const double r1 = (vj - s1) * gE - l1.is;
            const double r2 = (vj - s2) * gE - l2.is;
            // Jacobian
            const double dvj = gE / den;
            const double a00 = 1.0 - dVdiD * 0.5 * (-0.5 * l1.dIaVa - 0.5 * l2.dIaVa);
            const double a01 = -dVdiD * 0.5 * l1.dIaVs;
            const double a02 = dVdiD * 0.5 * l2.dIaVs;
            const double a10 = 0.5 * l1.dIsVa;
            const double a11 = (dvj - 1.0) * gE - l1.dIsVs;
            const double a12 = dvj * gE;
            const double a20 = -0.5 * l2.dIsVa;
            const double a21 = dvj * gE;
            const double a22 = (dvj - 1.0) * gE - l2.dIsVs;
            double m[3][4] = {{a00, a01, a02, r0}, {a10, a11, a12, r1}, {a20, a21, a22, r2}};
            bool ok = true;
            for (int c = 0; c < 3 && ok; ++c) {
                int piv = c;
                for (int r = c + 1; r < 3; ++r) if (std::abs(m[r][c]) > std::abs(m[piv][c])) piv = r;
                if (piv != c) for (int q = 0; q < 4; ++q) std::swap(m[c][q], m[piv][q]);
                if (!(std::abs(m[c][c]) > 1e-300)) { ok = false; break; }
                for (int r = c + 1; r < 3; ++r) {
                    const double f = m[r][c] / m[c][c];
                    for (int q = c; q < 4; ++q) m[r][q] -= f * m[c][q];
                }
            }
            if (!ok) break;
            const double d2 = m[2][3] / m[2][2];
            const double d1 = (m[1][3] - m[1][2] * d2) / m[1][1];
            const double d0 = (m[0][3] - m[0][1] * d1 - m[0][2] * d2) / m[0][0];
            if (!std::isfinite(d0) || !std::isfinite(d1) || !std::isfinite(d2)) break;
            V -= std::clamp(d0, -200.0, 200.0);
            s1 = std::clamp(s1 - std::clamp(d1, -50.0, 50.0), 1.0, vb);
            s2 = std::clamp(s2 - std::clamp(d2, -50.0, 50.0), 1.0, vb);
            if (std::abs(d0) < 1.0e-6 && std::abs(d1) < 1.0e-6 && std::abs(d2) < 1.0e-6) { ++it; break; }
        }
        iterations_ = it;
        const double va1 = vb - 0.5 * V, va2 = vb + 0.5 * V;
        l1 = law(vg1, s1, va1, true);
        l2 = law(vg2, s2, va2, true);
        vPrim = OutputTransformerFluxCore::solvePrimary(loop, 0.5 * (l1.ia - l2.ia), lambda, dVdiD);
        vaa_ = vPrim;
        vs_[0] = s1; vs_[1] = s2;
        ia_[0] = l1.ia; ia_[1] = l2.ia;
        is_[0] = l1.is; is_[1] = l2.is;
        va_[0] = va1; va_[1] = va2;
        return vPrim;
    }

    [[nodiscard]] double piCurrent(float vPI) const noexcept {
        return (static_cast<double>(vPI) - phaseInverter_.getVp1()) / 82000.0
             + (static_cast<double>(vPI) - phaseInverter_.getVp2()) / 100000.0;
    }

    static IdlePoint computeIdle() noexcept {
        IdlePoint p;
        const auto sp = supplyParameters();
        p.supply.setParameters(sp);
        p.supply.prepare(48000.0);
        PhaseInverterBritLead pi;
        preamps::BritKT66HeadPreamp pre;
        const double peak = sp.openRms * std::sqrt(2.0);
        double raw = peak - 40.0, node = raw - 10.0, x = node - 60.0;
        auto valveAt = [&](float vg) {
            // both valves equal: vj = node - 1k * 2 is, vs = vj - 470 is
            double vj = node - 5.0;
            ValveIdle v{};
            for (int k = 0; k < 60; ++k) {
                v = idleValve(vg, node, vj);
                const double next = node - kScreenCommon * 2.0 * v.is;
                if (std::abs(next - vj) < 1.0e-9) break;
                vj = next;
            }
            return v;
        };
        for (int round = 0; round < 8; ++round) {
            pi.configureBritEL34(1, p.vBias, static_cast<float>(NFB::dcResistance()), 0.0f, kCoupling);
            pi.computeOperatingPoint(static_cast<float>(x));
            const double iPi = (x - pi.getVp1DC()) / 82000.0 + (x - pi.getVp2DC()) / 100000.0;
            pre.reset(x);
            p.preampCurrent = pre.supplyCurrent();
            auto err = [&](float vg) { return valveAt(vg).ia * node - kIdleDissipation; };
            float b0 = p.vBias, b1 = p.vBias - 1.0f;
            double e0 = err(b0);
            for (int k = 0; k < 40; ++k) {
                const double e1 = err(b1);
                if (std::abs(e1) < 1.0e-6 || e1 == e0) break;
                const float b2 = b1 - static_cast<float>(e1 * (b1 - b0) / (e1 - e0));
                b0 = b1; e0 = e1; b1 = b2;
            }
            p.vBias = b1;
            const ValveIdle v = valveAt(p.vBias);
            p.ia = v.ia; p.is = v.is; p.vScreen = v.vs;
            const BritEL34PowerSupply::Loads loads{0.0, 2.0 * (v.ia + v.is), iPi + p.preampCurrent};
            p.supply.settle(loads, round == 0 ? 3.0 : 1.0);
            double sr = 0, ss = 0, sx = 0;
            constexpr int kPeriod = 960;
            for (int i = 0; i < kPeriod; ++i) {
                const auto r = p.supply.process(loads);
                sr += r.raw; ss += r.screen; sx += r.pi;
            }
            raw = sr / kPeriod; node = ss / kPeriod; x = sx / kPeriod;
        }
        p.rawAverage = raw; p.screenAverage = node; p.piAverage = x;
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

    double sampleRate_ = 48000.0;
    float vBias_ = -45.0f;
    float prevSecOut_ = 0.0f, prevPIReturn_ = 0.0f, prevIn_ = 0.0f;
    int substeps_ = 1;
    double preampLoad_ = 0.0;
    double vaa_ = 0.0;
    double vs_[2]{}, ia_[2]{}, is_[2]{}, va_[2]{};
    int iterations_ = 0;

    PhaseInverterBritLead phaseInverter_;
    NFB nfb_;
    BritEL34PowerSupply supply_;
    BritEL34PowerSupply::Rails rails_{}, railsPrev_{}, railsNext_{};
    BritEL34PowerSupply::Loads loadAcc_{};
    int supplyDiv_ = 1, supplyPhase_ = 0;
    OutputTransformerFluxCore transformer_{kZaa, 8.0f, kLp, kneeFlux()};
};

} // namespace dsp::circuits::poweramps
