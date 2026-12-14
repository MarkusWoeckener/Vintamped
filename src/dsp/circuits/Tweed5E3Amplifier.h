#pragma once
#include "poweramps/OutputTransformerFluxCore.h"
#include "poweramps/Tube6V6GT.h"
#include "poweramps/Tweed1x8PowerSupply.h"
#include "poweramps/Tweed5E3Network.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits {

/**
 * Complete Tweed '57 1x12 electrical path (after the Fender 5E3 factory drawing;
 * values and sources: docs/tweed-5e3-reference.md):
 *
 *  - Input jacks, V1 12AY7 (Normal and Bright triodes on one 820 R || 25u
 *    cathode), the two interacting volume pots, bright cap, tone pot, V2A, the
 *    cathodyne phase inverter V2B and the grid coupling of the output valves:
 *    poweramps::Tweed5E3Network (one nodal network, see there).
 *  - 2x 6V6GT (Tube6V6GT, RCA table fit) on a common cathode resistor
 *    250 R || 25u, screens straight on B+2 (no screen resistors on the drawing),
 *    no negative feedback.
 *  - Output transformer: Hammond 1750E data (drop-in for the original, Fender
 *    part 50246): 8500 CT : 8 ohm, 15 W, < 1 % THD at 70 Hz, primary DCR
 *    150 + 150 ohm, secondary 0.45 ohm, primary inductance 24.0 H. Core
 *    saturation: OutputTransformerFluxCore's iM(lambda) law with the knee from
 *    the rating (as the AB763). Leakage: see kLeakagePrimary.
 *  - Speaker: voice-coil Re/Le of the active cabinet solved with the output
 *    stage; motional back-EMF from the plugin's speaker model (base rate).
 *  - Supply: 5Y3GT, 16u (B+1, OT centre tap) -- 5k -- 16u (B+2, screens) --
 *    22k -- 16u (B+3, preamp and PI), Hammond 290BBX power transformer data
 *    (Tweed1x8PowerSupply with the 5E3 values).
 *
 * Coupling, per sample: the network uses the 6V6 cathode voltage of the
 * previous sample (held by 25 uF); the supply rails use the stage currents of
 * the previous sample (fastest supply time constant 5k x 16u = 80 ms).
 *
 * Output-stage unknowns (Newton, 3x3): anode-to-anode primary voltage, common
 * cathode voltage, speaker current. Each 6V6 anode sits behind its half of the
 * primary copper (solved inside, scalar). Primary winding capacitance and core
 * loss: the Tweed 4x10 estimates (docs/tweed-ot-parasitics.md: 500 pF per half,
 * i.e. 250 pF anode to anode; core loss 25 x Zaa), needed so that the
 * magnetising and leakage currents have a path when both valves cut off.
 *
 * Not modelled: heater hum, 5Y3 warm-up, standby, grid-current law beyond the
 * project's square law, the extra speaker jack.
 */
class Tweed5E3Amplifier {
public:
    using Supply = poweramps::Tweed1x8PowerSupply;
    using Network = poweramps::Tweed5E3Network;
    using T6 = poweramps::Tube6V6GT;

    static constexpr double kRk = 250.0, kCk = 25.0e-6;
    static constexpr double kPrimaryImpedance = 8500.0, kSecondaryImpedance = 8.0;
    static constexpr double kPrimaryInductance = 24.0;            // H, 1 kHz 1 V (Blue-Brown)
    static constexpr double kCopperHalf = 150.0, kSecondaryDCR = 0.45;
    /**
     * Leakage inductance referred to the full primary. The 1750E sheet prints
     * 469.2 mH (1 kHz, 1 V, secondary shorted), but its own measured response
     * (Rs = 8.5k, 8 ohm load) is flat within 0.1 dB to beyond 7 kHz with a few
     * degrees of phase lag there, which needs about 20-50 mH (469 mH would give
     * -3 dB at 5.8 kHz). 46.92 mH, the printed digits with the decimal point
     * one place left, matches the plotted curve and is used.
     */
    static constexpr double kLeakagePrimary = 46.92e-3;
    static constexpr double kPrimaryCapacitance = 250.0e-12;      // anode to anode
    static constexpr double kCoreLoss = 25.0 * kPrimaryImpedance;  // anode to anode
    static constexpr double kRatedPower = 15.0, kRatedFrequency = 70.0, kRatedDistortion = 0.01;

    static double coreKneeFluxLinkage() noexcept {
        static const double knee = poweramps::OutputTransformerFluxCore::kneeFromRating(
            kRatedPower, kRatedFrequency, kPrimaryImpedance, kPrimaryInductance, kRatedDistortion);
        return knee;
    }
    static double turnsRatio() noexcept { return std::sqrt(kPrimaryImpedance / kSecondaryImpedance); }

