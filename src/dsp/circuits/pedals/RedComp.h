#pragma once

#include "dsp/circuits/pedals/PedalPort.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/wdf/Double4.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::pedals {

/**
 * @brief Red Comp: OTA compressor after the MXR Dyna Comp (1972, CA3080), with its two knobs
 * OUTPUT and SENSITIVITY.
 *
 * Values and designators from the ElectroSmash drawing, cross-checked with the one of General
 * Guitar Gadgets (docs/reference-data/third-party-sources.md). 9 V supply. Signal path:
 *
 *  1. Follower Q1: C1 10n, R1 10k, R2 1M to Vref, R3 10k; Vref is R15 56k / R16 22k with C11 10u.
 *  2. OTA input: C2 1u to pin 2; the 2k trimmer (centred) runs from pin 2 to pin 3, its wiper
 *     goes to 9 V through R5 470k; R4 and R6 1M to ground; R7 15k || C4 10n and C3 1u from pin 3
 *     to ground. The OTA sees the drop across the trimmer: 2 / 17 of the signal at low
 *     frequencies, more above 1 kHz.
 *  3. CA3080: i_out = I_ABC tanh(v_d / 2 V_T) into R8 150k || C5 1n to Vref and the base of Q2.
 *  4. Phase splitter Q2, R9 and R10 10k. Collector and emitter drive one detector each: C6 / C7
 *     10n, R11 / R12 1M, D1 / D2, Q3 / Q4, which discharge C8 10u. R13 150k charges it (1.5 s).
 *  5. Q5 follows C8 and feeds pin 5 (I_ABC) through SENSITIVITY (500k linear) and R17 27k.
 *  6. Output from the emitter of Q2: C9 50n, R14 10k, OUTPUT 50k audio.
 *
 * A loud note is discharged from C8 within a few cycles through Q3 / Q4, the gain comes back
 * with the slow charge through R13. Before the detector has reacted the OTA overloads its load:
 * the clipped attack of the pedal.
 *
 * Solver, per sample: (a) Q1 and the OTA input as a linear network reduced onto V_BE and v_d;
 * (b) OTA output, Q2, both detectors and C8 as a six-node Newton with SPICE junction
 * limiting; (c) I_ABC from the C8 voltage. I_ABC enters (a) and (b) of the next sample by linear
 * extrapolation, it moves with C8 only. All capacitors are trapezoidal.
 *
 * Documented assumptions:
 *  - Transistors 2N3904 with the published SPICE values (Is 6.734 fA, B_F 416.4, base leakage
 *    I_SE 6.734 fA / N_E 1.259, B_R 0.7371), without Early effect and junction capacitances.
 *    The leakage part gives the current gain of about 100 at these small currents.
 *  - Diodes 1N914 as in the other pedals (Is 2.52 nA, n 1.752).
 *  - CA3080 from its data sheet: input transistors with current gain 125 (2 uA bias current at
 *    I_ABC = 500 uA), 0.71 V at pin 5 for 500 uA, output limits 1.2 V below the positive supply
 *    and 0.5 V above ground at 5 uA, 1.5 V and 0.6 V at 500 uA. The offset is trimmed out.
 *  - The pedal is powered long enough for C8 and C11 to be charged.
 */
class RedComp {
public:
    /// R1 + R2 || Q1 (current gain and the load at its emitter).
    static constexpr double kInputResistance = 430.0e3;

    RedComp() noexcept { prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateOutput();
        reset();
    }

