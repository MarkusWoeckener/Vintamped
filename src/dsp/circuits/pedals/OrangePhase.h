#pragma once

#include "dsp/wdf/Double4.h"
#include "dsp/circuits/pedals/PedalPort.h"
#include "dsp/circuits/pedals/PotTaper.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace dsp::circuits::pedals {

/**
 * @brief Orange Phase: four-stage JFET phaser after the MXR Phase 90, in two factory
 * versions that differ in one resistor.
 *
 *  - Version '74 (default): the first production without a feedback resistor.
 *  - Version '77: R15 22k from the last stage back into the second one (resonant sweep).
 *
 * Source: General Guitar Gadgets "MXR Phase 90", version 2015June30 (netlist, values and
 * designators; docs/reference-data/third-party-sources.md). 9 V supply. Vref is the 5.1 V
 * zener D2 (R16 10k, C6 10u), a stiff AC ground here. Signal path:
 *
 *  1. Input: R1 10k, C1 10n, R2 470k to Vref, follower IC1.
 *  2. Four equal all-pass stages: 10k / 10k inverting pair around the op-amp, 47n into
 *     the + input, from there 22k in parallel with the channel of a 2N5952 to Vref:
 *         v_out = 2 v+ - v_in,    47n d(v_in - v+)/dt = v+ / 22k + I_D(v_GS, v+)
 *     '77 adds R15 to the summing node of stage 2:
 *         v_out2 = (2 + k) v+ - v_in - k v_out4,    k = 10k / 22k
 *  3. Mixer Q5 (2N4125, PNP, emitter at Vref): R27 150k from IC1 (dry) and R24 150k from
 *     IC5 (wet) into the base, R26 150k collector to base, R28 56k collector to ground.
 *     C9 47n, R29 150k to ground, R30 10k in series with the jack.
 *  4. LFO IC6: C7 15u is charged through R20 4.7k + SPEED (500k reverse log rheostat) from
 *     the op-amp output, which switches at the thresholds set by R25 470k / R23 150k (to
 *     Vref). R19 150k + C8 10n around the op-amp turn the switching into a ramp of a few
 *     milliseconds. The C7 voltage (exponential segments, longer up than down) reaches the
 *     gates through R18 3.9M; the 250k trimmer R22 sets their bias through R17 1M. C10 47n
 *     at the gates is a 4 Hz low-pass, so the sweep gets shallower at high SPEED.
 *
 * JFET: Shichman-Hodges in all regions, drain and source exchanged for negative channel
 * voltage, with the 2N5952 values measured for the wave digital Phase 90 model of DAFx24
 * (paper 13, table 1): V_P -2.021 V, I_DSS 5.367 mA, lambda 0.004. The channel resistance
 * depends on the signal, which gives the pedal its slight distortion.
 *
 * Solver: each stage is one implicit equation in v+ (trapezoidal capacitor, increasing
 * right-hand side), solved by Newton. '77 closes the loop over stages 2 .. 4 with an outer
 * Newton on v_out2. Q5 is a two-node Newton with the output network and the amp's input
 * network (grid leak, stopper, C_in) folded into the collector node.
 *
 * Documented assumptions:
 *  - Trimmer: the lowest gate voltage of a slow sweep is 3.10 V, the low point of the gate
 *    signal given in the same paper (3.25 V offset, 0.15 V amplitude). The channels then
 *    just reach pinch-off, the usual alignment (full sweep, no dead time).
 *  - The four JFETs are matched, as the pedal requires.
 *  - Op-amps are ideal up to their output swing of 1 .. 8 V (741 on 9 V, as in Plus Dist).
 *    At the noise gain of 2 their bandwidth is 500 kHz.
 *  - 2N4125: Is 10 fA, hFE 100 (data sheet 50 .. 150), reverse beta 5.
 *  - The input is an ideal voltage source into R1 (as for the other pedals).
 */
class OrangePhase {
public:
    enum class Version { V74 = 0, V77 = 1 };

