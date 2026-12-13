#pragma once
#include "poweramps/OutputTransformerFluxCore.h"
#include "poweramps/Tube6V6GT.h"
#include "poweramps/Tweed1x8PowerSupply.h"
#include "pedals/PotTaper.h"
#include "wdf/DataSheet12AX7Table.h"
#include "wdf/TriodeTableC1.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits {

/**
 * Complete Tweed '58 1x8 electrical path (after the Fender 5F1 schematic;
 * values and sources: docs/tweed-1x8-reference.md):
 *
 *   input jacks (68k/68k, 1M) -> V1a 12AX7 (100k plate, 1.5k cathode, not
 *   bypassed) -> 22n -> VOLUME 1M audio -> V1b (100k plate, 1.5k cathode with
 *   the 22k speaker feedback) -> 22n -> 6V6GT grid (220k leak), cathode
 *   470R || 25u, screen on B+2 -> single-ended output transformer (Hammond
 *   1750C data, 8k : 3.2 ohm, DC pre-magnetised core) -> speaker voice coil.
 *   Supply: Tweed1x8PowerSupply (5Y3GT, 16u, 10k, 8u, 22k, 8u).
 *
 * The whole signal path is one nodal network solved per sample by Newton
 * (12 unknowns: V1a grid/cathode/plate, volume pot top and wiper, V1b
 * cathode/plate, 6V6 grid/cathode/plate, core flux linkage and speaker
 * current), so the speaker feedback and the output-stage load have no unit
 * delay. Capacitors and core flux use trapezoidal companions; the series
 * inductances of the secondary loop (leakage + voice coil) use backward Euler.
 * The supply rails use the stage currents of the previous sample (one sample
 * at 192 kHz is 5.2 us; the fastest supply time constant 22k x 8u is 176 ms).
 *
 * Output transformer: the 6V6 plate current flows through the whole primary,
 * so the quiescent current (about 40 mA) pre-magnetises the core. The
 * magnetising branch is OutputTransformerFluxCore's iM(lambda) law around a
 * DC flux; its knee follows from the replacement's rating (5 W, < 1 % THD at
 * 70 Hz, 50 mA DC) via kneeFromRatingWithDC. Saturation is therefore
 * asymmetric (even harmonics) and sets in on the high-current half-wave.
 *
 * Speaker: voice-coil resistance and inductance (from the active cabinet's
 * speaker parameters) inside the solve; the motional back-EMF comes from the
 * plugin's speaker model at the base rate, as for the other amps.
 *
 * Not modelled: winding and stray capacitances, heater hum, grid current law
 * beyond the project's generic square law (1 mA at 1 V), 5Y3 filament warm-up.
 */
class Tweed1x8Amplifier {
public:
    using Supply = poweramps::Tweed1x8PowerSupply;
    // Circuit values (5F1 schematic, docs/tweed-1x8-reference.md)
    static constexpr double kRa = 100.0e3, kRk = 1.5e3, kCc = 0.022e-6, kPot = 1.0e6;
    static constexpr double kRfb = 22.0e3, kRg3 = 220.0e3, kRk3 = 470.0, kCk3 = 25.0e-6;
    static constexpr double kCgk = 1.6e-12, kCgp = 1.7e-12;   // 12AX7 per section (RCA)
    static constexpr double kGridR0 = 1000.0;
    static constexpr double kMaxStep = 20.0;                   // V per Newton step                  // Ig = v^2 / R0 (project grid law)
    // Output transformer: Hammond 1750C (drop-in replacement for the 5F1 OT), 8k tap.
    static constexpr double kPrimaryImpedance = 8000.0, kSecondaryImpedance = 3.2;
    static constexpr double kPrimaryInductance = 20.42;   // H at 1 kHz, 1 V (8k winding)
    static constexpr double kPrimaryDCR = 255.84, kSecondaryDCR = 0.295;
    static constexpr double kLeakagePrimary = 74.48e-3;   // H, referred to the primary
    // Primary winding capacitance: not on the data sheet; same estimate as the Tweed
    // 4x10 transformer (500 pF, docs/tweed-ot-parasitics.md). Without it the pentode
    // (a current source) feeds only inductive branches at cut-off and the flyback
    // voltage is unbounded.
    static constexpr double kPrimaryCapacitance = 500.0e-12;
    static constexpr double kRatedPower = 5.0, kRatedFrequency = 70.0, kRatedDistortion = 0.01, kRatedDC = 0.050;

