#pragma once

#include "dsp/circuits/pedals/LampModulator.h"
#include "dsp/circuits/pedals/PedalPort.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/wdf/Double4.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace dsp::circuits::pedals {

/**
 * @brief Photo Vibe: four-stage phase shifter with photocells around one lamp, after the
 * Shin-ei Uni-Vibe (about 1968), with VOLUME, INTENSITY, SPEED, CHORUS / VIBRATO and CANCEL.
 *
 * Netlist, values and designators from the R.G. Keen drawing published by General Guitar
 * Gadgets (docs/reference-data/third-party-sources.md), 15 V for the signal path:
 *
 *  1. Input: R2 22k, R3 47k to ground, C1 1u. Preamp Q1 (R7 1.2M from R5 100k / C3 1u, bias R4 1.2M
 *     from the emitter of Q2), Q2 (R10 47k, R6 6.8k || C2 1u, C4 330p at its collector), Q3 (R11 4.7k,
 *     R9 3.3k + R8 1.2k); the tap of R9 / R8 is the emitter of Q1. Collector and emitter of Q3 carry
 *     the signal with opposite signs.
 *  2. Four phase shifters: a capacitor from the collector (C5 15n, C9 220n, C12 470p, C15 4.7n) and
 *     1u + photocell + 4.7k from the emitter meet at the next base. Behind each of the first three a
 *     Darlington (Q4 / Q5, Q6 / Q7, Q8 / Q9) with 4.7k at collector and emitter, biased by 100k / 47k
 *     through 100k, whose foot follows the emitter (1u): the base sees megohms. The foot
 *     loads the emitter, so the collector signal is 10 % larger than the emitter signal.
 *  3. Follower Q10 (68k / 47k, 100k, 22k).
 *  4. Output: CHORUS mixes the preamp emitter (C18 1u, R35 100k) with the shifted signal (C17 1u, R36
 *     100k); VIBRATO takes the shifted signal alone through R37 / R38 47k. VOLUME 100k audio.
 *  5. The sweep: LampModulator.h. CANCEL, the footswitch of the original, only turns the lamp
 *     off. The signal still runs through the pedal, with the photocells dark.
 *
 * Solver: one Newton iteration loop over all transistors with trapezoidal capacitors. The
 * circuit is a chain, so its nodal matrix is block tridiagonal: preamp (7 nodes), three stages
 * (4 nodes each), follower (2). It is eliminated from the input to the output. The one connection
 * beside the chain, the mixer between the emitters of Q3 and Q10 (200k), sees the other end by
 * linear extrapolation. The photocells follow the lamp in steps of 1/6 ms with a linear ramp in between.
 *
 * Documented assumptions:
 *  - Transistors 2SC539 / 2SC828 with Is 10 fA, current gain 250 (data sheet 130 .. 520), reverse
 *    gain 4, without Early effect and junction capacitances (C4 sets the bandwidth).
 *  - Lamp 12 V / 25 mA from the part list of the drawing; 200 ohm at the emitter of its driver,
 *    the value the drawing's author gives for the trimmer.
 *  - Photocells: resistance and speed fitted to the ranges measured on an original (Darabundit,
 *    Wedelich, Bischoff, DAFx 2019, table 1).
 */
class PhotoVibe {
public:
    enum class Mode { Chorus = 0, Vibrato = 1 };
    /// R2 + R3, the base of Q1 in parallel (its bias resistor is bootstrapped).
    static constexpr double kInputResistance = 68.0e3;

    PhotoVibe() noexcept {
        setSpeed(0.5f);
        setIntensity(0.5f);
        prepare(48000.0);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        divider_ = std::max(static_cast<int>(std::lround(sampleRate_ / 6000.0)), 1);
        lamp_.prepare(sampleRate_ / divider_);
        rampStep_ = 1.0 / divider_;
        updateOutput();
        reset();
    }