    /// Hammond 290BBX (rated at 120 V): 710 V CT at 115 mA, no-load 759.9 V, HV DCR
    /// 204.4 ohm, primary 3.49 ohm (reflected to one half: 3.49 (380/120)^2 = 35 ohm).
    /// Mains 110 V: "Power Supply 110 volts" on the original 5E3 tube chart.
    static Supply::Parameters supplyParameters() noexcept {
        Supply::Parameters p;
        p.mainsRms = 110.0; p.referenceMainsRms = 120.0; p.mainsHz = 60.0;
        p.highVoltageRms = 0.5 * 759.9;
        p.windingResistance = 0.5 * 204.4 + 3.49 * (0.5 * 759.9 / 120.0) * (0.5 * 759.9 / 120.0);
        p.reservoir = 16.0e-6; p.screenCap = 16.0e-6; p.preampCap = 16.0e-6;
        p.r12 = 5000.0; p.r23 = 22000.0;
        return p;
    }

    Tweed5E3Amplifier() noexcept {
        knee_ = coreKneeFluxLinkage();
        n_ = turnsRatio();
        supply_.setParameters(supplyParameters());
    }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        supply_.prepare(rate_);
        net_.prepare(rate_);
        reset();
    }

    // Original controls
    void setBrightVolume(float v) noexcept { net_.setBrightVolume(v); }
    void setNormalVolume(float v) noexcept { net_.setNormalVolume(v); }
    void setTone(float v) noexcept { net_.setTone(v); }
    void setInputJack(int jack) noexcept { net_.setInputJack(jack); }
    void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(re, 0.1); le_ = std::max(le, 0.0); }

    /// DC operating point at the settled supply, states set to it.
    void reset() noexcept {
        Supply::Rails rails{370.0, 318.0, 247.0};
        double vk = 20.0, phase = 0.0;
        Supply::Loads loads{0.075, 0.006, 3.6e-3};
        for (int pass = 0; pass < 4; ++pass) {
            net_.resetToOperatingPoint(rails.preamp, vk);
            const auto& o = net_.last();
            vk = solveDc(o, rails, vk);
            loads = {ia1_ + ia2_, ig21_ + ig22_, o.supplyCurrent};
            supply_.reset(rails, phase);
            const int steps = static_cast<int>(rate_ * (pass == 0 ? 1.5 : 0.5));
            const int avgFrom = steps - static_cast<int>(rate_ / 60.0);
            double sum[3] = {0, 0, 0};
            for (int k = 0; k < steps; ++k) {
                const auto r = supply_.processSample(loads);
                if (k >= avgFrom) { sum[0] += r.plate; sum[1] += r.screen; sum[2] += r.preamp; }
            }
            const double cnt = static_cast<double>(steps - avgFrom);
            phase = supply_.getMainsPhase();
            rails = {sum[0] / cnt, sum[1] / cnt, sum[2] / cnt};
        }
        idleRails_ = rails;
        rails_ = supply_.getRails();
        net_.resetToOperatingPoint(rails_.preamp, vk);
        vk = solveDc(net_.last(), rails_, vk);
        net_.resetToOperatingPoint(rails_.preamp, vk);
        vk_ = vk; vkCap_ = vk; ikCap_ = 0.0;
        vaa_ = 0.0; lam_ = 0.0; iCw_ = 0.0; is_ = 0.0; secondary_ = 0.0;
        quiescentPlate_ = 0.5 * (ia1_ + ia2_);
        quiescentScreen_ = 0.5 * (ig21_ + ig22_);
        lastLoads_ = {ia1_ + ia2_, ig21_ + ig22_, net_.last().supplyCurrent};
        failures_ = 0;
    }

    /**
     * @param input   input-jack voltage (V, after the plugin's input coupling)
     * @param backEMF speaker motional EMF (V) from the plugin's speaker model
     * @return speaker terminal voltage (V)
     */
    float processSample(float input, float backEMF) noexcept {
        rails_ = supply_.processSample(lastLoads_);
        const auto& o = net_.process(static_cast<double>(input), rails_.preamp, vk_);
        solveOutput(o, static_cast<double>(backEMF));
        lastLoads_ = {ia1_ + ia2_, ig21_ + ig22_, o.supplyCurrent};
        return static_cast<float>(secondary_);
    }

    // Diagnostics
    const Network& getNetwork() const noexcept { return net_; }
    const Supply& getSupply() const noexcept { return supply_; }
    const Supply::Rails& getRails() const noexcept { return rails_; }
    const Supply::Rails& getIdleRails() const noexcept { return idleRails_; }
    double getCathodeVoltage() const noexcept { return vk_; }
    double getPlateCurrent(int side) const noexcept { return side == 0 ? ia1_ : ia2_; }
    double getScreenCurrent(int side) const noexcept { return side == 0 ? ig21_ : ig22_; }
    double getPlateVoltage(int side) const noexcept { return side == 0 ? va1_ : va2_; }
    double getQuiescentPlateCurrent() const noexcept { return quiescentPlate_; }
    double getQuiescentScreenCurrent() const noexcept { return quiescentScreen_; }
    double getPrimaryVoltage() const noexcept { return vaa_; }
    double getFluxLinkage() const noexcept { return lam_; }
    double getKneeFluxLinkage() const noexcept { return knee_; }
    double getSpeakerCurrent() const noexcept { return is_; }
    double getSecondary() const noexcept { return secondary_; }
    unsigned getFailures() const noexcept { return failures_; }
    int getIterations() const noexcept { return iterations_; }

