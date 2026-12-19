#pragma once

#include "ClassA30PhaseInverter.h"
#include "ClassA30PowerSupply.h"
#include "EL84DataSheet.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Vox AC30/6 output section, JMI OS/065 issue 4 (11-9-64).
 *
 *  - Top Boost network / channel mixer / ECC83 long-tailed pair / grid coupling /
 *    Cut: ClassA30PhaseInverter (one nodal network, see there).
 *  - 4x EL84 (V3+V5 on one side, V4+V6 on the other), each with its own 1k5 grid
 *    stopper and 100 R screen resistor (R25,R26,R29,R30) to the 320 V node.
 *  - Common cathode bias R24 50 R || C11 250 uF ("10 V quiescent, 12.5 V at 30 W").
 *  - Output transformer: 4 k anode-to-anode, 8 R tap; ideal (no leakage,
 *    magnetising, loss or core data exists for the Woden/Albion parts).
 *  - No negative feedback (the blue-pen "neg feedback 1M + 0.1uF" on the sheet is a
 *    later handwritten addition and not modelled).
 *  - HT supply: ClassA30PowerSupply (GZ34, 16 uF, choke, 16 uF, 22k/8u, 22k/8u, 10k/32u).
 *    Sag, bias shift and rail ripple are produced by these parts; there is no
 *    sag envelope.
 *  - Speaker load: the voice coil Re/Le of the selected cabinet in series with the
 *    speaker back-EMF, solved together with the valves.
 *
 * Inputs: in "Top Boost" mode (AC30 preamp linked) vIn is the AC voltage at the
 * V2b cathode follower and the Top Boost network belongs to this solve. In
 * hybrid rigs vIn is a foreign preamp output fed through R9 220k into the mixer.
 * Master: the AC30/6 has none; RigManager keeps it at 1.0 with the AC30 preamp.
 * setMaster() is a NON-ORIGINAL ideal attenuator on the input, used only in hybrid
 * rigs (1.0 = original circuit).
 */
class PowerampEL84 {
public:
    static constexpr double kZaa = 4000.0;     // T1 anode-to-anode
    static constexpr double kTap = 8.0;        // 8 R output tap
    static constexpr double kRk = 50.0;        // R24
    static constexpr double kCk = 250.0e-6;    // C11
    static constexpr double kRscreen = 100.0;  // per valve
    /// Anode-to-anode shunt capacitance (EL84 outputs + OT winding). NOT from the AC30
    /// documents: no OT capacitance data exists. It is the only path for the load
    /// inductance's current when a pentode side cuts off; without it the ideal model
    /// produces flyback of several kV. 200 pF a-a is a typical guitar-OT value and puts
    /// the resonance with the voice-coil inductance above 20 kHz. Sourced part: EL84
    /// Ca = 6.5 pF (Philips sheet), two valves per side in series a-a = 6.5 pF; the
    /// winding share is not documented. Issue #44: with the voice-coil inductance it
    /// sets the cut-off flyback at heavy drive (peaks up to 10 % different for
    /// 50..800 pF), but below 5 kHz the output changes by -41 dB or less.
    static constexpr double kPrimaryCaa = 200.0e-12;
    /// Anode-to-anode core-loss resistance. NOT from the AC30 documents either: it is
    /// what damps the ringing of kPrimaryCaa with the voice-coil inductance while both
    /// sides are cut off (without it the tank rings with Q ~ 10 at ~25 kHz). 50k a-a
    /// is a typical small guitar OT value (about 100 R at the 8 R tap).
    static constexpr double kPrimaryRcore = 50.0e3;

    PowerampEL84() noexcept { updateRatio(); prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        pi_.prepare(sampleRate_);
        // The HT supply (mains ripple, sag) runs at about 48 kHz; its rails are
        // interpolated linearly for the oversampled valve solve (one supply step delay).
        supplyDiv_ = std::max(1, static_cast<int>(std::lround(sampleRate_ / 48000.0)));
        supply_.prepare(sampleRate_ / supplyDiv_);
        reset();
    }