    static double coreKneeFluxLinkage() noexcept {
        static const double knee = poweramps::OutputTransformerFluxCore::kneeFromRatingWithDC(
            kRatedPower, kRatedFrequency, kPrimaryImpedance, kPrimaryInductance, kRatedDistortion, kRatedDC);
        return knee;
    }
    static constexpr double turnsRatio() noexcept { return 50.0; }   // sqrt(8000 / 3.2)

    Tweed1x8Amplifier() noexcept : triode_(&wdf::TriodeTableC1::shared(wdf::data_sheet_12ax7::table)) {
        knee_ = coreKneeFluxLinkage();
        setVolume(0.5f);
    }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        supply_.prepare(rate_);
        reset();
    }

    void setVolume(float v) noexcept {
        volume_ = std::clamp(v, 0.0f, 1.0f);
        const double a = pedals::taper::audio(volume_);
        rPotTop_ = std::max((1.0 - a) * kPot, 10.0);
        rPotBottom_ = std::max(a * kPot, 10.0);
    }
    float getVolume() const noexcept { return volume_; }
    /// Series resistance from the input jack network to the V1a grid (34k: both 68k in parallel at INPUT 1).
    void setInputStopper(double r) noexcept { rs_ = std::max(r, 1.0); }
    void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(re, 0.1); le_ = std::max(le, 0.0); }

    /// DC operating point at the supply's settled rails, then states set to it.
    void reset() noexcept {
        Supply::Rails rails{360.0, 325.0, 250.0};
        double phase = 0.0;
        x_ = {};
        x_[kP1] = 150.0; x_[kK1] = 1.2; x_[kP2] = 150.0; x_[kK2] = 1.2; x_[kK3] = 20.0;
        x_[kVp] = kPrimaryInductance * 0.04;
        for (int pass = 0; pass < 4; ++pass) {
            rails_ = rails;
            emf_ = 0.0;
            solve(0.0, true);
            const Supply::Loads loads = stageLoads();
            supply_.reset(rails, phase);
            const int steps = static_cast<int>(rate_ * (pass == 0 ? 1.5 : 0.5));
            double sum[3] = {0, 0, 0};
            const int avgFrom = steps - static_cast<int>(rate_ / 60.0);
            for (int n = 0; n < steps; ++n) {
                const auto r = supply_.processSample(loads);
                if (n >= avgFrom) { sum[0] += r.plate; sum[1] += r.screen; sum[2] += r.preamp; }
            }
            const double cnt = static_cast<double>(steps - avgFrom);
            phase = supply_.getMainsPhase();
            rails = {sum[0] / cnt, sum[1] / cnt, sum[2] / cnt};
        }
        idleRails_ = rails;
        rails_ = supply_.getRails();
        solve(0.0, true);
        // Capacitor and flux states at the DC point.
        vC1_ = x_[kP1] - x_[kT]; hC1_ = 0; iC1_ = 0;
        vGk_ = x_[kW] - x_[kK2]; iGk_ = 0;
        vGp_ = x_[kW] - x_[kP2]; iGp_ = 0;
        vC2_ = x_[kP2] - x_[kG3]; iC2_ = 0;
        vCk_ = x_[kK3]; iCk_ = 0;
        lamPrev_ = x_[kVp]; x_[kVp] = 0.0; vPrimPrev_ = 0.0; isPrev_ = 0.0; iCw_ = 0.0;
        quiescentPlate_ = ia3_;
        quiescentScreen_ = ig23_;
        lastLoads_ = stageLoads();
        failures_ = 0;
        secondary_ = 0.0;
    }

    /**
     * @param input   V1a grid source voltage (after the plugin's input coupling).
     * @param backEMF speaker motional EMF (V) from the plugin's speaker model.
     * @return speaker terminal voltage (V).
     */
    float processSample(float input, float backEMF) noexcept {
        rails_ = supply_.processSample(lastLoads_);
        emf_ = static_cast<double>(backEMF);
        solve(static_cast<double>(input), false);
        commit();
        lastLoads_ = stageLoads();
        return static_cast<float>(secondary_);
    }

    // Diagnostics
    const Supply& getSupply() const noexcept { return supply_; }
    Supply& getSupplyMutable() noexcept { return supply_; }
    const Supply::Rails& getIdleRails() const noexcept { return idleRails_; }
    const Supply::Rails& getRails() const noexcept { return rails_; }
    double getPlateCurrent() const noexcept { return ia3_; }
    double getScreenCurrent() const noexcept { return ig23_; }
    double getQuiescentPlateCurrent() const noexcept { return quiescentPlate_; }
    double getQuiescentScreenCurrent() const noexcept { return quiescentScreen_; }
    double getPowerCathode() const noexcept { return x_[kK3]; }
    double getPowerPlate() const noexcept { return va_; }
    double getV1aPlate() const noexcept { return x_[kP1]; }
    double getV1aCathode() const noexcept { return x_[kK1]; }
    double getV1bPlate() const noexcept { return x_[kP2]; }
    double getV1bCathode() const noexcept { return x_[kK2]; }
    double getFluxLinkage() const noexcept { return lamPrev_; }
    double getKneeFluxLinkage() const noexcept { return knee_; }
    double getSpeakerCurrent() const noexcept { return x_[kIs]; }
    double getPrimaryVoltage() const noexcept { return vPrimPrev_; }
    double getSecondary() const noexcept { return secondary_; }
    unsigned getFailures() const noexcept { return failures_; }
    int getIterations() const noexcept { return iterations_; }
    double magnetisingCurrent(double l) const noexcept {
        const double x8 = poweramps::OutputTransformerFluxCore::pow8(l / knee_);
        return l * (1.0 + x8) / kPrimaryInductance;
    }