    /// Operating point without a signal, all capacitors charged.
    void reset() noexcept {
        hA_.fill(0.0);
        j5_ = j6_ = j7_ = j8_ = 0.0;
        vRef_ = kVcc * kR16 / (kR15 + kR16);
        v_ = {2.4, 7.2, 1.8, 0.0, 0.0, 8.7};
        xj_ = {0.6, -4.8, 0.0, 0.0, -8.0, -8.0, 0.0, 0.0};
        vbe1_ = 0.6;
        vd_ = 0.0;
        ib5_ = 0.0;
        iAbc_ = iPrev_ = 1.0e-5;
        logI_ = std::log(iAbc_);
        const double gOut = gOut_;
        gOut_ = 0.0;
        buildInput(0.0);
        for (int i = 0; i < 200; ++i) {
            solveInput(0.0, iAbc_);
            solveOutput(iAbc_, 0.0, 0.0);
            solveControl();
            vRef_ += 0.5 * vRefSlope() * kRRef;
        }
        gOut_ = gOut;
        // Histories for zero capacitor current.
        const double K = 2.0 * sampleRate_;
        hA_[0] = -nA_[B1];                       // C1: jack side minus base side
        hA_[1] = K * kC2 * (nA_[E1] - nA_[P2]);
        hA_[2] = K * kC4 * (nA_[P3] - nA_[X]);
        hA_[3] = K * kC3 * nA_[X];
        buildInput(K);
        j5_ = K * kC5 * (v_[0] - vRef_);
        j6_ = K * kC6 * (v_[1] - v_[3]);
        j7_ = K * kC6 * (v_[2] - v_[4]);
        j8_ = K * kC8 * v_[5];
        s9_ = v_[2];
        eCin_ = 0.0;
        iPrev_ = iAbc_;
        failed_ = 0;
        worst_ = 0;
        vPrev_ = v_;
    }

    /// SENSITIVITY [0, 1]: more gain for quiet notes and more compression.
    void setSensitivity(float v) noexcept { sensitivity_ = std::clamp(v, 0.0f, 1.0f); }
    /// OUTPUT [0, 1].
    void setOutput(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == output_) return;
        output_ = c;
        updateOutput();
    }
    [[nodiscard]] float getSensitivity() const noexcept { return sensitivity_; }
    [[nodiscard]] float getOutput() const noexcept { return output_; }

    void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        rLeak_ = std::max(static_cast<double>(rLeak), 1000.0);
        rStopper_ = std::max(static_cast<double>(rStopper), 0.0);
        cIn_ = std::max(static_cast<double>(cIn), 0.0);
        updateOutput();
    }

    // --- Electrical interface in the pedal chain ---
    [[nodiscard]] OutputPort getOutputPort() const noexcept {
        OutputPort port{kREmitterHigh + kR14 + upper(), kC9, std::max(lower(), 1.0)};
        port.sections[0] = {kREmitterStage, kCEmitterStage};
        return port;
    }
    [[nodiscard]] float getOutputImpedance() const noexcept {
        const double up = kREmitter + kR14 + upper(), lo = std::max(lower(), 1.0);
        return static_cast<float>(up * lo / (up + lo));
    }
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {static_cast<float>(kInputResistance), 0.0f}; }

    // --- Observers (tests) ---
    /// Control current of the OTA (A).
    [[nodiscard]] double getControlCurrent() const noexcept { return iAbc_; }
    /// Voltage of the detector capacitor C8.
    [[nodiscard]] double getDetectorVoltage() const noexcept { return v_[5]; }
    /// Node voltages: OTA output, collector and emitter of Q2, bases of Q3 and Q4, C8.
    [[nodiscard]] const std::array<double, 6>& getNodes() const noexcept { return v_; }
    /// Node voltages: base and emitter of Q1, pin 2, trimmer wiper, pin 3, C3.
    [[nodiscard]] const std::array<double, 6>& getInputNodes() const noexcept { return nA_; }
    /// Samples whose Newton iteration did not reach its tolerance.
    [[nodiscard]] long long getFailedSolves() const noexcept { return failed_; }
    [[nodiscard]] int getWorstIterations() const noexcept { return worst_; }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        const double control = std::max(2.0 * iAbc_ - iPrev_, 0.0);
        iPrev_ = iAbc_;

        solveInput(static_cast<double>(vIn), control);
        hA_[0] += 2.0 * rc1_ * iC1_;
        hA_[1] = 2.0 * gC2_ * (nA_[E1] - nA_[P2]) - hA_[1];
        hA_[2] = 2.0 * gC4_ * (nA_[P3] - nA_[X]) - hA_[2];
        hA_[3] = 2.0 * gC3_ * nA_[X] - hA_[3];

        const double K = 2.0 * sampleRate_;
        const double vJ0 = eCin_ * gStop_ * rJ_;   // open jack voltage from the charge of C_in
        const double jOut = gOut_ * (s9_ + vJ0);
        solveOutput(control, K, jOut);
        j5_ = 2.0 * K * kC5 * (v_[0] - vRef_) - j5_;
        j6_ = 2.0 * K * kC6 * (v_[1] - v_[3]) - j6_;
        j7_ = 2.0 * K * kC6 * (v_[2] - v_[4]) - j7_;
        j8_ = 2.0 * K * kC8 * v_[5] - j8_;
        solveControl();
        vRef_ += vRefSlope() / (kC11 * sampleRate_);

        // C9, R14, OUTPUT and the amp's input network.
        const double i9 = gOut_ * v_[2] - jOut;
        s9_ += 2.0 * rc9_ * i9;
        const double vJack = vJ0 + rJ_ * i9;
        if (gStop_ == 0.0) return static_cast<float>(vJack);
        const double iC = (vJack - eCin_) * gStop_;
        const double vGrid = eCin_ + rCin_ * iC;
        eCin_ += 2.0 * rCin_ * iC;
        return static_cast<float>(vGrid);
    }