    /// Load on the preceding stage in the audio band: R1 + R2 (C1 10n in series).
    static constexpr double kInputResistance = 480.0e3;
    /// Output network at the jack: C9 in series, R29 to ground, R30 in series.
    static constexpr double kOutputCapacitance = 47.0e-9;
    static constexpr double kOutputShunt = 150.0e3;
    static constexpr double kOutputSeries = 10.0e3;

    OrangePhase() noexcept { prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        T_ = 1.0 / sampleRate_;
        const double K = 2.0 * sampleRate_ * (kR1 + kR2) * kC1;
        inB0_ = (K * kR2 / (kR1 + kR2)) / (K + 1.0);
        inA1_ = (1.0 - K) / (K + 1.0);
        gC_ = 2.0 * sampleRate_ * kCs;
        updateSpeed();
        updateOutput();
        reset();
    }

    void reset() noexcept {
        inX_ = inY_ = 0.0;
        vPlus_.fill(0.0);
        jC_.fill(0.0);
        v2_ = 0.0;
        // LFO at the start of the rising segment: output high, C7 at the lower threshold.
        lfo_ = {kVref + kBeta * (kVoLow - kVref), kVoHigh - (kVref + kBeta * (kVoLow - kVref)), 0.0};
        lfo_[2] = gateEquilibrium(lfo_[0]);
        // Mixer operating point (no signal, C9 charged, no current into the jack).
        eCin_ = 0.0;
        vB_ = kVref - 0.58;
        vCol_ = 3.0;
        const double gOut = gOut_;
        gOut_ = 0.0;
        iOut_ = 0.0;
        for (int i = 0; i < 20; ++i) solveMixer(0.0, 0.0);
        gOut_ = gOut;
        s9_ = vCol_;
    }