    /// Operating point without a signal, all coupling capacitors charged.
    void reset() noexcept {
        lamp_.reset();
        gFrom_ = gTo_ = lamp_.getConductance();
        tick_ = 0;
        p_ = {1.7, 1.7, 1.1, 1.1, 2.5, 1.8, 10.0};
        for (auto& st : q_) st = {4.7, 4.1, 3.5, 11.5};
        f_ = {6.0, 5.4};
        x_ = {0.6, 0.6, 0.65, 0.0, -5.0, -7.0, 0.62, 0.6, 0.6, 0.6, 0.65, 0.65, 0.65, -7.0, -7.0, -7.0};
        setCapacitors(0.0);
        s_ = {};
        sC_ = sL_ = jB_ = {};
        jDec_ = jE2_ = jC4_ = eCin_ = iOut_ = 0.0;
        pOld_ = p_;
        qOld_ = q_;
        fOld_ = f_;
        failed_ = 0;
        iterations_ = 0;
        for (int i = 0; i < 3; ++i) solve(0.0);         // the last step solves with settled junctions
        // Voltages held by the capacitors when no current flows.
        s_[S1] = -p_[B1];
        s_[SD] = p_[E3];
        s_[SF] = f_[1];
        setCapacitors(2.0 * sampleRate_);
        const double vP = 15.0 - kR5 * (15.0 - p_[C1]) / (kR5 + kR7);
        jDec_ = gC3_ * vP;
        jE2_ = gC2_ * p_[E2];
        jC4_ = gC4_ * p_[C2];
        for (size_t k = 0; k < 4; ++k) {
            const double c = k == 0 ? p_[C3] : q_[k - 1][3], e = k == 0 ? p_[E3] : q_[k - 1][2];
            const double b = k == 3 ? f_[0] : q_[k][0], em = k == 3 ? f_[1] : q_[k][2];
            sC_[k] = c - b;
            sL_[k] = e - b;
            const double foot = (kG13 * b + kFeed[k]) / (kG13 + kGDiv[k]);
            jB_[k] = gBoot_ * (foot - em);
        }
        pOld_ = p_;
        qOld_ = q_;
        fOld_ = f_;
    }

    /// SPEED [0, 1]: 0.8 .. 4 Hz.
    void setSpeed(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == speed_) return;
        speed_ = c;
        lamp_.setSpeed(static_cast<double>(c));
    }
    /// INTENSITY [0, 1]: swing of the lamp.
    void setIntensity(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == intensity_) return;
        intensity_ = c;
        lamp_.setIntensity(static_cast<double>(c));
    }
    /// VOLUME [0, 1].
    void setVolume(float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == volume_) return;
        volume_ = c;
        updateOutput();
    }
    void setMode(Mode m) noexcept {
        if (m == mode_) return;
        mode_ = m;
        updateOutput();
    }
    /// The footswitch of the original: lamp off.
    void setCancel(bool c) noexcept { if (c != lamp_.isCancelled()) lamp_.setCancel(c); }
    [[nodiscard]] float getSpeed() const noexcept { return speed_; }
    [[nodiscard]] float getIntensity() const noexcept { return intensity_; }
    [[nodiscard]] float getVolume() const noexcept { return volume_; }
    [[nodiscard]] Mode getMode() const noexcept { return mode_; }
    [[nodiscard]] bool isCancelled() const noexcept { return lamp_.isCancelled(); }

    void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        rLeak_ = std::max(static_cast<double>(rLeak), 1000.0);
        rStopper_ = std::max(static_cast<double>(rStopper), 0.0);
        cIn_ = std::max(static_cast<double>(cIn), 0.0);
        updateOutput();
    }

    // --- Electrical interface in the pedal chain ---
    [[nodiscard]] OutputPort getOutputPort() const noexcept {
        if (mode_ == Mode::Chorus) return {0.5 * kR35 + upper(), 2.0 * kC1u, std::max(lower(), 1.0)};
        // R37 / R38 with C17 behind them: 23.5k, below 2 Hz 47k.
        OutputPort port{0.5 * kR37 + upper(), 0.0, std::max(lower(), 1.0)};
        port.sections[0] = {0.5 * kR37, 4.0 * kC1u};
        return port;
    }
    /// Current a pedal behind getOutputPort() draws. It passes the emitters of Q3 and Q10, the
    /// collector of Q3 feeds its share into the phase stages again.
    void setOutputCurrent(double amps) noexcept { iOut_ = amps; }
    [[nodiscard]] float getOutputImpedance() const noexcept {
        const double up = (mode_ == Mode::Chorus ? 0.5 * kR35 : 0.5 * kR37) + upper(), lo = std::max(lower(), 1.0);
        return static_cast<float>(up * lo / (up + lo));
    }
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {static_cast<float>(kInputResistance), 0.0f}; }

    // --- Observers (tests) ---
    [[nodiscard]] const LampModulator& lamp() const noexcept { return lamp_; }
    /// Resistance of photocell k (0 .. 3).
    [[nodiscard]] double getCellResistance(size_t k) const noexcept { return kCell[k] / lamp_.getConductance(); }
    /// Preamp nodes: bases, emitters and collectors of Q1 .. Q3 in the order of the enum below.
    [[nodiscard]] const std::array<double, 7>& getPreampNodes() const noexcept { return p_; }
    /// Stage k: base of the first, base, emitter and collector of the second transistor.
    [[nodiscard]] const std::array<double, 4>& getStageNodes(size_t k) const noexcept { return q_[k]; }
    /// Base and emitter of Q10.
    [[nodiscard]] const std::array<double, 2>& getFollowerNodes() const noexcept { return f_; }
    [[nodiscard]] long long getFailedSolves() const noexcept { return failed_ + lamp_.getFailedSolves(); }
    [[nodiscard]] long long getIterations() const noexcept { return iterations_; }
    /// Tests: holds the photocells at a relative conductance (0: follow the lamp).
    void holdCells(double g) noexcept { held_ = g; }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        if (tick_ == 0) {
            gFrom_ = gTo_;
            gTo_ = lamp_.step();
        }
        const double f = (tick_ + 1) * rampStep_;
        if (++tick_ == divider_) tick_ = 0;
        const double g = held_ > 0.0 ? held_ : gFrom_ + f * (gTo_ - gFrom_);
        for (size_t k = 0; k < 4; ++k) gL_[k] = g / (kCell[k] + g * (4.7e3 + rc1u_));

        solve(static_cast<double>(vIn));
        commit(static_cast<double>(vIn));
        return static_cast<float>(solveOutput());
    }