private:
    struct Valve { double ia = 0, ig2 = 0, va = 0, dIaE = 0, dIaB = 0, dIsE = 0, dIsB = 0; };

    /// One 6V6 behind its half of the primary copper: va = vBase - Rcu*ia (relative to the cathode).
    static Valve valve(double vgk, double vsk, double vBase, double guess) noexcept {
        Valve r;
        double ik, dik;
        T6::SpaceTable::instance().eval(vgk + vsk / T6::kMu, ik, dik);
        if (!(ik > 0.0)) { r.va = vBase; return r; }
        double ia = std::max(guess, 0.0), a = 0.0, da = 0.0, den = 1.0;
        for (int it = 0; it < 30; ++it) {
            T6::anodeFactor(vBase - kCopperHalf * ia, vsk, a, da);
            den = 1.0 + kCopperHalf * ik * da;
            const double step = (ia - ik * a) / den;
            ia -= step;
            if (ia < 0.0) ia = 0.0;
            if (std::abs(step) < 1.0e-10) break;
        }
        r.ia = ia;
        r.va = vBase - kCopperHalf * ia;
        const double lin = 1.0 + r.va / (T6::kKl * vsk);
        r.ig2 = ik - ia / lin;
        r.dIaE = dik * a / den;
        r.dIaB = ik * da / den;
        r.dIsE = dik - r.dIaE / lin;
        r.dIsB = -r.dIaB / lin;
        return r;
    }

    double solveDc(const Network::Output& o, const Supply::Rails& rails, double vk) noexcept {
        const double ig = o.gridCurrent1 + o.gridCurrent2;
        const double kE = 1.0 + 1.0 / T6::kMu;
        Valve a{}, b{};
        for (int it = 0; it < 80; ++it) {
            a = valve(o.gridPin1 - vk, rails.screen - vk, rails.plate - vk, a.ia);
            b = valve(o.gridPin2 - vk, rails.screen - vk, rails.plate - vk, b.ia);
            const double f = a.ia + a.ig2 + b.ia + b.ig2 + ig - vk / kRk;
            const double df = -(a.dIaE + a.dIsE + b.dIaE + b.dIsE) * kE - (a.dIaB + a.dIsB + b.dIaB + b.dIsB) - 1.0 / kRk;
            const double step = std::clamp(f / df, -5.0, 5.0);
            vk -= step;
            if (std::abs(step) < 1.0e-10) break;
        }
        ia1_ = a.ia; ia2_ = b.ia; ig21_ = a.ig2; ig22_ = b.ig2; va1_ = a.va + vk; va2_ = b.va + vk;
        return vk;
    }

    void solveOutput(const Network::Output& o, double emf) noexcept {
        const double fs = rate_;
        const double B1 = rails_.plate, B2 = rails_.screen;
        const double kE = 1.0 + 1.0 / T6::kMu;
        const double gL = 2.0 * fs, hL = lam_ + vaa_ / gL;          // lambda = hL + vaa / gL
        const double gCw = 2.0 * fs * kPrimaryCapacitance, jCw = gCw * vaa_ + iCw_;
        const double gC = 2.0 * fs * kCk, jCk = gC * vkCap_ + ikCap_;
        const double gCore = 1.0 / kCoreLoss;
        const double lks = kLeakagePrimary / (n_ * n_);
        const double zl = kSecondaryDCR + re_ + (lks + le_) * fs;     // backward Euler series L
        const double hl = (lks + le_) * fs * is_;
        const double igSum = o.gridCurrent1 + o.gridCurrent2;
        double x[3] = {vaa_, vk_, is_};
        Valve a{}, b{};
        double ga = ia1_, gb = ia2_;
        bool ok = false;
        int it = 0;
        for (; it < 40; ++it) {
            const double vaa = x[0], vk = x[1], is = x[2];
            a = valve(o.gridPin1 - vk, B2 - vk, B1 - 0.5 * vaa - vk, ga);
            b = valve(o.gridPin2 - vk, B2 - vk, B1 + 0.5 * vaa - vk, gb);
            ga = a.ia; gb = b.ia;
            const double lam = hL + vaa / gL;
            const double x8 = poweramps::OutputTransformerFluxCore::pow8(lam / knee_);
            const double iM = lam * (1.0 + x8) / kPrimaryInductance;
            const double diM = (1.0 + 9.0 * x8) / kPrimaryInductance / gL;
            double F[3], J[3][3];
            F[0] = 0.5 * (a.ia - b.ia) - iM - (gCw * vaa - jCw) - gCore * vaa - is / n_;
            F[1] = a.ia + a.ig2 + b.ia + b.ig2 + igSum - vk / kRk - (gC * vk - jCk);
            F[2] = vaa / n_ - zl * is + hl - emf;
            // d/dvaa: vBase1 -= vaa/2, vBase2 += vaa/2; d/dvk: E -= kE, vBase -= 1.
            const double a1v = -0.5 * a.dIaB, b1v = 0.5 * b.dIaB;
            const double a1k = -kE * a.dIaE - a.dIaB, b1k = -kE * b.dIaE - b.dIaB;
            const double s1v = -0.5 * a.dIsB, s2v = 0.5 * b.dIsB;
            const double s1k = -kE * a.dIsE - a.dIsB, s2k = -kE * b.dIsE - b.dIsB;
            J[0][0] = 0.5 * (a1v - b1v) - diM - gCw - gCore; J[0][1] = 0.5 * (a1k - b1k); J[0][2] = -1.0 / n_;
            J[1][0] = a1v + s1v + b1v + s2v; J[1][1] = a1k + s1k + b1k + s2k - 1.0 / kRk - gC; J[1][2] = 0.0;
            J[2][0] = 1.0 / n_; J[2][1] = 0.0; J[2][2] = -zl;
            double d[3];
            if (!solve3(J, F, d)) break;
            d[0] = std::clamp(d[0], -60.0, 60.0);
            d[1] = std::clamp(d[1], -5.0, 5.0);
            x[0] -= d[0]; x[1] -= d[1]; x[2] -= d[2];
            if (std::abs(d[0]) < 1.0e-7 && std::abs(d[1]) < 1.0e-8 && std::abs(d[2]) < 1.0e-9) { ok = true; break; }
        }
        iterations_ = it + 1;
        if (!ok) ++failures_;
        const double vaa = x[0], vk = x[1], is = x[2];
        // Commit (states at the solution; the valves were evaluated at the previous iterate,
        // within the tolerance above).
        lam_ = hL + vaa / gL;
        iCw_ = gCw * vaa - jCw;
        ikCap_ = gC * vk - jCk;
        vkCap_ = vk;
        secondary_ = re_ * is + le_ * fs * (is - is_) + emf;
        vaa_ = vaa; vk_ = vk; is_ = is;
        ia1_ = a.ia; ia2_ = b.ia; ig21_ = a.ig2; ig22_ = b.ig2;
        va1_ = a.va + vk; va2_ = b.va + vk;
    }

    static bool solve3(double J[3][3], const double F[3], double d[3]) noexcept {
        double A[3][4];
        for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) A[r][c] = J[r][c]; A[r][3] = F[r]; }
        for (int c = 0; c < 3; ++c) {
            int p = c; for (int r = c + 1; r < 3; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            if (!(std::abs(A[p][c]) > 1.0e-300)) return false;
            if (p != c) for (int k = 0; k < 4; ++k) std::swap(A[c][k], A[p][k]);
            for (int r = c + 1; r < 3; ++r) { const double f = A[r][c] / A[c][c]; for (int k = c; k < 4; ++k) A[r][k] -= f * A[c][k]; }
        }
        for (int r = 2; r >= 0; --r) { double s = A[r][3]; for (int k = r + 1; k < 3; ++k) s -= A[r][k] * d[k]; d[r] = s / A[r][r]; }
        return true;
    }

    double rate_ = 192000.0;
    double knee_ = 1.0, n_ = 32.6;
    Network net_;
    Supply supply_;
    Supply::Rails rails_{370.0, 318.0, 247.0}, idleRails_{370.0, 318.0, 247.0};
    Supply::Loads lastLoads_{};
    double re_ = 6.05, le_ = 0.5e-3;
    double vk_ = 20.0, vkCap_ = 20.0, ikCap_ = 0.0;
    double vaa_ = 0.0, lam_ = 0.0, iCw_ = 0.0, is_ = 0.0, secondary_ = 0.0;
    double ia1_ = 0.04, ia2_ = 0.04, ig21_ = 0.003, ig22_ = 0.003, va1_ = 350.0, va2_ = 350.0;
    double quiescentPlate_ = 0.0, quiescentScreen_ = 0.0;
    unsigned failures_ = 0;
    int iterations_ = 0;
};

} // namespace dsp::circuits