    void reset() noexcept {
        // DC operating point: PI + output valves + supply, iterated to consistency.
        supply_.resetState();
        double vPi = 290.0, vScreen = 320.0, vRaw = 330.0, vk = 10.0;
        ClassA30PowerSupply::Loads loads{0.18, 0.02, 1.3e-3, preampV1Current_, preampTbCurrent_, vibTremCurrent_};
        for (int round = 0; round < 4; ++round) {
            pi_.resetToOperatingPoint(vPi, vk);
            const auto& o = pi_.last();
            // output valves at DC: balanced, secondary 0 V
            vk = solveDc(o.gridPin1, o.gridPin2, o.gridCurrent1, o.gridCurrent2, vRaw, vScreen);
            loads = {plateCurrent_, screenCurrent_, o.supplyCurrent, preampV1Current_, preampTbCurrent_, vibTremCurrent_};
            supply_.settle(loads, round == 0 ? 0.8 : 0.3);
            const auto r = supply_.getRails();
            vPi = r.phaseInverter; vScreen = r.screen; vRaw = r.raw;
        }
        pi_.resetToOperatingPoint(vPi, vk);
        vk_ = vk; vkCap_ = vk; ikCap_ = 0.0;
        vs_ = 0.0; iLoad_ = 0.0; vLoadL_ = 0.0; iShunt_ = 0.0;
        rails_ = supply_.getRails();
        loads_ = loads;
        supply_.prepare(sampleRate_ / supplyDiv_);
        railsPrev_ = railsNext_ = rails_;
        loadAcc_ = {};
        supplyPhase_ = 0;
    }

    // --- Controls ---
    inline void setMaster(float master) noexcept { master_ = std::clamp(master, 0.0f, 1.0f); }
    /// Cut [0..1]: 0 = open (VR3 at 250k), 1 = maximum cut.
    inline void setCut(float cut) noexcept { cut_ = std::clamp(cut, 0.0f, 1.0f); pi_.setCut(cut_); }
    inline void setToneUnitTreble(float t) noexcept { pi_.setTreble(t); }
    inline void setToneUnitBass(float b) noexcept { pi_.setBass(b); }
    /// true: vIn is the Top Boost cathode-follower voltage (AC30 preamp linked).
    inline void setToneUnitSource(bool linked, double cfOutputResistance = 650.0) noexcept {
        toneUnitLinked_ = linked; pi_.setSourceResistance(cfOutputResistance);
    }
    /// Voice-coil load of the connected speaker (8 R tap).
    inline void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(0.5, re); le_ = std::max(0.0, le); }
    /// DC currents of the preamp valves on the 290 V nodes (A), for the supply.
    inline void setPreampCurrents(double v1, double toneUnit) noexcept { preampV1Current_ = v1; preampTbCurrent_ = toneUnit; }
    /// Current drawn by the Vib/Trem section (V7, V8, V9) from node B (A).
    inline void setVibTremCurrent(double i) noexcept { vibTremCurrent_ = i; }
    /// Normal (VR1) and Vib/Trem (VR4) volume rotation [0..1].
    inline void setChannelVolumes(double normal, double vibTrem) noexcept { pi_.setChannelVolumes(normal, vibTrem); }
    /// Pot-top voltages of the Normal and Vib/Trem channels for the next sample.
    inline void setChannelSources(double normalTop, double vibTop) noexcept { pi_.setChannelSources(normalTop, vibTop); }

    [[nodiscard]] inline float getMaster() const noexcept { return master_; }
    [[nodiscard]] inline float getCut() const noexcept { return cut_; }
    [[nodiscard]] inline bool isToneUnitLinked() const noexcept { return toneUnitLinked_; }
    [[nodiscard]] inline float getCathodeVoltage() const noexcept { return static_cast<float>(vk_); }
    [[nodiscard]] inline float getSupplyVoltage() const noexcept { return static_cast<float>(rails_.raw); }
    [[nodiscard]] inline float getScreenNodeVoltage() const noexcept { return static_cast<float>(rails_.screen); }
    [[nodiscard]] inline float getSagVoltage() const noexcept { return static_cast<float>(rails_.raw); }
    [[nodiscard]] const ClassA30PowerSupply::Rails& getRails() const noexcept { return rails_; }
    [[nodiscard]] const ClassA30PhaseInverter& getPhaseInverter() const noexcept { return pi_; }
    [[nodiscard]] ClassA30PhaseInverter& getPhaseInverter() noexcept { return pi_; }
    [[nodiscard]] const ClassA30PowerSupply& getSupply() const noexcept { return supply_; }
    [[nodiscard]] double getPlateCurrent() const noexcept { return plateCurrent_; }
    [[nodiscard]] double getScreenCurrent() const noexcept { return screenCurrent_; }
    [[nodiscard]] double getLoadCurrent() const noexcept { return iLoad_; }
    [[nodiscard]] int getLastOutputIterations() const noexcept { return outputIterations_; }
    [[nodiscard]] double getPlateVoltage(int side) const noexcept { return side == 0 ? va1_ : va2_; }
    [[nodiscard]] double getScreenVoltage(int side) const noexcept { return side == 0 ? s1_ : s2_; }

    /**
     * @param vIn input (see class comment), volts
     * @param backEMF speaker back-EMF held from the acoustic stage, volts
     * @return secondary (speaker terminal) voltage
     */
    [[nodiscard]] inline float processSample(float vIn, float backEMF = 0.0f) noexcept {
        const double x = static_cast<double>(vIn) * master_;
        const auto& o = toneUnitLinked_ ? pi_.process(x, rails_.phaseInverter, vk_)
                                        : pi_.processHybrid(x, rails_.phaseInverter, vk_);
        solveOutput(o, rails_.raw, rails_.screen, static_cast<double>(backEMF));
        loads_ = {plateCurrent_, screenCurrent_, o.supplyCurrent, preampV1Current_, preampTbCurrent_, vibTremCurrent_};
        stepSupply();
        return static_cast<float>(vs_);
    }

    /// The load is part of the solve, so no extra Thevenin back-EMF term is added downstream.
    static constexpr float kLoadImpedance = 0.0f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