    /// SPEED [0, 1].
    inline void setSpeed(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == speed_) return;
        speed_ = c;
        updateSpeed();
    }
    [[nodiscard]] float getSpeed() const noexcept { return speed_; }

    /// Factory version: only connects or removes R15, the sweep goes on.
    void setVersion(Version v) noexcept { version_ = v; }
    [[nodiscard]] Version getVersion() const noexcept { return version_; }

    inline void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        rLeak_ = std::max(static_cast<double>(rLeak), 1000.0);
        rStopper_ = std::max(static_cast<double>(rStopper), 0.0);
        cIn_ = std::max(static_cast<double>(cIn), 0.0);
        updateOutput();
    }

    /// Output impedance at the jack in the audio band: R30 + (R29 || Q5 collector node).
    [[nodiscard]] float getOutputImpedance() const noexcept {
        return static_cast<float>(kR30 + 1.0 / (collectorConductance() + 1.0 / kR29));
    }

    // --- Electrical interface in the pedal chain ---
    /// R30 + R29 || (collector + C9), as a resistance in series with one R || C section.
    [[nodiscard]] OutputPort getOutputPort() const noexcept {
        const double rCol = 1.0 / collectorConductance();
        const double high = rCol * kR29 / (rCol + kR29);
        OutputPort port;
        port.rs = kR30 + high;
        port.sections[0] = {kR29 - high, (rCol + kR29) * kC9 / (kR29 - high)};
        return port;
    }
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {static_cast<float>(kInputResistance), 0.0f}; }

    // --- Observers (tests) ---
    /// Gate voltage to ground (V); the JFET sources sit at vref().
    [[nodiscard]] double getGateVoltage() const noexcept { return lfo_[2]; }
    [[nodiscard]] double getTimingCapVoltage() const noexcept { return lfo_[0]; }
    [[nodiscard]] double getCollectorVoltage() const noexcept { return vCol_; }
    [[nodiscard]] double getBaseVoltage() const noexcept { return vB_; }
    [[nodiscard]] static constexpr double vref() noexcept { return kVref; }
    /// Holds the gates at a fixed voltage (static response tests); NaN releases them.
    void setGateOverride(double volts) noexcept { gateOverride_ = volts; }
    /// Largest number of outer Newton steps any sample needed; -1 after a failed solve.
    [[nodiscard]] int getWorstIterations() const noexcept { return worstIter_; }

    /// 2N5952 drain current for gate overdrive u = V_GS - V_P and channel voltage v; dI = dI/dv.
    [[nodiscard]] static inline double drainCurrent(double u, double v, double& dI) noexcept {
        if (v >= 0.0) return forwardCurrent(u, v, dI);
        // Drain and source exchanged: V_GD drives the channel, u' = u - v.
        const double y = -v, uu = u + y;
        if (uu <= 0.0) { dI = 0.0; return 0.0; }
        const double clm = 1.0 + kLambda * y;
        if (y < uu) {
            const double q = 2.0 * uu * y - y * y;          // d/dy with u' = u + y: 2 (u + y)
            dI = kBetaJ * (2.0 * uu * clm + q * kLambda);
            return -kBetaJ * q * clm;
        }
        dI = kBetaJ * (2.0 * uu * clm + uu * uu * kLambda);
        return -kBetaJ * uu * uu * clm;
    }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        stepLfo();
        const double vGate = std::isnan(gateOverride_) ? lfo_[2] : gateOverride_;
        const double u = vGate - kVref - kVp;

        // 1. C1/R2 high-pass and IC1 (signals relative to Vref from here on).
        const double x = static_cast<double>(vIn);
        const double y = inB0_ * (x - inX_) - inA1_ * inY_;
        inX_ = x;
        inY_ = y;
        const double v0 = swing(y);

        // 2. All-pass stages.
        double a = 0.0;
        const double p1 = solveStage(0, v0, u, a);
        const double v1 = swing(2.0 * p1 - v0);
        commitStage(0, v0, p1);
        const double p2 = solveStage(1, v1, u, a);
        commitStage(1, v1, p2);
        double v2, v3, v4, p3, p4;
        if (version_ == Version::V74) {
            v2 = swing(2.0 * p2 - v1);
            p3 = solveStage(2, v2, u, a);
            v3 = swing(2.0 * p3 - v2);
            p4 = solveStage(3, v3, u, a);
            v4 = swing(2.0 * p4 - v3);
        } else {
            // v2 + k v4(v2) = b. |dv4/dv2| <= 1 and k < 1, so the root is unique and the
            // plain iteration (slope 1) used after eight Newton steps always contracts.
            const double b = (2.0 + kFb) * p2 - v1;
            v2 = v2_;
            int it = 0;
            for (;; ++it) {
                double a3 = 0.0, a4 = 0.0;
                p3 = solveStage(2, v2, u, a3);
                const double r3 = 2.0 * p3 - v2;
                v3 = swing(r3);
                p4 = solveStage(3, v3, u, a4);
                const double r4 = 2.0 * p4 - v3;
                v4 = swing(r4);
                const double r2 = b - kFb * v4;
                const double target = swing(r2);
                const double res = v2 - target;
                if (std::abs(res) < 1.0e-9 || it >= 60) break;
                double slope = 1.0;
                if (it < 8 && r2 == target && r3 == v3 && r4 == v4)
                    slope += kFb * (2.0 * a3 - 1.0) * (2.0 * a4 - 1.0);
                v2 -= res / slope;
            }
            if (it >= 60) worstIter_ = -1;
            else if (worstIter_ >= 0) worstIter_ = std::max(worstIter_, it);
        }
        v2_ = v2;
        commitStage(2, v2, p3);
        commitStage(3, v3, p4);

        // 3. Q5 mixer with the output network.
        const double vJ0 = useGridPole_ ? eCin_ * gStop_ * rJ_ : 0.0;
        const double vM0 = vJ0 * gMJ_ * rM_;
        iOut_ = gOut_ * (s9_ + vM0);
        solveMixer(v0, v4);
        const double i9 = gOut_ * (vCol_ - s9_ - vM0);
        s9_ += 2.0 * rc9_ * i9;
        const double vM = vM0 + rM_ * i9;
        const double vJack = vJ0 + rJ_ * (vM - vJ0) * gMJ_;
        double vGrid = vJack;
        if (useGridPole_) {
            const double iC = (vJack - eCin_) * gStop_;
            vGrid = eCin_ + rCin_ * iC;                     // voltage across C_in
            eCin_ += 2.0 * rCin_ * iC;
        }
        return static_cast<float>(vGrid);
    }

