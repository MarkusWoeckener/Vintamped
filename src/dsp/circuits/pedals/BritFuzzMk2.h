#pragma once
#include "dsp/circuits/pedals/PedalPort.h"

#include "dsp/wdf/Double4.h"

#include "dsp/circuits/pedals/PotTaper.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Brit Fuzz MkII: three-transistor germanium fuzz after the Sola Sound Tone Bender
 * MkII (1966), netlist from the Fuzz Central drawing "ToneBender Professional MKII"
 * (https://fuzzcentral.ssguitar.com/mkII.php, see docs/reference-data/third-party-sources.md).
 *
 * PNP germanium (OC81D), positive ground, battery -9 V (the 50 uF across the battery holds
 * the rail; the battery is ideal, so the rail is exact). Node voltages below are relative to
 * ground (= battery +).
 *
 *  1. Input: 0.01 uF from the jack to ground, 5 uF from the jack to the Q1 base, 100k from
 *     the Q1 base to ground. Q1 is biased only by its leakage current (no other bias path).
 *  2. Q1: emitter to ground, 10k collector load, 0.1 uF into the Q2 base.
 *  3. Q2/Q3 pair: Q2 emitter to ground, 100k collector load, collector direct to the Q3 base;
 *     100k DC feedback from the Q3 emitter to the Q2 base.
 *  4. Q3: emitter to ground through ATTACK (1k linear, pin 3 emitter, pin 1 ground), the wiper
 *     to ground through 5 uF. Collector load 8k2 + 470 to the rail; the output is taken at
 *     the junction (470 to the rail) through 0.01 uF into LEVEL (100k audio, pin 1 ground,
 *     wiper to the output jack).
 *
 * Model:
 *  - All six transistor nodes (B1, C1, B2, C2 = B3, E3, C3) are solved together each sample
 *    by Newton in double precision (Ebers-Moll with collector-base leakage, analytic
 *    Jacobian, 6x6 elimination along the circuit structure). Capacitors are trapezoidal companions; the
 *    jack node and the ATTACK wiper are eliminated in closed form.
 *  - Transistors: OC81D at the drawing's hFE 70 / 70 / 100. Saturation current and the
 *    0.2 reverse alpha are the germanium values of the Round Fuzz. Leakage ICBO = 2 uA in all
 *    three, chosen so that the DC point falls on the typical MkII voltages of the vero-p2p
 *    value table (Q1 C -8.5 V, Q2 C -0.13..-0.32 V, Q3 C -7.5..-8.5 V, Q3 E -0.1 V).
 *  - Declared model boundaries, the same as the Round Fuzz: the guitar is an 8.2k source
 *    (pickup resistance; the plugin input is an ideal voltage), and a 15 kHz lowpass after
 *    the collector tap stands for the transistors' transit frequency and collector-base
 *    capacitance. The output network (0.01 uF, LEVEL, amp grid leak, stopper and input
 *    capacitance) is solved exactly as a biquad from the 470 ohm tap.
 */
class BritFuzzMk2 {
public:
    BritFuzzMk2() noexcept {
        solveOperatingPoint();
        prepare(48000.0);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateParameters();
        reset();
    }

    void reset() noexcept {
        x_ = dc_;
        xPrev_ = dc_;
        // Capacitor histories at the DC point (no capacitor current).
        source_.reset();
        hJack_ = 0.0;                                    // jack 0.01 uF at 0 V
        hIn_ = gIn_ * dc_[kB1];                          // 5 uF: v(J - B1) = -B1
        hCpl_ = -gCpl_ * (dc_[kC1] - dc_[kB2]);          // 0.1 uF: v(C1 - B2)
        const double ieDc = -dc_[kE3] / 1000.0;          // 1k from E3 to ground at DC
        sP_ = attack_ * 1000.0 * ieDc - b0P_ * ieDc;
        const double vTap = kVee + (dc_[kC3] - kVee) * kTapRatio;
        outputReference_ = vTap;
        lpS1_ = 0.0;
        outPrev_ = 0.0;
        outS1_ = 0.0;
        outS2_ = 0.0;
        failures_ = 0;
    }

    /// ATTACK [0..1] (1k linear).
    inline void setAttack(float attack) noexcept {
        attack_ = std::clamp(static_cast<double>(attack), 0.0, 1.0);
        const double ie = (-sP_ - x_[kE3]) * invReTot_;
        const double vp = b0P_ * ie + sP_; // keep the voltage on the 5 uF across the change
        updateParameters();
        // ATTACK at zero puts the wiper on ground and shorts the 5 uF: its history stays cleared.
        sP_ = hasAttackCap_ ? vp - b0P_ * ie : 0.0;
    }
    /// LEVEL [0..1] (100k audio).
    inline void setLevel(float level) noexcept {
        level_ = std::clamp(static_cast<double>(level), 0.0, 1.0);
        updateOutputNetwork();
    }
    [[nodiscard]] float getAttack() const noexcept { return static_cast<float>(attack_); }
    [[nodiscard]] float getLevel() const noexcept { return static_cast<float>(level_); }

    inline void setLoadParameters(float rLeak, float rStopper, float cIn) noexcept {
        rLeak_ = std::max(static_cast<double>(rLeak), 1000.0);
        rStopper_ = std::max(static_cast<double>(rStopper), 0.0);
        cIn_ = std::max(static_cast<double>(cIn), 1.0e-13);
        updateOutputNetwork();
    }

    /// The pedal in front of this one (its output network); nullptr = the guitar.
    void setSource(const OutputPort* port) noexcept {
        if (!hasSource_ && port == nullptr) return;
        if (hasSource_ != (port != nullptr)) source_.reset();
        hasSource_ = port != nullptr;
        if (hasSource_) source_.set(*port, sampleRate_);
        updateParameters();
    }
    /// Output network: 470 ohm tap, 0.01 uF, LEVEL pot.
    /// Current this input draws from the pedal in front (A).
    [[nodiscard]] double getSourceCurrent() const noexcept { return hasSource_ ? source_.current() : 0.0; }
    [[nodiscard]] OutputPort getOutputPort() const noexcept {
        const double r = taper::audio(level_);
        return {kRTop + (1.0 - r) * kRLevel, kCOut, r * kRLevel};
    }

    /// Output impedance at the LEVEL wiper (470 ohm tap through the 100k pot).
    [[nodiscard]] float getOutputImpedance() const noexcept {
        const double r = taper::audio(level_);
        return static_cast<float>(r * kRLevel * ((1.0 - r) * kRLevel + kRTop) / (kRLevel + kRTop));
    }

    /// DC operating point (B1, C1, B2, C2, E3, C3) in volts.
    [[nodiscard]] const std::array<double, 6>& getDCOperatingPoint() const noexcept { return dc_; }
    /// Node voltages of the last sample (same order).
    [[nodiscard]] const std::array<double, 6>& getNodeVoltages() const noexcept { return x_; }
    /// Samples whose Newton solve needed the fallback from the DC point and still did not converge.
    [[nodiscard]] std::uint32_t getSolverFailures() const noexcept { return failures_; }
    /// Samples that needed the fallback from the DC point (converged or not).
    [[nodiscard]] std::uint32_t getSolverRetries() const noexcept { return retries_; }

    [[nodiscard]] float processSample(float input) noexcept {
        const double vIn = hasSource_ ? source_.effective(static_cast<double>(input)) : static_cast<double>(input);
        // Jack node eliminated: current through the 5 uF into B1 = iIn0 - gInEq * B1.
        const double n = vIn * gSrc_ - hJack_ - hIn_;
        const double iIn0 = gIn_ * n * invDJack_ + hIn_;

        // Start from the linear extrapolation of the last two samples.
        std::array<double, 6> x;
        for (int i = 0; i < 6; ++i) x[i] = 2.0 * x_[i] - xPrev_[i];
        xPrev_ = x_;
        if (!newton(x, iIn0, false, 20, 0.1)) {
            ++retries_;
            x = dc_;
            if (!newton(x, iIn0, false, 200, 0.03)) ++failures_;
        }
        x_ = x;

        // Companion updates.
        const double vJ = (n + gIn_ * x[kB1]) * invDJack_;
        if (hasSource_) source_.commit((vIn - vJ) * gSrc_);
        const double iJack = gJack_ * vJ + hJack_;
        hJack_ = -gJack_ * vJ - iJack;
        const double vInCap = vJ - x[kB1];
        const double iInCap = gIn_ * vInCap + hIn_;
        hIn_ = -gIn_ * vInCap - iInCap;
        const double vCpl = x[kC1] - x[kB2];
        const double iCpl = gCpl_ * vCpl + hCpl_;
        hCpl_ = -gCpl_ * vCpl - iCpl;
        if (hasAttackCap_) {
            const double ie = (-sP_ - x[kE3]) * invReTot_;
            const double vp = b0P_ * ie + sP_;
            sP_ = b0P_ * ie + a1P_ * vp;
        }

        // Collector tap (470 ohm to the rail, 8k2 to the Q3 collector), 15 kHz lowpass.
        const double vTap = kVee + (x[kC3] - kVee) * kTapRatio;
        const double ac = vTap - outputReference_;
        const double vLp = lpB0_ * ac + lpS1_;
        lpS1_ = lpB0_ * ac - lpA1_ * vLp;

        // Output network numerator b0 (1 - z^-2): differencing first keeps DC out of the
        // LEVEL-dependent states (0.01 uF blocks DC), so LEVEL changes do not click.
        const double du = vLp - outPrev_;
        outPrev_ = vLp;
        if (level_ <= 1.0e-6) return 0.0f;
        const double vOut = outB0_ * du + outS1_;
        outS1_ = outB0_ * du - outA1_ * vOut + outS2_;
        outS2_ = -outA2_ * vOut;
        return static_cast<float>(vOut);
    }

private:
    enum : int { kB1 = 0, kC1, kB2, kC2, kE3, kC3 };

    struct Transistor {
        double is, alpha, alphaR, icbo;
    };
    struct Currents {
        double ie, ic, ib;
        // d/dvE, d/dvC for ie, ic, ib (d/dvB = -(d/dvE + d/dvC))
        double ieE, ieC, icE, icC, ibE, ibC;
    };

    /// eF, eR: exponentials of the emitter-base and collector-base voltages.
    static Currents ebersMoll(const Transistor& t, double eF, double eR) noexcept {
        const double idf = t.is * (eF - 1.0), gf = t.is * kInvVt * eF;
        const double idr = t.is * (eR - 1.0), gr = t.is * kInvVt * eR;
        Currents c{};
        c.ie = idf - t.alphaR * idr;
        c.ic = t.alpha * idf - idr + t.icbo;
        c.ib = (1.0 - t.alpha) * idf + (1.0 - t.alphaR) * idr - t.icbo;
        c.ieE = gf;               c.ieC = -t.alphaR * gr;
        c.icE = t.alpha * gf;     c.icC = -gr;
        c.ibE = (1.0 - t.alpha) * gf; c.ibC = (1.0 - t.alphaR) * gr;
        return c;
    }

    /// Damped Newton on the six transistor nodes. dc = true: capacitors open.
    bool newton(std::array<double, 6>& x, double iIn0, bool dc, int maxIter, double maxStep) const noexcept {
        const double gInEq = dc ? 0.0 : gInEq_;
        const double i0 = dc ? 0.0 : iIn0;
        const double gCpl = dc ? 0.0 : gCpl_;
        const double hCpl = dc ? 0.0 : hCpl_;
        const double gE = dc ? 1.0e-3 : invReTot_;
        const double sP = dc ? 0.0 : sP_;
        for (int it = 0; it < maxIter; ++it) {
            using wdf::Double4;
            alignas(32) double e[8] = {-x[kB1], x[kC1] - x[kB1], -x[kB2], x[kC2] - x[kB2],
                                       x[kE3] - x[kC2], x[kC3] - x[kC2], 0.0, 0.0};
            for (int b = 0; b < 8; b += 4)
                exp(max(min(Double4::load(e + b) * Double4::all(kInvVt), Double4::all(40.0)), Double4::all(-690.0))).store(e + b);
            const Currents q1 = ebersMoll(kQ1, e[0], e[1]);
            const Currents q2 = ebersMoll(kQ2, e[2], e[3]);
            const Currents q3 = ebersMoll(kQ3, e[4], e[5]);
            const double iCpl = gCpl * (x[kC1] - x[kB2]) + hCpl;
            const double iFb = (x[kE3] - x[kB2]) * kGFb;

            double J[6][7] = {};
            // B1: input branch + Q1 base - 100k to ground
            J[0][6] = -(i0 - gInEq * x[kB1] + q1.ib - x[kB1] * kGB1);
            J[0][kB1] = -gInEq - (q1.ibE + q1.ibC) - kGB1;
            J[0][kC1] = q1.ibC;
            // C1: Q1 collector - 10k to the rail - coupling cap
            J[1][6] = -(q1.ic - (x[kC1] - kVee) * kGC1 - iCpl);
            J[1][kB1] = -(q1.icE + q1.icC);
            J[1][kC1] = q1.icC - kGC1 - gCpl;
            J[1][kB2] = gCpl;
            // B2: coupling cap + Q2 base + feedback from E3
            J[2][6] = -(iCpl + q2.ib + iFb);
            J[2][kC1] = gCpl;
            J[2][kB2] = -gCpl - (q2.ibE + q2.ibC) - kGFb;
            J[2][kC2] = q2.ibC;
            J[2][kE3] = kGFb;
            // C2 (= B3): Q2 collector + Q3 base - 100k to the rail
            J[3][6] = -(q2.ic + q3.ib - (x[kC2] - kVee) * kGC2);
            J[3][kB2] = -(q2.icE + q2.icC);
            J[3][kC2] = q2.icC - (q3.ibE + q3.ibC) - kGC2;
            J[3][kE3] = q3.ibE;
            J[3][kC3] = q3.ibC;
            // E3: ATTACK branch - feedback - Q3 emitter
            J[4][6] = -((-sP - x[kE3]) * gE - iFb - q3.ie);
            J[4][kB2] = kGFb;
            J[4][kC2] = (q3.ieE + q3.ieC);
            J[4][kE3] = -gE - kGFb - q3.ieE;
            J[4][kC3] = -q3.ieC;
            // C3: Q3 collector - 8k2 + 470 to the rail
            J[5][6] = -(q3.ic - (x[kC3] - kVee) * kGC3);
            J[5][kC2] = -(q3.icE + q3.icC);
            J[5][kE3] = q3.icE;
            J[5][kC3] = q3.icC - kGC3;

            std::array<double, 6> dx{};
            if (!solve6(J, dx)) return false;
            double step = 0.0;
            for (double d : dx) step = std::max(step, std::abs(d));
            // Junction limiting: a forward-biased junction may grow by at most maxStep per
            // iteration (the exponential overshoots otherwise); the linear nodes move freely.
            double scale = 1.0;
            auto limit = [&](double vOld, double dv) {
                const double vNew = vOld + dv;
                if (dv > maxStep && vNew > kVCrit) scale = std::min(scale, std::max(maxStep, kVCrit - vOld) / dv);
            };
            limit(-x[kB1], -dx[kB1]);
            limit(x[kC1] - x[kB1], dx[kC1] - dx[kB1]);
            limit(-x[kB2], -dx[kB2]);
            limit(x[kC2] - x[kB2], dx[kC2] - dx[kB2]);
            limit(x[kE3] - x[kC2], dx[kE3] - dx[kC2]);
            limit(x[kC3] - x[kC2], dx[kC3] - dx[kC2]);
            for (int i = 0; i < 6; ++i) x[i] = std::clamp(x[i] + scale * dx[i], kVee - 10.0, 10.0);
            if (step < kTol) return true;
        }
        return false;
    }

    /// Solves J dx = rhs (column 6) along the circuit's structure: B1 couples to C1 only and C3
    /// to C2 and E3 only, so both are eliminated first, then C1, then the 3x3 rest (B2, C2, E3).
    static bool solve6(const double (&a)[6][7], std::array<double, 6>& out) noexcept {
        if (a[kB1][kB1] == 0.0 || a[kC3][kC3] == 0.0) return false;
        const double invB1 = 1.0 / a[kB1][kB1], invC3 = 1.0 / a[kC3][kC3];
        // C1 without B1; B2 without C1.
        const double mC1 = a[kC1][kB1] * invB1;
        const double c1c1 = a[kC1][kC1] - mC1 * a[kB1][kC1], c1r = a[kC1][6] - mC1 * a[kB1][6];
        if (c1c1 == 0.0) return false;
        const double invC1 = 1.0 / c1c1;
        const double mB2 = a[kB2][kC1] * invC1;
        const double m00 = a[kB2][kB2] - mB2 * a[kC1][kB2], m01 = a[kB2][kC2], m02 = a[kB2][kE3];
        const double r0 = a[kB2][6] - mB2 * c1r;
        // C2 and E3 without C3.
        const double mC2 = a[kC2][kC3] * invC3, mE3 = a[kE3][kC3] * invC3;
        const double m10 = a[kC2][kB2], m11 = a[kC2][kC2] - mC2 * a[kC3][kC2], m12 = a[kC2][kE3] - mC2 * a[kC3][kE3];
        const double r1 = a[kC2][6] - mC2 * a[kC3][6];
        const double m20 = a[kE3][kB2], m21 = a[kE3][kC2] - mE3 * a[kC3][kC2], m22 = a[kE3][kE3] - mE3 * a[kC3][kE3];
        const double r2 = a[kE3][6] - mE3 * a[kC3][6];
        // 3x3 by cofactors.
        const double k00 = m11 * m22 - m12 * m21, k10 = m12 * m20 - m10 * m22, k20 = m10 * m21 - m11 * m20;
        const double det = m00 * k00 + m01 * k10 + m02 * k20;
        if (std::abs(det) < 1.0e-300) return false;
        const double invDet = 1.0 / det;
        const double b2 = (r0 * k00 + r1 * (m02 * m21 - m01 * m22) + r2 * (m01 * m12 - m02 * m11)) * invDet;
        const double c2 = (r0 * k10 + r1 * (m00 * m22 - m02 * m20) + r2 * (m02 * m10 - m00 * m12)) * invDet;
        const double e3 = (r0 * k20 + r1 * (m01 * m20 - m00 * m21) + r2 * (m00 * m11 - m01 * m10)) * invDet;
        out[kB2] = b2;
        out[kC2] = c2;
        out[kE3] = e3;
        out[kC3] = (a[kC3][6] - a[kC3][kC2] * c2 - a[kC3][kE3] * e3) * invC3;
        out[kC1] = (c1r - a[kC1][kB2] * b2) * invC1;
        out[kB1] = (a[kB1][6] - a[kB1][kC1] * out[kC1]) * invB1;
        return true;
    }

    void solveOperatingPoint() noexcept {
        std::array<double, 6> x{-0.15, -8.5, -0.17, -0.23, -0.08, -8.3};
        (void)newton(x, 0.0, true, 400, 0.02);
        dc_ = x;
        x_ = x;
        xPrev_ = x;
    }

    void updateParameters() noexcept {
        const double T = 1.0 / sampleRate_;
        gJack_ = 2.0 * kCJack / T;
        gIn_ = 2.0 * kCIn / T;
        gCpl_ = 2.0 * kCCpl / T;
        gSrc_ = hasSource_ ? 1.0 / source_.r() : kGSrc;
        const double d = gSrc_ + gJack_ + gIn_;
        invDJack_ = 1.0 / d;
        gInEq_ = gIn_ * (d - gIn_) * invDJack_;

        // ATTACK: (1 - a) * 1k unbypassed in series with a * 1k || 5 uF (trapezoidal Thevenin).
        const double rP = attack_ * 1000.0;
        const double rS = (1.0 - attack_) * 1000.0;
        hasAttackCap_ = rP > 0.1;
        if (hasAttackCap_) {
            const double tau = rP * kCAttack;
            b0P_ = rP * T / (T + 2.0 * tau);
            a1P_ = (2.0 * tau - T) / (2.0 * tau + T);
        } else {
            b0P_ = 0.0;
            a1P_ = 0.0;
            sP_ = 0.0;
        }
        invReTot_ = 1.0 / std::max(rS + b0P_, 0.5);

        const double fc = std::min(15000.0, sampleRate_ * 0.45);
        const double w = 2.0 * std::numbers::pi * fc;
        const double K = 2.0 * sampleRate_;
        lpB0_ = w / (K + w);
        lpA1_ = (w - K) / (K + w);

        updateOutputNetwork();
    }

    /// 470 ohm tap -> 0.01 uF -> LEVEL 100k A -> wiper into the amp (grid leak RL, stopper, Cin).
    void updateOutputNetwork() noexcept {
        const double R = kRLevel, Rs = kRTop, Cout = kCOut;
        const double RL = rLeak_, Rstop = rStopper_, Cin = cIn_;
        const double r = taper::audio(level_);
        if (r <= 1.0e-6) {
            outB0_ = outA1_ = outA2_ = outS1_ = outS2_ = 0.0;
            return;
        }
        const double beta1 = Cout * R * RL * r;
        const double alpha0 = R * r + RL;
        const double termPot = R * ((1.0 - r) * R + Rs) * r;
        const double alpha2 = Cin * Cout * ((RL + Rstop) * termPot + RL * Rstop * (R + Rs));
        const double alpha1 = Cout * (termPot + RL * (R + Rs)) + Cin * (R * (RL + Rstop) * r + RL * Rstop);
        const double K = 2.0 * sampleRate_;
        const double K2 = K * K;
        const double inv = 1.0 / (alpha0 + K * alpha1 + K2 * alpha2);
        outB0_ = K * beta1 * inv;
        outA1_ = (2.0 * alpha0 - 2.0 * K2 * alpha2) * inv;
        outA2_ = (alpha0 - K * alpha1 + K2 * alpha2) * inv;
    }

    // Circuit values (Fuzz Central drawing).
    static constexpr double kVee = -9.0;
    static constexpr double kGSrc = 1.0 / 8200.0;   // declared pickup source resistance
    static constexpr double kCJack = 0.01e-6;
    static constexpr double kCIn = 5.0e-6;
    static constexpr double kGB1 = 1.0 / 100000.0;
    static constexpr double kGC1 = 1.0 / 10000.0;
    static constexpr double kCCpl = 0.1e-6;
    static constexpr double kGC2 = 1.0 / 100000.0;
    static constexpr double kGFb = 1.0 / 100000.0;
    static constexpr double kCAttack = 5.0e-6;
    static constexpr double kRTop = 470.0;
    static constexpr double kRBot = 8200.0;
    static constexpr double kGC3 = 1.0 / (kRTop + kRBot);
    static constexpr double kTapRatio = kRTop / (kRTop + kRBot);
    static constexpr double kCOut = 0.01e-6;
    static constexpr double kRLevel = 100000.0;

    // Germanium OC81D (hFE 70 / 70 / 100 from the drawing), thermal voltage as the Round Fuzz.
    static constexpr double kInvVt = 1.0 / (0.026 * 1.05);
    static constexpr double kIcbo = 2.0e-6;
    static constexpr double kVCrit = 0.25; // junction voltage above which Newton steps are limited
    // Newton stops after a step below 1 uV: convergence is quadratic, so the remaining error
    // is many orders below the 0.2 uV signals of the small-signal test.
    static constexpr double kTol = 1.0e-6;
    static constexpr Transistor kQ1{2.0e-7, 70.0 / 71.0, 0.2, kIcbo};
    static constexpr Transistor kQ2{2.0e-7, 70.0 / 71.0, 0.2, kIcbo};
    static constexpr Transistor kQ3{3.0e-7, 100.0 / 101.0, 0.2, kIcbo};

    double sampleRate_ = 48000.0;
    SourcePort source_;
    bool hasSource_ = false;
    double gSrc_ = kGSrc;
    double attack_ = 0.5;
    double level_ = 0.5;
    double rLeak_ = 1.0e6, rStopper_ = 34000.0, cIn_ = 200.0e-12;

    std::array<double, 6> dc_{};
    std::array<double, 6> x_{}, xPrev_{};
    double gJack_ = 0.0, gIn_ = 0.0, gCpl_ = 0.0, invDJack_ = 0.0, gInEq_ = 0.0;
    double hJack_ = 0.0, hIn_ = 0.0, hCpl_ = 0.0;
    bool hasAttackCap_ = true;
    double b0P_ = 0.0, a1P_ = 0.0, sP_ = 0.0, invReTot_ = 1.0e-3;
    double lpB0_ = 1.0, lpA1_ = 0.0, lpS1_ = 0.0;
    double outputReference_ = 0.0, outPrev_ = 0.0;
    double outB0_ = 0.0, outA1_ = 0.0, outA2_ = 0.0, outS1_ = 0.0, outS2_ = 0.0;
    std::uint32_t failures_ = 0, retries_ = 0;
};

} // namespace dsp::circuits::pedals