private:
    void stepSupply() noexcept {
        loadAcc_.plate += loads_.plate; loadAcc_.screen += loads_.screen;
        loadAcc_.phaseInverter += loads_.phaseInverter;
        if (++supplyPhase_ >= supplyDiv_) {
            const double k = 1.0 / supplyDiv_;
            const ClassA30PowerSupply::Loads avg{loadAcc_.plate * k, loadAcc_.screen * k, loadAcc_.phaseInverter * k,
                                             preampV1Current_, preampTbCurrent_, vibTremCurrent_};
            railsPrev_ = railsNext_;
            railsNext_ = supply_.process(avg);
            loadAcc_ = {};
            supplyPhase_ = 0;
        }
        const double f = static_cast<double>(supplyPhase_ + 1) / supplyDiv_;
        auto lerp = [f](double a, double b) { return a + f * (b - a); };
        rails_.raw = lerp(railsPrev_.raw, railsNext_.raw);
        rails_.screen = lerp(railsPrev_.screen, railsNext_.screen);
        rails_.phaseInverter = lerp(railsPrev_.phaseInverter, railsNext_.phaseInverter);
        rails_.v1 = lerp(railsPrev_.v1, railsNext_.v1);
        rails_.toneUnit = lerp(railsPrev_.toneUnit, railsNext_.toneUnit);
        rails_.vibTrem = lerp(railsPrev_.vibTrem, railsNext_.vibTrem);
        rails_.chokeCurrent = railsNext_.chokeCurrent;
        rails_.rectifierCurrent = railsNext_.rectifierCurrent;
    }

    void updateRatio() noexcept { a_ = 0.5 * std::sqrt(kZaa / kTap); }

    double solveDc(double g1, double g2, double ig1, double ig2, double vRaw, double vScreen) noexcept {
        double vk = vk_ > 1.0 ? vk_ : 10.0, s1 = vScreen, s2 = vScreen;
        for (int it = 0; it < 60; ++it) {
            const auto t1 = valve_.evaluate(g1 - vk, s1 - vk, vRaw - vk);
            const auto t2 = valve_.evaluate(g2 - vk, s2 - vk, vRaw - vk);
            const double ik = 2.0 * (t1.ia + t1.ig2 + t2.ia + t2.ig2) + ig1 + ig2;
            const double F0 = ik - vk / kRk;
            const double F1 = s1 - (vScreen - kRscreen * t1.ig2);
            const double F2 = s2 - (vScreen - kRscreen * t2.ig2);
            const double dik_dvk = -2.0 * (t1.dIa_dVg + t1.dIa_dVs + t1.dIa_dVa + t1.dIs_dVg + t1.dIs_dVs + t1.dIs_dVa
                                         + t2.dIa_dVg + t2.dIa_dVs + t2.dIa_dVa + t2.dIs_dVg + t2.dIs_dVs + t2.dIs_dVa);
            double J[3][3] = {{dik_dvk - 1.0 / kRk, 2.0 * (t1.dIa_dVs + t1.dIs_dVs), 2.0 * (t2.dIa_dVs + t2.dIs_dVs)},
                              {-kRscreen * (t1.dIs_dVg + t1.dIs_dVs + t1.dIs_dVa), 1.0 + kRscreen * t1.dIs_dVs, 0.0},
                              {-kRscreen * (t2.dIs_dVg + t2.dIs_dVs + t2.dIs_dVa), 0.0, 1.0 + kRscreen * t2.dIs_dVs}};
            double F[3] = {F0, F1, F2}, d[3];
            solve3(J, F, d);
            vk -= d[0]; s1 -= d[1]; s2 -= d[2];
            if (std::abs(d[0]) + std::abs(d[1]) + std::abs(d[2]) < 1.0e-10) break;
        }
        const auto t1 = valve_.evaluate(g1 - vk, s1 - vk, vRaw - vk);
        const auto t2 = valve_.evaluate(g2 - vk, s2 - vk, vRaw - vk);
        plateCurrent_ = 2.0 * (t1.ia + t2.ia);
        screenCurrent_ = 2.0 * (t1.ig2 + t2.ig2);
        s1_ = s1; s2_ = s2; va1_ = va2_ = vRaw;
        return vk;
    }

    void solveOutput(const ClassA30PhaseInverter::Output& o, double vct, double vScreen, double emf) noexcept {
        const double T = 1.0 / sampleRate_;
        // series Re-Le load with back-EMF: i = gq*(vs - emf) + hq.
        // Backward Euler: the pentodes are current sources, and a trapezoidal inductor
        // fed by a switching current source rings at Nyquist (anode swings of kV).
        // BE damps that; its in-band impedance error is < 1.5 % at 10 kHz, 192 kHz.
        double gq, hq;
        if (le_ > 0.0) {
            const double h = T / le_;
            gq = h / (1.0 + h * re_);
            hq = iLoad_ / (1.0 + h * re_);
        } else { gq = 1.0 / re_; hq = 0.0; }
        const double gC = 2.0 * kCk * sampleRate_;
        const double Jk = gC * vkCap_ + ikCap_;
        // primary shunt capacitance, referred to the secondary (trapezoidal)
        const double gSh = 2.0 * shuntC_ * sampleRate_;
        const double jSh = gSh * vs_ + iShunt_;
        const double gCore = (kZaa / kTap) / kPrimaryRcore; // core loss referred to the secondary: R_sec = Rcore * kTap / kZaa
        // grid pins move with the cathode only through the PI solve (previous cathode voltage);
        // keep their absolute values for this sample.
        const double g1 = o.gridPin1, g2 = o.gridPin2;
        const double igSum = o.gridCurrent1 + o.gridCurrent2;
        EL84DataSheet::Result t1{}, t2{};
        double F[4], J[4][4];
        // residual and Jacobian at (vs, vk, s1, s2); returns a volt-scaled residual norm
        auto evalAt = [&](double vs, double vk, double s1, double s2) noexcept {
            const double va1 = vct - a_ * vs, va2 = vct + a_ * vs;
            t1 = valve_.evaluate(g1 - vk, s1 - vk, va1 - vk);
            t2 = valve_.evaluate(g2 - vk, s2 - vk, va2 - vk);
            F[0] = a_ * 2.0 * (t1.ia - t2.ia) - (gq * (vs - emf) + hq) - (gSh * vs - jSh) - gCore * vs;
            F[1] = 2.0 * (t1.ia + t1.ig2 + t2.ia + t2.ig2) + igSum - (vk / kRk + gC * vk - Jk);
            F[2] = s1 - (vScreen - kRscreen * t1.ig2);
            F[3] = s2 - (vScreen - kRscreen * t2.ig2);
            const double s1k = t1.dIa_dVg + t1.dIa_dVs + t1.dIa_dVa, s2k = t2.dIa_dVg + t2.dIa_dVs + t2.dIa_dVa;
            const double q1k = t1.dIs_dVg + t1.dIs_dVs + t1.dIs_dVa, q2k = t2.dIs_dVg + t2.dIs_dVs + t2.dIs_dVa;
            J[0][0] = 2.0 * a_ * (-a_ * t1.dIa_dVa - a_ * t2.dIa_dVa) - gq - gSh - gCore;
            J[0][1] = -2.0 * a_ * (s1k - s2k);
            J[0][2] = 2.0 * a_ * t1.dIa_dVs;
            J[0][3] = -2.0 * a_ * t2.dIa_dVs;
            J[1][0] = 2.0 * (-a_ * (t1.dIa_dVa + t1.dIs_dVa) + a_ * (t2.dIa_dVa + t2.dIs_dVa));
            J[1][1] = -2.0 * (s1k + q1k + s2k + q2k) - 1.0 / kRk - gC;
            J[1][2] = 2.0 * (t1.dIa_dVs + t1.dIs_dVs);
            J[1][3] = 2.0 * (t2.dIa_dVs + t2.dIs_dVs);
            // F2 = s1 - vScreen + R*ig2(va1 = vct - a vs) -> dF2/dvs = -R*a*dIs_dVa
            J[2][0] = -kRscreen * a_ * t1.dIs_dVa; J[2][1] = -kRscreen * q1k; J[2][2] = 1.0 + kRscreen * t1.dIs_dVs; J[2][3] = 0.0;
            J[3][0] = kRscreen * a_ * t2.dIs_dVa;  J[3][1] = -kRscreen * q2k; J[3][2] = 0.0; J[3][3] = 1.0 + kRscreen * t2.dIs_dVs;
            return 10.0 * std::abs(F[0]) + kRk * std::abs(F[1]) + std::abs(F[2]) + std::abs(F[3]);
        };
        // Newton with backtracking: near the anode knee (one valve bottoming while the
        // load inductance holds its current) plain Newton can cycle without converging.
        double vs = vs_, vk = vk_, s1 = s1_, s2 = s2_;
        double r = evalAt(vs, vk, s1, s2);
        outputIterations_ = 0;
        for (int it = 0; it < 30 && r > 1.0e-9; ++it) {
            ++outputIterations_;
            double Jm[4][4], Fm[4] = {F[0], F[1], F[2], F[3]}, d[4];
            for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) Jm[i][k] = J[i][k];
            solve4(Jm, Fm, d);
            d[0] = std::clamp(d[0], -40.0, 40.0); d[1] = std::clamp(d[1], -4.0, 4.0);
            d[2] = std::clamp(d[2], -40.0, 40.0); d[3] = std::clamp(d[3], -40.0, 40.0);
            double lambda = 1.0, rTry = 0.0;
            for (int bt = 0; bt < 12; ++bt) {
                rTry = evalAt(vs - lambda * d[0], vk - lambda * d[1], s1 - lambda * d[2], s2 - lambda * d[3]);
                if (rTry < r || bt == 11) break;
                lambda *= 0.5;
            }
            vs -= lambda * d[0]; vk -= lambda * d[1]; s1 -= lambda * d[2]; s2 -= lambda * d[3];
            r = rTry;
            // remaining error after a 1e-4 V full step is of order 1e-8 V (quadratic convergence)
            if (lambda == 1.0 && std::abs(d[0]) + std::abs(d[1]) + std::abs(d[2]) + std::abs(d[3]) < 1.0e-4) break;
        }
        const double va1 = vct - a_ * vs, va2 = vct + a_ * vs;
        // commit
        const double iL = gq * (vs - emf) + hq;
        iShunt_ = gSh * vs - jSh;
        vLoadL_ = vs - emf - re_ * iL;
        iLoad_ = iL;
        ikCap_ = gC * (vk - vkCap_) - ikCap_;
        vkCap_ = vk;
        vs_ = vs; vk_ = vk; s1_ = s1; s2_ = s2; va1_ = va1; va2_ = va2;
        plateCurrent_ = 2.0 * (t1.ia + t2.ia);
        screenCurrent_ = 2.0 * (t1.ig2 + t2.ig2);
    }

    template <int n>
    static void solveN(double A[n][n], double b[n], double x[n]) noexcept {
        for (int c = 0; c < n; ++c) {
            int p = c; for (int r = c + 1; r < n; ++r) if (std::abs(A[r][c]) > std::abs(A[p][c])) p = r;
            if (p != c) { for (int k = 0; k < n; ++k) std::swap(A[c][k], A[p][k]); std::swap(b[c], b[p]); }
            const double inv = 1.0 / A[c][c];
            for (int r = c + 1; r < n; ++r) { const double f = A[r][c] * inv; for (int k = c; k < n; ++k) A[r][k] -= f * A[c][k]; b[r] -= f * b[c]; }
        }
        for (int r = n - 1; r >= 0; --r) { double s = b[r]; for (int k = r + 1; k < n; ++k) s -= A[r][k] * x[k]; x[r] = s / A[r][r]; }
    }
    static void solve3(double A[3][3], double b[3], double x[3]) noexcept { solveN<3>(A, b, x); }
    static void solve4(double A[4][4], double b[4], double x[4]) noexcept { solveN<4>(A, b, x); }

    const EL84DataSheet::Table& valve_ = EL84DataSheet::Table::shared();
    double sampleRate_ = 48000.0;
    float master_ = 1.0f;
    float cut_ = 0.0f;
    bool toneUnitLinked_ = false;
    double a_ = 11.180339887498949;
    double re_ = 6.2, le_ = 0.0004;
    double preampV1Current_ = 1.07e-3;   // V1 both halves, 1.6 V across 1k5 (OS/065)
    double preampTbCurrent_ = 4.3e-3;    // V2a 1.65 V/1k5 + V2b 180 V/56k (OS/010)
    double vibTremCurrent_ = 4.8e-3;     // V7 + V8 + V9 from node B (operating point of ClassA30VibTrem)

    ClassA30PhaseInverter pi_;
    ClassA30PowerSupply supply_;
    ClassA30PowerSupply::Rails rails_{};
    ClassA30PowerSupply::Loads loads_{};
    ClassA30PowerSupply::Rails railsPrev_{}, railsNext_{};
    ClassA30PowerSupply::Loads loadAcc_{};
    int supplyDiv_ = 1, supplyPhase_ = 0;

    double vs_ = 0.0, vk_ = 10.0, s1_ = 320.0, s2_ = 320.0, va1_ = 330.0, va2_ = 330.0;
    double vkCap_ = 10.0, ikCap_ = 0.0;
    double iLoad_ = 0.0, vLoadL_ = 0.0;
    int outputIterations_ = 0;
    double shuntC_ = kPrimaryCaa * (kZaa / kTap), iShunt_ = 0.0;
    double plateCurrent_ = 0.0, screenCurrent_ = 0.0;
};

} // namespace dsp::circuits::poweramps