private:
    enum : int { kG1 = 0, kK1, kP1, kT, kW, kK2, kP2, kG3, kK3, kVp, kIs, kN };
    using Vec = std::array<double, kN>;

    double rate_ = 192000.0;
    const wdf::TriodeTableC1* triode_;
    Supply supply_;
    Supply::Rails rails_{360.0, 325.0, 250.0}, idleRails_{360.0, 325.0, 250.0};
    Supply::Loads lastLoads_{};
    float volume_ = 0.5f;
    double rPotTop_ = 5.0e5, rPotBottom_ = 5.0e5, rs_ = 34.0e3;
    double re_ = 3.0, le_ = 0.21e-3, emf_ = 0.0, knee_ = 1.0;
    Vec x_{};
    // States: capacitor voltages/currents (trapezoidal), flux, speaker current.
    double vC1_ = 0, iC1_ = 0, hC1_ = 0, vGk_ = 0, iGk_ = 0, vGp_ = 0, iGp_ = 0, vC2_ = 0, iC2_ = 0, vCk_ = 0, iCk_ = 0;
    double lamPrev_ = 0, vPrimPrev_ = 0, isPrev_ = 0, iCw_ = 0;
    // Results of the last solve.
    double ia1_ = 0, ia2_ = 0, ia3_ = 0.04, ig23_ = 0.003, va_ = 340.0, secondary_ = 0, quiescentPlate_ = 0, quiescentScreen_ = 0;
    unsigned failures_ = 0;
    int iterations_ = 0;

    static inline void grid(double v, double& i, double& g) noexcept {
        if (v > 0.0) { i = v * v / kGridR0; g = 2.0 * v / kGridR0; } else { i = 0.0; g = 0.0; }
    }

    Supply::Loads stageLoads() const noexcept {
        return {ia3_, ig23_, (rails_.preamp - x_[kP1]) / kRa + (rails_.preamp - x_[kP2]) / kRa};
    }

    // Newton solve of the 12-node network. dc = true: capacitors open,
    // inductances shorted (operating point).
    void solve(double vin, bool dc) noexcept {
        using T6 = poweramps::Tube6V6GT;
        const double fs = rate_;
        const double gC = dc ? 0.0 : 2.0 * fs * kCc;
        const double gGk = dc ? 0.0 : 2.0 * fs * kCgk, gGp = dc ? 0.0 : 2.0 * fs * kCgp;
        const double gCk = dc ? 0.0 : 2.0 * fs * kCk3;
        const double hC1 = dc ? 0.0 : gC * vC1_ + iC1_;
        const double hGk = dc ? 0.0 : gGk * vGk_ + iGk_, hGp = dc ? 0.0 : gGp * vGp_ + iGp_;
        const double hC2 = dc ? 0.0 : gC * vC2_ + iC2_;
        const double hCk = dc ? 0.0 : gCk * vCk_ + iCk_;
        // Unknown kVp: the primary voltage (AC; lambda = (vp + hL) / gL by the
        // trapezoidal rule) or the flux linkage itself (DC, vp = 0).
        const double gL = 2.0 * fs;
        const double hL = gL * lamPrev_ + vPrimPrev_;
        const double dVpdx = dc ? 0.0 : 1.0, dLdx = dc ? 1.0 : 1.0 / gL;
        const double gCw = dc ? 0.0 : 2.0 * fs * kPrimaryCapacitance;
        const double vPrimPrevDc = dc ? 0.0 : vPrimPrev_, iCwPrev = dc ? 0.0 : iCw_;
        const double n = turnsRatio();
        const double lk = kLeakagePrimary / (n * n);
        const double lfs = dc ? 0.0 : (le_ + lk) * fs, lefs = dc ? 0.0 : le_ * fs;
        const double zs = re_ + lefs;                               // dvs/dis
        const double vsBase = emf_ - lefs * (dc ? 0.0 : isPrev_);   // vs = zs*is + vsBase
        const double lkfs = dc ? 0.0 : lk * fs;
        const double iPrevL = dc ? 0.0 : isPrev_;
        const double B1 = rails_.plate, B2 = rails_.screen, B3 = rails_.preamp;
        const double invMu = 1.0 / T6::kMu;
        const double gpa = 1.0 / rPotTop_, gpb = 1.0 / rPotBottom_;
        constexpr double gRa = 1.0 / kRa, gRk = 1.0 / kRk, gFb = 1.0 / kRfb;

        double iaGuess = ia3_, vaOut = va_, ia3Out = ia3_, is3Out = ig23_;
        // Residual F(x) and its Jacobian.
        auto residual = [&](const Vec& x, double (&F)[kN], double (&J)[kN][kN]) noexcept {
            // V1a
            double ia1, gm1, gp1, ig1, dg1;
            triode_->eval(x[kG1] - x[kK1], x[kP1] - x[kK1], ia1, gm1, gp1);
            grid(x[kG1] - x[kK1], ig1, dg1);
            // V1b
            double ia2, gm2, gp2, ig2, dg2;
            triode_->eval(x[kW] - x[kK2], x[kP2] - x[kK2], ia2, gm2, gp2);
            grid(x[kW] - x[kK2], ig2, dg2);
            double ig3, dg3;
            grid(x[kG3] - x[kK3], ig3, dg3);
            // Core
            const double l = dc ? x[kVp] : (x[kVp] + hL) / gL;
            const double x8 = poweramps::OutputTransformerFluxCore::pow8(l / knee_);
            const double iM = l * (1.0 + x8) / kPrimaryInductance, diM = (1.0 + 9.0 * x8) / kPrimaryInductance;
            const double vprim = dc ? 0.0 : x[kVp];
            const double iCw = gCw * (vprim - vPrimPrevDc) - iCwPrev;
            // 6V6: the anode sits behind the primary copper, va = B1 - vprim - Rcu*ia.
            // The anode equation is solved inside (scalar, monotone), so the
            // outer Newton sees the smooth loaded characteristic ia(E, vBase)
            // instead of the steep anode knee.
            const double vsk = B2 - x[kK3];
            double ik, dik;
            T6::SpaceTable::instance().eval((x[kG3] - x[kK3]) + vsk * invMu, ik, dik);
            const double vBase = B1 - vprim - x[kK3];   // relative to the cathode
            double ia3 = std::max(iaGuess, 0.0), a = 0.0, da = 0.0, den = 1.0;
            if (ik > 0.0) {
                for (int k = 0; k < 40; ++k) {
                    T6::anodeFactor(vBase - kPrimaryDCR * ia3, vsk, a, da);
                    den = 1.0 + kPrimaryDCR * ik * da;
                    const double step = (ia3 - ik * a) / den;
                    ia3 -= step;
                    if (ia3 < 0.0) ia3 = 0.0;
                    if (std::abs(step) < 1.0e-12) break;
                }
            } else {
                ia3 = 0.0;
                T6::anodeFactor(vBase, vsk, a, da);
                den = 1.0;
            }
            iaGuess = ia3;
            const double vak = vBase - kPrimaryDCR * ia3;
            vaOut = vak + x[kK3];
            // Screen: ig2 = ik (1 - b(va)), b = (1-r0) kn(va)
            double bkn, bdkn;
            {
                const double kvb = T6::kKv * vsk;
                const double r = std::sqrt(vak * vak + 0.25);
                const double vp = 0.5 * (vak + r), dvp = 0.5 * (1.0 + vak / r);
                const double q = vp * vp + kvb * kvb, sq = std::sqrt(q);
                bkn = (1.0 - T6::kR0) * vp / sq;
                bdkn = (1.0 - T6::kR0) * kvb * kvb / (q * sq) * dvp;
            }
            const double is3 = ik * (1.0 - bkn);
            // ia3 derivatives: dI/dE = dik a / den, dI/dvBase = ik da / den
            const double dIdE = dik * a / den, dIdB = ik * da / den;
            // dE/dg3 = 1, dE/dk3 = -(1 + 1/mu); dvBase/dk3 = -1, dvBase/dx = -dVpdx
            const double diaG = dIdE, diaK = -dIdE * (1.0 + invMu) - dIdB, diaL = -dIdB * dVpdx;
            // va = vBase - R ia: dvak/dX
            const double dvaG = -kPrimaryDCR * diaG, dvaK = -1.0 - kPrimaryDCR * diaK + 1.0, dvaL = -dVpdx - kPrimaryDCR * diaL;
            // (vak = va - vk3; d(vak)/dk3 = dvBase/dk3 - R dia/dk3 = -1 - R diaK)
            const double dvakK = -1.0 - kPrimaryDCR * diaK;
            (void)dvaK;
            const double disG = dik * (1.0 - bkn) - ik * bdkn * dvaG;
            const double disK = -dik * (1.0 - bkn) * (1.0 + invMu) - ik * bdkn * dvakK;
            const double disL = -ik * bdkn * dvaL;
            const double vs = zs * x[kIs] + vsBase;
            const double ifb = (vs - x[kK2]) * gFb;
            const double iC1 = gC * (x[kP1] - x[kT]) - hC1;
            const double iGk = gGk * (x[kW] - x[kK2]) - hGk;
            const double iGp = gGp * (x[kW] - x[kP2]) - hGp;
            const double iC2 = gC * (x[kP2] - x[kG3]) - hC2;
            const double iCk = gCk * x[kK3] - hCk;

            F[kG1] = (vin - x[kG1]) / rs_ - ig1;
            J[kG1][kG1] = -1.0 / rs_ - dg1; J[kG1][kK1] = dg1;

            F[kK1] = ia1 + ig1 - x[kK1] * gRk;
            J[kK1][kG1] = gm1 + dg1; J[kK1][kK1] = -gm1 - gp1 - dg1 - gRk; J[kK1][kP1] = gp1;

            F[kP1] = (B3 - x[kP1]) * gRa - ia1 - iC1;
            J[kP1][kP1] = -gRa - gp1 - gC; J[kP1][kG1] = -gm1; J[kP1][kK1] = gm1 + gp1; J[kP1][kT] = gC;

            F[kT] = iC1 - (x[kT] - x[kW]) * gpa;
            J[kT][kP1] = gC; J[kT][kT] = -gC - gpa; J[kT][kW] = gpa;

            F[kW] = (x[kT] - x[kW]) * gpa - x[kW] * gpb - ig2 - iGk - iGp;
            J[kW][kT] = gpa; J[kW][kW] = -gpa - gpb - dg2 - gGk - gGp; J[kW][kK2] = dg2 + gGk; J[kW][kP2] = gGp;

            F[kK2] = ia2 + ig2 + iGk + ifb - x[kK2] * gRk;
            J[kK2][kW] = gm2 + dg2 + gGk; J[kK2][kK2] = -gm2 - gp2 - dg2 - gGk - gFb - gRk;
            J[kK2][kP2] = gp2; J[kK2][kIs] = zs * gFb;

            F[kP2] = (B3 - x[kP2]) * gRa - ia2 + iGp - iC2;
            J[kP2][kP2] = -gRa - gp2 - gGp - gC; J[kP2][kW] = -gm2 + gGp; J[kP2][kK2] = gm2 + gp2; J[kP2][kG3] = gC;

            F[kG3] = iC2 - x[kG3] / kRg3 - ig3;
            J[kG3][kP2] = gC; J[kG3][kG3] = -gC - 1.0 / kRg3 - dg3; J[kG3][kK3] = dg3;

            F[kK3] = ia3 + is3 + ig3 - x[kK3] / kRk3 - iCk;
            J[kK3][kG3] = diaG + disG + dg3; J[kK3][kK3] = diaK + disK - dg3 - 1.0 / kRk3 - gCk;
            J[kK3][kVp] = diaL + disL;

            F[kVp] = ia3 - iM - iCw + (x[kIs] + ifb) / n;
            J[kVp][kG3] = diaG; J[kVp][kK3] = diaK; J[kVp][kVp] = diaL - diM * dLdx - gCw * dVpdx;
            J[kVp][kIs] = (1.0 + zs * gFb) / n; J[kVp][kK2] = -gFb / n;

            F[kIs] = -vprim / n - kSecondaryDCR * (x[kIs] + ifb) - lkfs * (x[kIs] - iPrevL) - vs;
            J[kIs][kVp] = -dVpdx / n; J[kIs][kIs] = -kSecondaryDCR * (1.0 + zs * gFb) - lkfs - zs;
            J[kIs][kK2] = kSecondaryDCR * gFb;
            (void)lfs; (void)ia1; (void)ia2;
            ia3Out = ia3; is3Out = is3;
        };
        bool ok = false;
        int it = 0;
        double F[kN];
        double J[kN][kN] = {};
        residual(x_, F, J);
        for (; it < 40; ++it) {
            double dx[kN];
            for (int i = 0; i < kN; ++i) dx[i] = -F[i];
            if (!luSolve(J, dx)) break;
            bool small = true;
            for (int i = 0; i < kN; ++i) {
                const double tol = i == kVp ? 1.0e-6 : (i == kIs ? 1.0e-8 : 1.0e-7);
                if (std::abs(dx[i]) > tol) small = false;
            }
            // Step limit on the node voltages (tube laws are steep far from the
            // operating point); flux and speaker current follow the network.
            double maxV = 0.0;
            for (int i = 0; i < kN; ++i) if (i != kIs) maxV = std::max(maxV, std::abs(dx[i]));
            const double t = maxV > kMaxStep ? kMaxStep / maxV : 1.0;
            for (int i = 0; i < kN; ++i) x_[static_cast<std::size_t>(i)] += t * dx[i];
            for (auto& row : J) for (auto& v : row) v = 0.0;
            residual(x_, F, J);
            if (small && t == 1.0) { ok = true; break; }
        }
        iterations_ = it + 1;
        if (!ok) ++failures_;
        // Final currents at the solution (cheap re-evaluation of the stage currents).
        double ia, gm, gp;
        triode_->eval(x_[kG1] - x_[kK1], x_[kP1] - x_[kK1], ia, gm, gp); ia1_ = ia;
        triode_->eval(x_[kW] - x_[kK2], x_[kP2] - x_[kK2], ia, gm, gp); ia2_ = ia;
        ia3_ = ia3Out; ig23_ = is3Out; va_ = vaOut;
    }

    void commit() noexcept {
        const double fs = rate_;
        const double gC = 2.0 * fs * kCc, gGk = 2.0 * fs * kCgk, gGp = 2.0 * fs * kCgp, gCk = 2.0 * fs * kCk3;
        auto upd = [](double g, double v, double& vs, double& is) { is = g * (v - vs) - is; vs = v; };
        upd(gC, x_[kP1] - x_[kT], vC1_, iC1_);
        upd(gGk, x_[kW] - x_[kK2], vGk_, iGk_);
        upd(gGp, x_[kW] - x_[kP2], vGp_, iGp_);
        upd(gC, x_[kP2] - x_[kG3], vC2_, iC2_);
        upd(gCk, x_[kK3], vCk_, iCk_);
        const double vprim = x_[kVp];
        const double lam = (vprim + 2.0 * fs * lamPrev_ + vPrimPrev_) / (2.0 * fs);
        iCw_ = 2.0 * fs * kPrimaryCapacitance * (vprim - vPrimPrev_) - iCw_;
        lamPrev_ = lam;
        vPrimPrev_ = vprim;
        const double le = le_ * fs;
        secondary_ = re_ * x_[kIs] + le * (x_[kIs] - isPrev_) + emf_;
        isPrev_ = x_[kIs];
    }

    // Gaussian elimination with partial pivoting, in place (b <- J^-1 b).
    static bool luSolve(double (&a)[kN][kN], double (&b)[kN]) noexcept {
        for (int c = 0; c < kN; ++c) {
            int p = c;
            double best = std::abs(a[c][c]);
            for (int r = c + 1; r < kN; ++r) if (std::abs(a[r][c]) > best) { best = std::abs(a[r][c]); p = r; }
            if (!(best > 1.0e-300)) return false;
            if (p != c) { for (int k = 0; k < kN; ++k) std::swap(a[c][k], a[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / a[c][c];
            for (int r = c + 1; r < kN; ++r) {
                const double f = a[r][c] * inv;
                if (f == 0.0) continue;
                for (int k = c + 1; k < kN; ++k) a[r][k] -= f * a[c][k];
                b[r] -= f * b[c];
            }
        }
        for (int c = kN - 1; c >= 0; --c) {
            double s = b[c];
            for (int k = c + 1; k < kN; ++k) s -= a[c][k] * b[k];
            b[c] = s / a[c][c];
        }
        return true;
    }
};

} // namespace dsp::circuits