private:
    /// Small-signal conductance of the Q5 collector node at the operating point.
    [[nodiscard]] static constexpr double collectorConductance() noexcept {
        const double gm = iCol0(vCol0()) / kVt;
        const double rB = 1.0 / (1.0 / kR24 + 1.0 / kR27 + gm / kBf);
        return 1.0 / kR28 + (1.0 + gm * rB) / (kR26 + rB);
    }

    static constexpr double kVref = 5.1;
    static constexpr double kR1 = 10.0e3, kC1 = 10.0e-9, kR2 = 470.0e3;
    static constexpr double kRs = 22.0e3, kCs = 47.0e-9;                 // R3..R6, C2..C5
    static constexpr double kFb = 10.0 / 22.0;                           // R12 / R15
    static constexpr double kR24 = 150.0e3, kR27 = 150.0e3, kR26 = 150.0e3, kR28 = 56.0e3;
    static constexpr double kC9 = kOutputCapacitance, kR29 = kOutputShunt, kR30 = kOutputSeries;
    static constexpr double kC7 = 15.0e-6, kR20 = 4700.0, kSpeedPot = 500.0e3;
    static constexpr double kR19 = 150.0e3, kC8 = 10.0e-9, kR25 = 470.0e3, kR23 = 150.0e3;
    static constexpr double kR18 = 3.9e6, kR17 = 1.0e6, kR22 = 250.0e3, kC10 = 47.0e-9;
    static constexpr double kVoHigh = 8.0, kVoLow = 1.0;                 // op-amp output swing
    static constexpr double kBeta = kR23 / (kR23 + kR25);
    static constexpr double kVp = -2.021, kIdss = 5.367e-3, kLambda = 4.0e-3;
    static constexpr double kBetaJ = kIdss / (kVp * kVp);
    static constexpr double kIs = 1.0e-14, kBf = 100.0, kBr = 5.0, kVt = 0.02585;
    static constexpr double kGateLow = 3.10;                             // trimmer alignment
    // Trimmer wiper voltage and source resistance that put the gate at kGateLow when C7
    // is at its lower threshold.
    static constexpr double kC7Low = kVref + kBeta * (kVoLow - kVref);
    static constexpr double kTrim = [] {
        double lo = 0.0, hi = 1.0;
        for (int i = 0; i < 60; ++i) {
            const double t = 0.5 * (lo + hi);
            const double r = kR17 + t * (1.0 - t) * kR22;
            const double vg = (t * kVref * kR18 + kC7Low * r) / (kR18 + r);
            (vg < kGateLow ? lo : hi) = t;
        }
        return 0.5 * (lo + hi);
    }();
    static constexpr double kVTrim = kTrim * kVref;
    static constexpr double kRTrim = kR17 + kTrim * (1.0 - kTrim) * kR22;

    [[nodiscard]] static inline double swing(double v) noexcept {
        return std::clamp(v, kVoLow - kVref, kVoHigh - kVref);
    }
    [[nodiscard]] static constexpr double gateEquilibrium(double v7) noexcept {
        return (kVTrim * kR18 + v7 * kRTrim) / (kR18 + kRTrim);
    }

    [[nodiscard]] static inline double forwardCurrent(double u, double v, double& dI) noexcept {
        if (u <= 0.0) { dI = 0.0; return 0.0; }
        const double clm = 1.0 + kLambda * v;
        if (v < u) {
            const double q = 2.0 * u * v - v * v;
            dI = kBetaJ * (2.0 * (u - v) * clm + q * kLambda);
            return kBetaJ * q * clm;
        }
        dI = kBetaJ * u * u * kLambda;
        return kBetaJ * u * u * clm;
    }

    /// v+ of stage s for input vi; a = dv+/dvi.
    [[nodiscard]] inline double solveStage(int s, double vi, double u, double& a) const noexcept {
        const auto k = static_cast<size_t>(s);
        const double rhs = gC_ * vi + jC_[k];
        double v = vPlus_[k];
        double slope = 1.0;
        for (int it = 0; it < 30; ++it) {
            double dI = 0.0;
            const double i = drainCurrent(u, v, dI);
            slope = gC_ + 1.0 / kRs + dI;
            const double step = (rhs - v * (gC_ + 1.0 / kRs) - i) / slope;
            v += step;
            // Quadratic: the error left after a step below 10 uV is under 1e-11 V.
            if (std::abs(step) < 1.0e-5) break;
        }
        a = gC_ / slope;
        return v;
    }
    inline void commitStage(int s, double vi, double vp) noexcept {
        const auto k = static_cast<size_t>(s);
        // Trapezoidal companion: i = gC (vi - v+) + j, j' = -i - gC (vi - v+).
        const double gv = gC_ * (vi - vp);
        jC_[k] = -(2.0 * gv + jC_[k]);
        vPlus_[k] = vp;
    }

    /// Q5 base and collector node for the dry and wet op-amp outputs (relative to Vref).
    inline void solveMixer(double vDry, double vWet) noexcept {
        const double gB = 1.0 / kR24 + 1.0 / kR27 + 1.0 / kR26;
        const double iB0 = (kVref + vDry) / kR27 + (kVref + vWet) / kR24;
        const double gK = 1.0 / kR28 + 1.0 / kR26 + gOut_;
        for (int it = 0; it < 50; ++it) {
            const double eF = wdf::expInline(std::clamp((kVref - vB_) / kVt, -40.0, 40.0));
            const double eR = wdf::expInline(std::clamp((vCol_ - vB_) / kVt, -40.0, 40.0));
            const double iF = kIs * eF, iR = kIs * eR, gF = iF / kVt, gR = iR / kVt;
            // Current out of the base and out of the collector (PNP).
            const double iB = (iF - kIs) / kBf + (iR - kIs) / kBr;
            const double iC = iF - iR - (iR - kIs) / kBr;
            const double f1 = iB0 + vCol_ / kR26 + iB - gB * vB_;
            const double f2 = iC + vB_ / kR26 + iOut_ - gK * vCol_;
            const double j11 = -gF / kBf - gR / kBr - gB, j12 = 1.0 / kR26 + gR / kBr;
            const double j21 = -gF + gR + gR / kBr + 1.0 / kR26, j22 = -gR - gR / kBr - gK;
            const double det = j11 * j22 - j12 * j21;
            double dB = (f2 * j12 - f1 * j22) / det;
            double dC = (f1 * j21 - f2 * j11) / det;
            // Junction limiting: a forward-biased junction moves at most 50 mV per step.
            const double dF = -dB, dR = dC - dB;
            const double grow = std::max(kVref - vB_ > 0.45 ? dF : 0.0, vCol_ - vB_ > 0.45 ? dR : 0.0);
            const double scale = std::min({1.0, 0.05 / std::max(grow, 1.0e-12),
                                           1.0 / std::max({std::abs(dB), std::abs(dC), 1.0e-12})});
            dB *= scale;
            dC *= scale;
            vB_ += dB;
            vCol_ += dC;
            if (std::abs(dB) + std::abs(dC) < 1.0e-6) return;   // left: dV^2 / (2 V_T) < 2e-11 V
        }
        worstIter_ = -1;
    }

    /// One Heun step of the LFO: C7 voltage, C8 voltage (output minus - input), gate voltage.
    inline void stepLfo() noexcept {
        const auto k1 = lfoSlope(lfo_);
        const std::array<double, 3> mid{lfo_[0] + T_ * k1[0], lfo_[1] + T_ * k1[1], lfo_[2] + T_ * k1[2]};
        const auto k2 = lfoSlope(mid);
        for (size_t i = 0; i < 3; ++i) lfo_[i] += 0.5 * T_ * (k1[i] + k2[i]);
    }
    [[nodiscard]] inline std::array<double, 3> lfoSlope(const std::array<double, 3>& s) const noexcept {
        // While the output moves, C8 holds v- = v+ = Vref + beta (vo - Vref); with C8 at
        // vo - v- that is vo = Vref + vC8 / (1 - beta), limited by the swing.
        const double vo = std::clamp(kVref + s[1] * (1.0 / (1.0 - kBeta)), kVoLow, kVoHigh);
        const double vMinus = vo - s[1];
        const double i19 = (s[0] - vMinus) * (1.0 / kR19);
        const double i18 = (s[0] - s[2]) * (1.0 / kR18);
        return {((vo - s[0]) * gSpeed_ - i19 - i18) * (1.0 / kC7),
                -i19 * (1.0 / kC8),
                ((kVTrim - s[2]) * (1.0 / kRTrim) + i18) * (1.0 / kC10)};
    }

    void updateSpeed() noexcept {
        // Reverse log track wired as rheostat: noon leaves 10 % of the track, clockwise is faster.
        gSpeed_ = 1.0 / (kR20 + kSpeedPot * taper::audio(1.0 - static_cast<double>(speed_)));
    }

    void updateOutput() noexcept {
        useGridPole_ = cIn_ >= 1.0e-13;
        rCin_ = useGridPole_ ? T_ / (2.0 * cIn_) : 0.0;
        gStop_ = useGridPole_ ? 1.0 / (rStopper_ + rCin_) : 0.0;
        rJ_ = 1.0 / (1.0 / rLeak_ + gStop_);
        gMJ_ = 1.0 / (kR30 + rJ_);
        rM_ = 1.0 / (1.0 / kR29 + gMJ_);
        rc9_ = T_ / (2.0 * kC9);
        gOut_ = 1.0 / (rc9_ + rM_);
    }

    /// Q5 collector current at the collector voltage vc: R28 less the current through R26.
    [[nodiscard]] static constexpr double iCol0(double vc) noexcept { return vc / kR28 - (kVref - 0.58 - vc) / kR26; }
    /// Quiescent collector voltage (V_EB 0.58 V, base current from hFE).
    [[nodiscard]] static constexpr double vCol0() noexcept {
        double vc = 3.0;
        for (int i = 0; i < 20; ++i) vc = kVref - 0.58 - kR26 * (0.58 / kR24 + 0.58 / kR27 + iCol0(vc) / kBf);
        return vc;
    }

    double sampleRate_ = 48000.0, T_ = 1.0 / 48000.0;
    float speed_ = 0.5f;
    Version version_ = Version::V74;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;

    double inB0_ = 1.0, inA1_ = 0.0, inX_ = 0.0, inY_ = 0.0;
    double gC_ = 1.0e-2;
    std::array<double, 4> vPlus_{}, jC_{};
    double v2_ = 0.0;
    std::array<double, 3> lfo_{};
    double gSpeed_ = 1.0e-5;
    double gateOverride_ = std::numeric_limits<double>::quiet_NaN();
    int worstIter_ = 0;

    double vB_ = 4.52, vCol_ = 3.0;
    bool useGridPole_ = false;
    double rCin_ = 0.0, gStop_ = 0.0, eCin_ = 0.0, rJ_ = 1.0e6, gMJ_ = 1.0e-6, rM_ = 1.0e5;
    double rc9_ = 1.0, gOut_ = 1.0e-5, s9_ = 3.0, iOut_ = 0.0;
};

} // namespace dsp::circuits::pedals