private:
    using D4 = wdf::Double4;
    enum PreampNode : size_t { B1, C1, E2, E1, C2, E3, C3 };       // C1 = base of Q2, C2 = base of Q3
    enum StageNode : size_t { B, X, E, C };
    enum Memory : size_t { S1, SD, SF, kMemories };                // C1, C18, C17

    static constexpr double kSupply = 15.0, kVt = 0.02585, kIs = 1.0e-14, kBf = 250.0, kBr = 4.0;
    static constexpr double kC1u = 1.0e-6, kForward = 0.6;
    static constexpr double kR2 = 22.0e3, kR3 = 47.0e3, kR4 = 1.2e6, kR5 = 100.0e3, kR6 = 6.8e3, kR7 = 1.2e6;
    static constexpr double kR8 = 1.2e3, kR9 = 3.3e3, kR10 = 47.0e3, kR11 = 4.7e3, kC4 = 330.0e-12;
    static constexpr double kRc = 4.7e3, kG13 = 1.0 / 100.0e3, kR34 = 22.0e3;
    static constexpr double kR35 = 100.0e3, kR37 = 47.0e3, kVolumePot = 100.0e3;
    /// Collector capacitors C5, C9, C12, C15.
    static constexpr std::array<double, 4> kShift{15.0e-9, 220.0e-9, 470.0e-12, 4.7e-9};
    /// Base dividers: conductance and short-circuit current.
    static constexpr std::array<double, 4> kGDiv{1.0 / 100.0e3 + 1.0 / 47.0e3, 1.0 / 100.0e3 + 1.0 / 47.0e3,
                                                 1.0 / 100.0e3 + 1.0 / 47.0e3, 1.0 / 68.0e3 + 1.0 / 47.0e3};
    static constexpr std::array<double, 4> kFeed{15.0 / 100.0e3, 15.0 / 100.0e3, 15.0 / 100.0e3, 15.0 / 68.0e3};
    /// Photocells at the rated light of the lamp (ohm), from the measured averages and minima.
    static constexpr std::array<double, 4> kCell{15.6e3, 8.7e3, 10.3e3, 8.4e3};

    /// Junctions: base-emitter, then base-collector, in the order in which they are evaluated.
    enum Junction : size_t { BE1, BE2, BE3, BC1, BC2, BC3, BE10, BE4, BE6, BE8, BE5, BE7, BE9, BC5, BC7, BC9, kJunctions };

    struct Transistor { double gm, gr, jf, jr; };                  // slopes and currents at V = 0 of the tangents

    void setCapacitors(double K) noexcept {
        rc1u_ = K > 0.0 ? 1.0 / (K * kC1u) : 0.0;
        g1_ = K > 0.0 ? 1.0 / (kR2 * kR3 / (kR2 + kR3) + rc1u_) : 0.0;
        gC2_ = gC3_ = gBoot_ = K * kC1u;
        gC4_ = K * kC4;
        gDry_ = K > 0.0 ? 1.0 / (kR35 + rc1u_) : 0.0;
        g17_ = K > 0.0 ? 1.0 / rc1u_ : 0.0;
        for (size_t k = 0; k < 4; ++k) {
            gC_[k] = K * kShift[k];
            if (K == 0.0) gL_[k] = 0.0;
            const double sum = 1.0 / (kG13 + kGDiv[k] + gBoot_);
            footSum_[k] = sum;
            footBB_[k] = kG13 - kG13 * kG13 * sum;
            footBE_[k] = kG13 * gBoot_ * sum;
            footEE_[k] = gBoot_ - gBoot_ * gBoot_ * sum;
        }
        const double gP = 1.0 / kR5 + gC3_;
        gLoad7_ = 1.0 / (kR7 + 1.0 / gP);
        shareP_ = 1.0 / gP;
    }

    // --- Newton ---------------------------------------------------------------------------
    /// Limits the growth of a forward-biased junction: a blocked one starts at 0.6 V, from there on
    /// the current grows by at most the factor the linear step asks for.
    static inline double limitJunction(double vNew, double vOld) noexcept {
        if (vNew <= kForward || vNew - vOld <= 2.0 * kVt) return vNew;
        if (vOld < kForward) return kForward;
        return vOld + kVt * std::log(1.0 + (vNew - vOld) / kVt);
    }

    /// Adds a transistor to an augmented matrix (rows base, collector, emitter).
    template <class M>
    static inline void stamp(M& a, size_t rhs, size_t b, size_t c, size_t e, const Transistor& t) noexcept {
        const double gbe = t.gm / kBf, gbc = t.gr / kBr, jb = t.jf / kBf + t.jr / kBr, jt = t.jf - t.jr;
        a[b][b] += gbe + gbc;
        a[b][e] -= gbe;
        a[b][c] -= gbc;
        a[b][rhs] -= jb;
        a[c][b] += t.gm - t.gr - gbc;
        a[c][e] -= t.gm;
        a[c][c] += t.gr + gbc;
        a[c][rhs] -= jt - t.jr / kBr;
        a[e][b] -= t.gm - t.gr + gbe;
        a[e][e] += t.gm + gbe;
        a[e][c] -= t.gr;
        a[e][rhs] += jt + t.jf / kBf;
    }

    /// All node voltages of one sample.
    inline void solve(double vIn) noexcept {
        const auto p1 = p_;
        const auto q1 = q_;
        const auto f1 = f_;
        const auto last = junctions();
        // Start from the linear extrapolation of the last two solutions.
        for (size_t i = 0; i < 7; ++i) p_[i] = 2.0 * p1[i] - pOld_[i];
        for (size_t k = 0; k < 3; ++k) for (size_t i = 0; i < 4; ++i) q_[k][i] = 2.0 * q1[k][i] - qOld_[k][i];
        for (size_t i = 0; i < 2; ++i) f_[i] = 2.0 * f1[i] - fOld_[i];
        if (gBoot_ > 0.0) {
            const auto guess = junctions();
            for (size_t i = 0; i < kJunctions; ++i) x_[i] = limitJunction(guess[i], x_[i]);
        }
        pOld_ = p1;
        qOld_ = q1;
        fOld_ = f1;

        const double vSource = vIn * kR3 / (kR2 + kR3) - s_[S1];
        // Mixer: each emitter sees its own side exactly and the other one extrapolated.
        const double vPot = (eCin_ * gStop_ - iOut_) * rJ_ * gPot_;
        const double jN = chorus() ? vPot : 0.0, jW = chorus() ? 0.0 : vPot / (1.0 + kR37 * gTap_);
        const double jDry = gDry_ * (s_[SD] + iNN_ * (jN - gDry_ * s_[SD]) + iNW_ * (g17_ * (f_[1] - s_[SF]) + jW));
        const double jWet = g17_ * (s_[SF] + iWW_ * (jW - g17_ * s_[SF]) + iNW_ * (gDry_ * (p_[E3] - s_[SD]) + jN));
        const double feed7 = gLoad7_ * shareP_ * (kSupply / kR5 + jDec_);

        std::array<std::array<double, 4>, 4> foot{};      // bias foot of each stage: BB, BE, EE, and its current
        for (size_t k = 0; k < 4; ++k) foot[k] = {footBB_[k], footBE_[k], footEE_[k], (kFeed[k] + jB_[k]) * footSum_[k]};

        constexpr int kFree = 14;           // iterations with a limit for each junction
        constexpr double kLeast = 1.0e-6;   // stray conductance that a slow end may keep [S]
        double stray = 0.0, before = 0.0;
        std::array<double, 4> hold{};
        int it = 0;
        bool done = false;
        for (; it < 160; ++it) {
            alignas(32) std::array<double, kJunctions> e;
            const D4 inv = D4::all(1.0 / kVt), low = D4::all(-40.0);
            for (size_t k = 0; k < kJunctions; k += 4) {
                const D4 y = D4::load(x_.data() + k) * inv;
                whereGreater(y, low, exp(max(y, low))).store(e.data() + k);
            }
            const auto device = [&](size_t be, size_t bc) {
                Transistor t;
                t.gm = kIs * e[be] / kVt;
                t.jf = kIs * (e[be] - 1.0) - t.gm * x_[be];
                t.gr = kIs * e[bc] / kVt;
                t.jr = kIs * (e[bc] - 1.0) - t.gr * x_[bc];
                return t;
            };

            // Preamp: seven nodes, column 7 the next base, column 8 the right-hand side.
            alignas(32) std::array<std::array<double, 12>, 7> a{};
            a[B1][B1] = g1_ + 1.0 / kR4;
            a[B1][E2] = a[E2][B1] = -1.0 / kR4;
            a[B1][8] = g1_ * vSource;
            a[C1][C1] = gLoad7_ + stray;
            a[C1][8] = feed7 + stray * hold[0];
            a[E2][E2] = 1.0 / kR4 + 1.0 / kR6 + gC2_;
            a[E2][8] = jE2_;
            a[E1][E1] = 1.0 / kR8 + 1.0 / kR9;
            a[E1][E3] = a[E3][E1] = -1.0 / kR9;
            a[C2][C2] = 1.0 / kR10 + gC4_;
            a[C2][8] = kSupply / kR10 + jC4_;
            a[E3][E3] = 1.0 / kR9 + gDry_ * (1.0 - iNN_ * gDry_) + gL_[0];
            a[E3][7] = -gL_[0];
            a[E3][8] = jDry + gL_[0] * sL_[0];
            a[C3][C3] = 1.0 / kR11 + gC_[0];
            a[C3][7] = -gC_[0];
            a[C3][8] = kSupply / kR11 + gC_[0] * sC_[0];
            stamp(a, 8, B1, C1, E1, device(BE1, BC1));
            stamp(a, 8, C1, C2, E2, device(BE2, BC2));
            stamp(a, 8, C2, C3, E3, device(BE3, BC3));
            eliminate(a);

            // Last two nodes of a block as function of the next base: v = r - k v_base.
            struct Link { double kE, rE, kC, rC; };
            const auto coupling = [](const auto& e4, const auto& c4, size_t c, size_t next) {
                return Link{e4[next] - e4[c] * c4[next], e4[next + 1] - e4[c] * c4[next + 1], c4[next], c4[next + 1]};
            };
            auto link = coupling(a[E3], a[C3], C3, 7);

            alignas(32) std::array<std::array<std::array<double, 8>, 4>, 3> m{};   // stages: B X E C, next base, rhs
            for (size_t k = 0; k < 3; ++k) {
                auto& s = m[k];
                const double gc = gC_[k], gl = gL_[k], gcn = gC_[k + 1], gln = gL_[k + 1];
                s[B][B] = gc * (1.0 + link.kC) + gl * (1.0 + link.kE) + foot[k][0];
                s[B][E] = -foot[k][1];
                s[B][5] = gc * (link.rC - sC_[k]) + gl * (link.rE - sL_[k]) + kG13 * foot[k][3];
                s[E][B] = -foot[k][1];
                s[E][E] = 1.0 / kRc + foot[k][2] + gln;
                s[E][4] = -gln;
                s[E][5] = gln * sL_[k + 1] - jB_[k] + gBoot_ * foot[k][3];
                s[C][C] = 1.0 / kRc + gcn;
                s[C][4] = -gcn;
                s[C][5] = kSupply / kRc + gcn * sC_[k + 1];
                // First transistor: collector at the supply, always in the active region.
                const double gm = kIs * e[BE4 + k] / kVt, jf = kIs * (e[BE4 + k] - 1.0) - gm * x_[BE4 + k];
                const double gb = gm / kBf;
                s[B][B] += gb;
                s[B][X] -= gb;
                s[B][5] -= jf / kBf;
                s[X][B] -= gm + gb;
                s[X][X] += gm + gb + 1.0e-12 + stray;            // not floating when both transistors are off
                s[X][5] += jf + jf / kBf + stray * hold[k + 1];
                stamp(s, 5, X, C, E, device(BE5 + k, BC5 + k));
                eliminate(s);
                link = coupling(s[E], s[C], C, 4);
            }

            // Follower Q10.
            {
                const double gc = gC_[3], gl = gL_[3];
                const double gm = kIs * e[BE10] / kVt, jf = kIs * (e[BE10] - 1.0) - gm * x_[BE10], gb = gm / kBf;
                const double a00 = gc * (1.0 + link.kC) + gl * (1.0 + link.kE) + foot[3][0] + gb;
                const double a01 = -foot[3][1] - gb;
                const double a10 = -foot[3][1] - gm - gb;
                const double a11 = 1.0 / kR34 + foot[3][2] + gm + gb + g17_ * (1.0 - iWW_ * g17_);
                const double b0 = gc * (link.rC - sC_[3]) + gl * (link.rE - sL_[3]) + kG13 * foot[3][3] - jf / kBf;
                const double b1 = -jB_[3] + gBoot_ * foot[3][3] + jf + jf / kBf + jWet;
                const double det = 1.0 / (a00 * a11 - a01 * a10);
                f_[0] = (b0 * a11 - b1 * a01) * det;
                f_[1] = (a00 * b1 - a10 * b0) * det;
            }
            // Back to the input.
            double next = f_[0];
            for (size_t k = 3; k-- > 0;) {
                const auto& s = m[k];
                auto& v = q_[k];
                v[C] = s[C][5] - s[C][4] * next;
                v[E] = s[E][5] - s[E][4] * next - s[E][C] * v[C];
                v[X] = s[X][5] - s[X][4] * next - s[X][E] * v[E] - s[X][C] * v[C];
                v[B] = s[B][5] - s[B][4] * next - s[B][X] * v[X] - s[B][E] * v[E] - s[B][C] * v[C];
                next = v[B];
            }
            for (size_t r = 7; r-- > 0;) {
                double v = a[r][8] - a[r][7] * next;
                for (size_t c = r + 1; c < 7; ++c) v -= a[r][c] * p_[c];
                p_[r] = v;
            }

            const auto want = junctions();
            if (it == kFree) {
                // Hard overload: Q1 and Q2 or a splitter flip between two states. Follow the flip in
                // small steps with a stray capacitance at the high-impedance nodes, from the last sample on.
                for (size_t i = 0; i < kJunctions; ++i) x_[i] = std::min(last[i], kForward + 0.2);
                hold = {p1[C1], q1[0][X], q1[1][X], q1[2][X]};
                stray = 1.0e-4;
                continue;
            }
            const bool slow = it > kFree;
            double share = 1.0, step = 0.0;
            if (slow) for (size_t i = 0; i < kJunctions; ++i) {
                const double way = want[i] - x_[i], room = std::max(0.1, kForward - 0.1 - x_[i]);
                if (way > room) share = std::min(share, room / way);
            }
            for (size_t i = 0; i < kJunctions; ++i) {
                const double y = slow ? x_[i] + share * (want[i] - x_[i]) : limitJunction(want[i], x_[i]);
                // A junction that stays blocked does not decide about convergence.
                if (y > 0.2 || x_[i] > 0.2) step = std::max(step, std::abs(y - x_[i]) + std::abs(y - want[i]));
                x_[i] = y;
            }
            if (slow) {
                // The stray capacitance goes away as the steps get small, and is not in the result.
                const std::array<double, 4> now{p_[C1], q_[0][X], q_[1][X], q_[2][X]};
                double drift = 0.0;
                for (size_t k = 0; k < 4; ++k) {
                    drift = std::max(drift, std::abs(now[k] - hold[k]));
                    hold[k] += share * (now[k] - hold[k]);
                }
                const double least = it < 80 ? 0.0 : kLeast;
                const bool settled = step < 5.0e-5 && (stray == 0.0 || (stray <= kLeast && drift < 1.0e-4));
                if (step < 0.02) stray = stray > 1.0e-7 ? std::max(least, 0.2 * stray) : least;
                else if (step > 0.1 && step > 0.5 * before) stray = std::min(1.0e-3, 4.0 * std::max(stray, 1.0e-7));
                before = step;
                if (!settled) continue;
            }
            // The solution carries the last step to first order: its error is step^2 / 2 V_T.
            if (step < 5.0e-5) { done = std::isfinite(f_[1]); break; }
        }
        if (!done) ++failed_;
        iterations_ += it + 1;
    }

    /// Gauss elimination to a unit upper triangle (diagonally dominant: no pivoting needed). Works on
    /// whole vectors: what is left of the pivot column in a row is not used any more.
    template <size_t N, size_t M>
    static inline void eliminate(std::array<std::array<double, M>, N>& a) noexcept {
        static_assert(M % 4 == 0);
        for (size_t c = 0; c < N; ++c) {
            const D4 piv = D4::all(1.0 / a[c][c]);
            std::array<D4, M / 4> top;
            for (size_t k = c / 4; k < M / 4; ++k) (top[k] = D4::load(&a[c][4 * k]) * piv).store(&a[c][4 * k]);
            for (size_t r = c + 1; r < N; ++r) {
                const D4 f = D4::all(a[r][c]);
                for (size_t k = c / 4; k < M / 4; ++k) (D4::load(&a[r][4 * k]) - f * top[k]).store(&a[r][4 * k]);
            }
        }
    }

    [[nodiscard]] std::array<double, kJunctions> junctions() const noexcept {
        const auto& p = p_;
        const auto& q = q_;
        return {p[B1] - p[E1], p[C1] - p[E2], p[C2] - p[E3], p[B1] - p[C1],
                p[C1] - p[C2], p[C2] - p[C3], f_[0] - f_[1], q[0][B] - q[0][X],
                q[1][B] - q[1][X], q[2][B] - q[2][X], q[0][X] - q[0][E], q[1][X] - q[1][E],
                q[2][X] - q[2][E], q[0][X] - q[0][C], q[1][X] - q[1][C], q[2][X] - q[2][C]};
    }

    /// Capacitor states after a solved sample.
    inline void commit(double vIn) noexcept {
        s_[S1] += 2.0 * rc1u_ * g1_ * (vIn * kR3 / (kR2 + kR3) - s_[S1] - p_[B1]);
        const double vP = shareP_ * (kSupply / kR5 + jDec_ + gLoad7_ * (p_[C1] - shareP_ * (kSupply / kR5 + jDec_)));
        jDec_ = 2.0 * gC3_ * vP - jDec_;
        jE2_ = 2.0 * gC2_ * p_[E2] - jE2_;
        jC4_ = 2.0 * gC4_ * p_[C2] - jC4_;
        for (size_t k = 0; k < 4; ++k) {
            const double c = k == 0 ? p_[C3] : q_[k - 1][C], e = k == 0 ? p_[E3] : q_[k - 1][E];
            const double b = k == 3 ? f_[0] : q_[k][B], em = k == 3 ? f_[1] : q_[k][E];
            sC_[k] = 2.0 * (c - b) - sC_[k];
            sL_[k] += 2.0 * rc1u_ * gL_[k] * (e - b - sL_[k]);
            const double foot = (kG13 * b + kFeed[k] + gBoot_ * em + jB_[k]) * footSum_[k];
            jB_[k] = 2.0 * gBoot_ * (foot - em) - jB_[k];
        }
    }

    // --- Mixer, CHORUS / VIBRATO, VOLUME and the input it drives ---------------------------
    [[nodiscard]] bool chorus() const noexcept { return mode_ == Mode::Chorus; }
    [[nodiscard]] double lower() const noexcept { return kVolumePot * taper::audio(static_cast<double>(volume_)); }
    [[nodiscard]] double upper() const noexcept { return kVolumePot - lower(); }
    void updateOutput() noexcept {
        const double K = 2.0 * sampleRate_;
        setCapacitors(K);
        const bool pole = cIn_ >= 1.0e-13;
        rCin_ = pole ? 1.0 / (K * cIn_) : 0.0;
        gStop_ = pole ? 1.0 / (rStopper_ + rCin_) : 0.0;
        const double low = lower();
        rJ_ = low > 0.0 ? 1.0 / (1.0 / low + 1.0 / rLeak_ + gStop_) : 0.0;
        gPot_ = 1.0 / (upper() + rJ_);
        // Nodes N (R35, R36) and W (C17, R36, R37); M is the tap of R37 / R38.
        gTap_ = 1.0 / kR37 + (chorus() ? 0.0 : gPot_);
        const double gW = 1.0 / (kR37 + 1.0 / gTap_);
        const double gNN = gDry_ + 1.0 / kR35 + (chorus() ? gPot_ : 0.0);
        const double gWW = g17_ + 1.0 / kR35 + gW;
        const double inv = 1.0 / (gNN * gWW - 1.0 / (kR35 * kR35));
        iNN_ = gWW * inv;
        iWW_ = gNN * inv;
        iNW_ = inv / kR35;
    }
    /// Returns the voltage at the driven input (the grid or the jack).
    inline double solveOutput() noexcept {
        const double vJ0 = eCin_ * gStop_ * rJ_;                     // open jack voltage from the charge of C_in
        const double shareM = 1.0 / (1.0 + kR37 * gTap_), jPot = gPot_ * vJ0;
        const double jN = gDry_ * (p_[E3] - s_[SD]) + (chorus() ? jPot : 0.0);
        const double jW = g17_ * (f_[1] - s_[SF]) + (chorus() ? 0.0 : jPot * shareM);
        const double vN = iNN_ * jN + iNW_ * jW, vW = iNW_ * jN + iWW_ * jW;
        const double vM = shareM * (vW + (chorus() ? 0.0 : jPot * kR37));      // tap of R37 / R38
        s_[SD] += 2.0 * rc1u_ * gDry_ * (p_[E3] - s_[SD] - vN);
        s_[SF] += 2.0 * (f_[1] - s_[SF] - vW);
        const double vJack = vJ0 + rJ_ * gPot_ * ((chorus() ? vN : vM) - vJ0);
        if (gStop_ == 0.0) return vJack;
        const double iC = (vJack - eCin_) * gStop_;
        const double vGrid = eCin_ + rCin_ * iC;
        eCin_ += 2.0 * rCin_ * iC;
        return vGrid;
    }

    double sampleRate_ = 48000.0;
    float speed_ = -1.0f, intensity_ = -1.0f, volume_ = 0.5f;
    Mode mode_ = Mode::Chorus;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;

    LampModulator lamp_;
    int divider_ = 8, tick_ = 0;
    double rampStep_ = 0.125, gFrom_ = 0.01, gTo_ = 0.01, held_ = 0.0;

    // Companion conductances.
    double rc1u_ = 0.0, g1_ = 0.0, gC2_ = 0.0, gC3_ = 0.0, gC4_ = 0.0, gBoot_ = 0.0, gDry_ = 0.0, g17_ = 0.0;
    double gLoad7_ = 0.0, shareP_ = 0.0;
    std::array<double, 4> gC_{}, gL_{}, footSum_{}, footBB_{}, footBE_{}, footEE_{};
    // Histories: voltages of series capacitors, currents of capacitors to ground.
    std::array<double, kMemories> s_{};
    std::array<double, 4> sC_{}, sL_{}, jB_{};
    double jDec_ = 0.0, jE2_ = 0.0, jC4_ = 0.0;

    std::array<double, 7> p_{}, pOld_{};
    std::array<std::array<double, 4>, 3> q_{}, qOld_{};
    std::array<double, 2> f_{}, fOld_{};
    alignas(32) std::array<double, kJunctions> x_{};

    double rCin_ = 0.0, gStop_ = 0.0, rJ_ = 1.0, gPot_ = 0.0, gTap_ = 0.0, iNN_ = 0.0, iWW_ = 0.0, iNW_ = 0.0;
    double eCin_ = 0.0, iOut_ = 0.0;
    long long failed_ = 0, iterations_ = 0;
};

} // namespace dsp::circuits::pedals