private:
    using D4 = wdf::Double4;
    static constexpr double kVcc = 9.0;
    static constexpr double kR1 = 10.0e3, kC1 = 10.0e-9, kR2 = 1.0e6, kR3 = 10.0e3, kC2 = 1.0e-6;
    static constexpr double kR4 = 1.0e6, kR5 = 470.0e3, kR6 = 1.0e6, kR7 = 15.0e3, kC3 = 1.0e-6, kC4 = 10.0e-9;
    static constexpr double kRTrim = 1.0e3;                               // each half of the 2k trimmer
    static constexpr double kR8 = 150.0e3, kC5 = 1.0e-9, kR9 = 10.0e3, kR10 = 10.0e3;
    static constexpr double kC6 = 10.0e-9, kR11 = 1.0e6;                  // also C7, R12
    static constexpr double kR13 = 150.0e3, kC8 = 10.0e-6, kR17 = 27.0e3, kSensPot = 500.0e3;
    static constexpr double kC9 = 50.0e-9, kR14 = 10.0e3, kOutPot = 50.0e3;
    static constexpr double kR15 = 56.0e3, kR16 = 22.0e3, kC11 = 10.0e-6;
    static constexpr double kRRef = kR15 * kR16 / (kR15 + kR16);
    static constexpr double kVt = 0.02585;
    // 2N3904
    static constexpr double kIs = 6.734e-15, kBf = 416.4, kIse = 6.734e-15, kNe = 1.259, kBr = 0.7371;
    // 1N914
    static constexpr double kIsD = 2.52e-9, kNvD = 1.752 * kVt;
    // CA3080
    static constexpr double kBetaOta = 125.0, kVPin5 = 0.71, kIPin5 = 500.0e-6;
    /// Output impedance of Q2 at its emitter: 1 / g_m = 157 ohm in series with R8 || C5 divided by the
    /// small-signal current gain + 1 (122 at 0.16 mA), all parallel to R10; as resistor + R || C.
    static constexpr double kREmitterHigh = 155.0, kREmitterStage = 1063.0, kCEmitterStage = 126.0e-9;
    /// Its magnitude in the middle of the audio band.
    static constexpr double kREmitter = 900.0;

    inline static const double kLogIs = std::log(kIs);
    inline static const double kVCrit = kVt * std::log(kVt / (std::sqrt(2.0) * kIs));
    inline static const double kControlOffset = kVt * (kLogIs + std::log(kIPin5)) - kVPin5;

    enum InputNode { B1, E1, P2, M, P3, X };

    // --- (a) Q1 and the OTA input ---------------------------------------------------------
    /// Reduces the linear network; K = 2 fs, or 0 for DC (capacitors open).
    void buildInput(double K) noexcept {
        rc1_ = K > 0.0 ? 1.0 / (K * kC1) : 0.0;
        g1_ = K > 0.0 ? 1.0 / (kR1 + rc1_) : 0.0;
        gC2_ = K * kC2;
        gC3_ = K * kC3;
        gC4_ = K * kC4;
        std::array<std::array<double, 12>, 6> a{};
        auto add = [&](int p, int q, double g) {
            a[static_cast<size_t>(p)][static_cast<size_t>(p)] += g;
            if (q < 0) return;
            a[static_cast<size_t>(q)][static_cast<size_t>(q)] += g;
            a[static_cast<size_t>(p)][static_cast<size_t>(q)] -= g;
            a[static_cast<size_t>(q)][static_cast<size_t>(p)] -= g;
        };
        add(B1, -1, g1_ + 1.0 / kR2);
        add(E1, -1, 1.0 / kR3);
        add(E1, P2, gC2_);
        add(P2, -1, 1.0 / kR4);
        add(P2, M, 1.0 / kRTrim);
        add(M, P3, 1.0 / kRTrim);
        add(M, -1, 1.0 / kR5);
        add(P3, -1, 1.0 / kR6);
        add(P3, X, 1.0 / kR7 + gC4_);
        add(X, -1, gC3_);
        for (size_t i = 0; i < 6; ++i) a[i][6 + i] = 1.0;
        for (size_t c = 0; c < 6; ++c) {         // positive definite: no pivoting needed
            const double inv = 1.0 / a[c][c];
            for (auto& x : a[c]) x *= inv;
            for (size_t r = 0; r < 6; ++r) {
                if (r == c) continue;
                const double f = a[r][c];
                for (size_t k = c; k < 12; ++k) a[r][k] -= f * a[c][k];
            }
        }
        // Responses of the nodes to a current into each node.
        for (size_t r = 0; r < 6; ++r) {
            auto z = [&](InputNode n) { return a[r][6 + static_cast<size_t>(n)]; };
            zA_[kFromInput][r] = z(B1) * g1_;
            zA_[kFromRef][r] = z(B1) / kR2;
            zA_[kFromSupply][r] = z(M) / kR5;
            zA_[kFromC2][r] = z(E1) - z(P2);
            zA_[kFromC4][r] = z(P3) - z(X);
            zA_[kFromC3][r] = z(X);
            zA_[kFromIc][r] = z(E1);
            zA_[kFromIb][r] = z(E1) - z(B1);
            zA_[kFromBias][r] = -z(P2) - z(P3);
            zA_[kFromTanh][r] = z(P2) - z(P3);
        }
    }

    inline void solveInput(double vIn, double iAbc) noexcept {
        const double half = 0.5 * iAbc / kBetaOta;           // base current of each input transistor
        D4 lo = D4::all(0.0), hi = D4::all(0.0);
        auto acc = [&](int s, double x) {
            lo = lo + D4::load(zA_[s]) * D4::all(x);
            hi = hi + D4::load(zA_[s] + 4) * D4::all(x);
        };
        acc(kFromInput, vIn - hA_[0]);
        acc(kFromRef, vRef_);
        acc(kFromSupply, kVcc);
        acc(kFromC2, hA_[1]);
        acc(kFromC4, hA_[2]);
        acc(kFromC3, hA_[3]);
        acc(kFromBias, half);
        alignas(32) double p[8];
        lo.store(p);
        hi.store(p + 4);
        const double pBe = p[B1] - p[E1], pD = p[P3] - p[P2];
        const auto be = [&](int s) { return zA_[s][B1] - zA_[s][E1]; };
        const auto df = [&](int s) { return zA_[s][P3] - zA_[s][P2]; };
        const double kbc = be(kFromIc), kbb = be(kFromIb), kbt = be(kFromTanh) * half;
        const double kdc = df(kFromIc), kdb = df(kFromIb), kdt = df(kFromTanh) * half;

        double ic = 0.0, ib = 0.0;
        for (int it = 0;; ++it) {
            alignas(32) double e[4] = {vbe1_ / kVt, vbe1_ / (kNe * kVt), vd_ / kVt, 0.0};
            exp(min(max(D4::load(e), D4::all(-40.0)), D4::all(40.0))).store(e);
            ic = kIs * e[0];
            const double leak = kIse * e[1];
            ib = ic / kBf + leak;
            const double gc = ic / kVt, gb = gc / kBf + leak / (kNe * kVt);
            tanh_ = (e[2] - 1.0) / (e[2] + 1.0);
            const double dt = (1.0 - tanh_ * tanh_) / (2.0 * kVt);
            const double f1 = vbe1_ - pBe - kbc * ic - kbb * ib - kbt * tanh_;
            const double f2 = vd_ - pD - kdc * ic - kdb * ib - kdt * tanh_;
            const double a11 = 1.0 - kbc * gc - kbb * gb, a12 = -kbt * dt;
            const double a21 = -kdc * gc - kdb * gb, a22 = 1.0 - kdt * dt;
            const double det = 1.0 / (a11 * a22 - a12 * a21);
            double d1 = -(f1 * a22 - f2 * a12) * det;
            const double d2 = -(a11 * f2 - a21 * f1) * det;
            const bool limited = d1 > kVt && vbe1_ + d1 > 0.55;
            if (limited) d1 = vbe1_ < 0.5 ? std::max(0.55 - vbe1_, kVt) : kVt * std::log1p(d1 / kVt);
            vbe1_ += d1;
            vd_ += d2;
            if (!limited && std::abs(d1) < 1.0e-5 && std::abs(d2) < 1.0e-5) {
                ic += gc * d1;                                // the last step to first order
                ib += gb * d1;
                tanh_ += dt * d2;
                break;
            }
            if (it >= 60) { ++failed_; break; }
        }
        acc(kFromIc, ic);
        acc(kFromIb, ib);
        acc(kFromTanh, half * tanh_);
        lo.store(p);
        hi.store(p + 4);
        std::copy(p, p + 6, nA_.begin());
        iC1_ = (vIn - hA_[0] - nA_[B1]) * g1_;
    }

    // --- (b) OTA output, Q2, detectors, C8 -------------------------------------------------
    /// SPICE pnjlim: limits the growth of a forward-biased junction voltage.
    static double limitJunction(double vNew, double vOld, double vt, double vCrit) noexcept {
        if (vNew > vCrit && std::abs(vNew - vOld) > 2.0 * vt) {
            if (vOld > 0.0) {
                const double arg = 1.0 + (vNew - vOld) / vt;
                return arg > 0.0 ? vOld + vt * std::log(arg) : vCrit;
            }
            return vt * std::log(std::max(vNew / vt, 1.0e-3));
        }
        return vNew;
    }

    /// Nodes 0 OTA output, 1 collector and 2 emitter of Q2, 3 and 4 detector bases, 5 C8.
    inline void solveOutput(double iAbc, double K, double jOut) noexcept {
        // Junctions: V_BE and V_BC of Q2, V_BE of Q3 / Q4, V_BC of Q3 / Q4, the output limits.
        const double iOta = iAbc * tanh_;
        const double level = 0.21715 * (std::max(logI_, -21.0) + 12.2061);   // 0 at 5 uA, 1 at 500 uA
        const double top = kVcc - 1.2 - 0.3 * level, bottom = 0.5 + 0.1 * level;
        const double g5 = K * kC5, g6 = K * kC6, g8 = K * kC8;
        // Start from the linear extrapolation of the last two solutions.
        std::array<double, 6> v;
        for (size_t i = 0; i < 6; ++i) v[i] = 2.0 * v_[i] - vPrev_[i];
        vPrev_ = v_;
        const auto junctions = [&](const std::array<double, 6>& n) {
            return std::array<double, 8>{n[0] - n[2], n[0] - n[1], n[3], n[4], n[3] - n[5], n[4] - n[5], n[0] - top, bottom - n[0]};
        };
        {
            constexpr double cap = 0.72;
            const auto guess = junctions(v);
            for (size_t i = 0; i < 6; ++i) xj_[i] = std::min(guess[i], cap);
            xj_[6] = std::min(guess[6], 4.0 * kVt);
            xj_[7] = std::min(guess[7], 4.0 * kVt);
        }
        bool done = false;
        int it = 0;
        for (; it < 100; ++it) {
            // Exponentials: eight junctions, base leakage of Q2 .. Q4, D1 and D2.
            alignas(32) double e[16];
            const D4 inv = D4::all(1.0 / kVt), floor = D4::all(-40.0);
            for (int k = 0; k < 8; k += 4) {
                const D4 x = D4::load(xj_.data() + k) * inv;
                whereGreater(x, floor, exp(max(x, floor))).store(e + k);
            }
            {
                alignas(32) double t[8] = {xj_[0] / (kNe * kVt), xj_[2] / (kNe * kVt), xj_[3] / (kNe * kVt), 0.0,
                                           -xj_[2] / kNvD, -xj_[3] / kNvD, 0.0, 0.0};
                for (int k = 0; k < 8; k += 4) {
                    const D4 x = min(D4::load(t + k), D4::all(40.0));
                    whereGreater(x, floor, exp(max(x, floor))).store(e + 8 + k);
                }
            }
            // Q2. Companion currents: value minus slope times junction voltage.
            const double iF = kIs * (e[0] - 1.0), gF = kIs * e[0] / kVt;
            const double iR = kIs * (e[1] - 1.0), gR = kIs * e[1] / kVt;
            const double leak = kIse * (e[8] - 1.0), gLeak = kIse * e[8] / (kNe * kVt);
            const double gBe = gF / kBf + gLeak, gBc = gR / kBr, gCc = gR * (1.0 + 1.0 / kBr);
            const double ib = iF / kBf + leak + iR / kBr - gBe * xj_[0] - gBc * xj_[1];
            const double ic = iF - iR * (1.0 + 1.0 / kBr) - gF * xj_[0] + gCc * xj_[1];
            const double gT = iAbc * e[6] / kVt, gB = iAbc * e[7] / kVt;
            const double iLim = iAbc * (e[6] - e[7]) - gT * xj_[6] + gB * xj_[7] - gT * top - gB * bottom;
            // Detector transistor q with its diode: base node b, C8 node.
            struct Detector { double gb, gbc, gm, gcc, jb, jc; };
            const auto detector = [&](size_t q) {
                const double vb = xj_[2 + q], vbc = xj_[4 + q], ef = e[2 + q], er = e[4 + q], el = e[9 + q], ed = e[12 + q];
                Detector d;
                d.gm = kIs * ef / kVt;
                const double gr = kIs * er / kVt;
                d.gbc = gr / kBr;
                d.gcc = gr * (1.0 + 1.0 / kBr);
                d.gb = d.gm / kBf + kIse * el / (kNe * kVt) + kIsD * ed / kNvD;
                d.jb = kIs * (ef - 1.0) / kBf + kIse * (el - 1.0) + kIs * (er - 1.0) / kBr - kIsD * (ed - 1.0) - d.gb * vb - d.gbc * vbc;
                d.jc = kIs * (ef - 1.0) - kIs * (er - 1.0) * (1.0 + 1.0 / kBr) - d.gm * vb + d.gcc * vbc;
                return d;
            };
            const Detector d3 = detector(0), d4 = detector(1);

            // Nodal equations. The detector bases are eliminated first (they touch one splitter
            // node and C8 only), the rest is a dense 4 x 4 for {OTA output, collector, emitter, C8}.
            std::array<std::array<double, 5>, 4> a{};
            a[0] = {1.0 / kR8 + g5 + gBe + gBc + gT + gB, -gBc, -gBe, 0.0, vRef_ * (1.0 / kR8 + g5) + j5_ + iOta - ib - iLim};
            a[1] = {gF - gCc, 1.0 / kR9 + g6 + gCc, -gF, 0.0, kVcc / kR9 + j6_ - ic};
            a[2] = {-(gBe + gBc + gF - gCc), gBc - gCc, 1.0 / kR10 + g6 + gOut_ + gBe + gF, 0.0, j7_ + jOut + ib + ic};
            a[3] = {0.0, 0.0, 0.0, 1.0 / kR13 + g8 + d3.gcc + d4.gcc, kVcc / kR13 + j8_ - ib5_ - d3.jc - d4.jc};
            // Base: (g6 + 1/R11 + gb + gbc) vb - g6 vs - gbc v8 = -j - jb,  C8: + (gm - gcc) vb.
            const double p3 = 1.0 / (g6 + 1.0 / kR11 + d3.gb + d3.gbc), p4 = 1.0 / (g6 + 1.0 / kR11 + d4.gb + d4.gbc);
            const double r3 = -j6_ - d3.jb, r4 = -j7_ - d4.jb;
            a[1][1] -= g6 * p3 * g6;
            a[1][3] -= g6 * p3 * d3.gbc;
            a[1][4] += g6 * p3 * r3;
            a[2][2] -= g6 * p4 * g6;
            a[2][3] -= g6 * p4 * d4.gbc;
            a[2][4] += g6 * p4 * r4;
            const double m3 = (d3.gm - d3.gcc) * p3, m4 = (d4.gm - d4.gcc) * p4;
            a[3][1] += m3 * g6;
            a[3][2] += m4 * g6;
            a[3][3] += m3 * d3.gbc + m4 * d4.gbc;
            a[3][4] -= m3 * r3 + m4 * r4;
            for (size_t c = 0; c < 3; ++c) {
                const double piv = 1.0 / a[c][c];
                for (size_t r = c + 1; r < 4; ++r) {
                    const double f = a[r][c] * piv;
                    for (size_t k = c + 1; k < 5; ++k) a[r][k] -= f * a[c][k];
                }
            }
            v[5] = a[3][4] / a[3][3];
            v[2] = (a[2][4] - a[2][3] * v[5]) / a[2][2];
            v[1] = (a[1][4] - a[1][2] * v[2] - a[1][3] * v[5]) / a[1][1];
            v[0] = (a[0][4] - a[0][1] * v[1] - a[0][2] * v[2] - a[0][3] * v[5]) / a[0][0];
            v[3] = (r3 + g6 * v[1] + d3.gbc * v[5]) * p3;
            v[4] = (r4 + g6 * v[2] + d4.gbc * v[5]) * p4;

            const auto next = junctions(v);
            double step = 0.0;
            for (size_t i = 0; i < 8; ++i) {
                double x = next[i];
                if (i < 6) x = limitJunction(x, xj_[i], kVt, kVCrit);
                else if (x > xj_[i] + kVt && x > 0.0) x = std::max(xj_[i], -kVt) + kVt;
                if (i == 2 || i == 3) x = -limitJunction(-x, -xj_[i], kNvD, 0.35);   // D1, D2
                // A junction that stays blocked does not decide about convergence.
                if (x > -0.5 || xj_[i] > -0.5 || i == 2 || i == 3) step = std::max(step, std::abs(x - xj_[i]) + std::abs(x - next[i]));
                xj_[i] = x;
            }
            // The solution carries the last step to first order: below 50 uV its error is
            // step^2 / 2 V_T = 50 nV.
            if (step < 5.0e-5) { done = true; break; }
        }
        if (!done) ++failed_;
        worst_ = std::max(worst_, it + 1);
        v_ = v;
    }

    // --- (c) Q5 and pin 5 ------------------------------------------------------------------
    /// V_C8 = V_BE(Q5) + I (R17 + SENSITIVITY) + V_pin5(I), solved for ln I.
    inline void solveControl() noexcept {
        const double r = kR17 + (1.0 - static_cast<double>(sensitivity_)) * kSensPot;
        double y = logI_, i = 0.0;
        for (int it = 0; it < 60; ++it) {
            i = wdf::expInline(y);
            double d = (v_[5] - (2.0 * kVt * y - kControlOffset + i * r)) / (2.0 * kVt + i * r);
            d = std::clamp(d, -20.0, 1.0);
            y = std::clamp(y + d, -60.0, 0.0);
            if (std::abs(d) < 1.0e-5) { i += i * d; break; }
        }
        logI_ = y;
        iAbc_ = i;
        ib5_ = i / kBf + kIse * wdf::expInline((y - kLogIs) / kNe);
    }

    /// Current into C11: divider minus R2 and R8.
    [[nodiscard]] double vRefSlope() const noexcept {
        return (kVcc * kR16 / (kR15 + kR16) - vRef_) / kRRef - (vRef_ - nA_[B1]) / kR2 - (vRef_ - v_[0]) / kR8;
    }

    // --- Output network ----------------------------------------------------------------------
    [[nodiscard]] double lower() const noexcept { return kOutPot * taper::audio(static_cast<double>(output_)); }
    [[nodiscard]] double upper() const noexcept { return kOutPot - lower(); }
    void updateOutput() noexcept {
        const double K = 2.0 * sampleRate_;
        const bool pole = cIn_ >= 1.0e-13;
        rCin_ = pole ? 1.0 / (K * cIn_) : 0.0;
        gStop_ = pole ? 1.0 / (rStopper_ + rCin_) : 0.0;
        const double low = lower();
        rJ_ = low > 0.0 ? 1.0 / (1.0 / low + 1.0 / rLeak_ + gStop_) : 0.0;
        rc9_ = 1.0 / (K * kC9);
        gOut_ = 1.0 / (rc9_ + kR14 + upper() + rJ_);
    }

    enum Source { kFromInput, kFromRef, kFromSupply, kFromC2, kFromC4, kFromC3, kFromIc, kFromIb, kFromBias, kFromTanh, kSources };

    double sampleRate_ = 48000.0;
    float sensitivity_ = 0.5f, output_ = 0.5f;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;

    alignas(32) double zA_[kSources][8]{};
    double rc1_ = 1.0, g1_ = 0.0, gC2_ = 0.0, gC3_ = 0.0, gC4_ = 0.0;
    std::array<double, 4> hA_{};                 // C1 (voltage), C2, C4, C3 (currents)
    std::array<double, 6> nA_{};
    double vbe1_ = 0.6, vd_ = 0.0, tanh_ = 0.0, iC1_ = 0.0;

    std::array<double, 6> v_{}, vPrev_{};
    alignas(32) std::array<double, 8> xj_{};
    double j5_ = 0.0, j6_ = 0.0, j7_ = 0.0, j8_ = 0.0, vRef_ = 2.54;
    double iAbc_ = 0.0, iPrev_ = 0.0, logI_ = -11.0, ib5_ = 0.0;

    double rCin_ = 0.0, gStop_ = 0.0, rJ_ = 1.0, rc9_ = 1.0, gOut_ = 0.0;
    double s9_ = 0.0, eCin_ = 0.0;
    long long failed_ = 0;
    int worst_ = 0;
};

} // namespace dsp::circuits::pedals
