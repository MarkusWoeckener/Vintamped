#pragma once

#include "ClassA15Network.h"
#include "ClassA15PowerSupply.h"
#include "EL84DataSheet.h"
#include "dsp/circuits/preamps/ClassA30VibTrem.h"

#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Class-A 15 complete amplifier (Normal and Vib/Trem channel), JMI drawing OA/031 "AC.15 amplifier
 *        circuit No.3" (29-4-60).
 *
 *  - EF86 stage, Volume/Brilliance, ECC83 long-tailed pair, grid coupling and Cut:
 *    ClassA15Network (one nodal network, see there).
 *  - Vib/Trem channel: V5 preamp and splitter, V6 phase modulator, V7 oscillator
 *    (ClassA30VibTrem with the OA/031 values) into VR2 and the second phase-inverter
 *    grid. Its supply node B is R33 22k from the 315 V node into C20 32 uF (210 V printed).
 *  - 2x EL84 (V3, V4), each with its 1k5 grid stopper (R21, R23) and 100 R screen
 *    resistor (R24, R25) from the 315 V node, which is also the output-transformer
 *    centre tap (plates 310 V printed).
 *  - Common cathode bias R22 130 R || C12 50 uF.
 *  - Output transformer T1: 15 R and 8 R taps printed; the anode-to-anode
 *    impedance is not on the drawing. 8k a-a is the Philips EL84 load for two
 *    valves in class AB with a common 130 R cathode resistor (EL84 sheet 4,
 *    1955), the same bias network as here. The single 15 R speaker is on the
 *    15 R tap. Ideal transformer otherwise.
 *  - Primary shunt capacitance 200 pF and core loss 100 R referred to the 8 R tap:
 *    the same non-documented values as the Class-A 30 output stage (see
 *    PowerampEL84 for why they are needed).
 *  - No negative feedback (none on the drawing).
 *  - HT supply: ClassA15PowerSupply (EZ81, 16 uF, choke, 16 uF).
 *  - Speaker load: voice coil Re/Le of the selected cabinet with the back-EMF,
 *    solved together with the valves.
 *
 * Controls (all original): Volume (VR1), Brilliance switch (SW5), Cut (VR3),
 * Vib/Trem volume (VR2), Vib/Trem speed (SW1), Vib/Trem switch (SW3), footswitch (SW2).
 * Input: the voltage at the input jack (V); setInput() selects the channel(s) it is
 * plugged into. The jacks of an unused channel short its grid to ground, as drawn.
 */
class PowerampClassA15 {
public:
    enum class Input { Normal = 0, VibTrem = 1, Both = 2 };   // Both: Y cable into J1 and J3
    using VibTrem = preamps::ClassA30VibTrem;

    static constexpr double kZaa = 8000.0;
    static constexpr double kTap = 15.0;       // the combo's 15 R speaker sits on the 15 R tap
    static constexpr double kRk = 130.0;       // R22
    static constexpr double kCk = 50.0e-6;     // C12
    static constexpr double kRscreen = 100.0;  // R24, R25
    static constexpr double kPrimaryCaa = 200.0e-12;
    static constexpr double kPrimaryRcore = 100.0 * (kZaa / 8.0); // 100 R referred to the 8 R tap

    static constexpr double kR33 = 22000.0;    // HT node to the Vib/Trem node B
    static constexpr double kC20 = 32.0e-6;    // node B

    PowerampClassA15() noexcept { a_ = 0.5 * std::sqrt(kZaa / kTap); prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        net_.prepare(sampleRate_);
        vibTrem_.prepare(sampleRate_);
        supplyDiv_ = std::max(1, static_cast<int>(std::lround(sampleRate_ / 48000.0)));
        supply_.prepare(sampleRate_ / supplyDiv_);
        reset();
    }

    void reset() noexcept {
        supply_.resetState();
        double vHt = 315.0, vk = 9.0;
        ClassA15PowerSupply::Loads loads{0.075, 0.008, 7.5e-3};
        double iVib = 5.0e-3;
        for (int round = 0; round < 5; ++round) {
            net_.resetToOperatingPoint(vHt, vk);
            const auto& o = net_.last();
            vk = solveDc(o.gridPin1, o.gridPin2, o.gridCurrent1, o.gridCurrent2, vHt);
            vVibNode_ = vHt - kR33 * iVib;
            vibTrem_.reset(vVibNode_);
            iVib = vibTrem_.supplyCurrent();
            loads = {plateCurrent_, screenCurrent_, o.supplyCurrent + (vHt - vVibNode_) / kR33};
            supply_.settle(loads, round == 0 ? 0.8 : 0.3);
            vHt = supply_.getRails().ht;
        }
        net_.resetToOperatingPoint(vHt, vk);
        vk_ = vk; vkCap_ = vk; ikCap_ = 0.0;
        vs_ = 0.0; iLoad_ = 0.0; iShunt_ = 0.0;
        rails_ = supply_.getRails();
        loads_ = loads;
        supply_.prepare(sampleRate_ / supplyDiv_);
        railsPrev_ = railsNext_ = rails_;
        loadAcc_ = {};
        supplyPhase_ = 0;
    }

    // --- Controls (original) ---
    inline void setVolume(float v) noexcept { volume_ = std::clamp(v, 0.0f, 1.0f); net_.setVolume(volume_); }
    /// Cut [0..1]: 0 = open (VR3 at 250k), 1 = maximum cut.
    inline void setCut(float c) noexcept { cut_ = std::clamp(c, 0.0f, 1.0f); net_.setCut(cut_); }
    inline void setBrilliance(bool on) noexcept { net_.setBrilliance(on); }
    inline void setInput(Input in) noexcept { input_ = in; }
    [[nodiscard]] Input getInput() const noexcept { return input_; }
    inline void setVibTremVolume(float v) noexcept { net_.setVibTremVolume(v); }
    [[nodiscard]] double getVibTremVolume() const noexcept { return net_.getVibTremVolume(); }
    inline void setVibTremSpeed(VibTrem::Speed s) noexcept { vibTrem_.setSpeed(s); }
    /// Vib/Trem switch SW3: false = vibrato, true = tremolo.
    inline void setVibTremTremolo(bool trem) noexcept { vibTrem_.setTremolo(trem); }
    /// Footswitch SW2: true = effect running.
    inline void setVibTremFootswitch(bool on) noexcept { vibTrem_.setFootswitch(on); }
    [[nodiscard]] const VibTrem& getVibTrem() const noexcept { return vibTrem_; }
    /// Supply node B of the Vib/Trem channel (C20), V.
    [[nodiscard]] double getVibTremNode() const noexcept { return vVibNode_; }
    inline void setSpeakerLoad(double re, double le) noexcept { re_ = std::max(0.5, re); le_ = std::max(0.0, le); }

    [[nodiscard]] float getVolume() const noexcept { return volume_; }
    [[nodiscard]] float getCut() const noexcept { return cut_; }
    [[nodiscard]] bool getBrilliance() const noexcept { return net_.getBrilliance(); }
    [[nodiscard]] float getCathodeVoltage() const noexcept { return static_cast<float>(vk_); }
    [[nodiscard]] const ClassA15PowerSupply::Rails& getRails() const noexcept { return rails_; }
    [[nodiscard]] const ClassA15Network& getNetwork() const noexcept { return net_; }
    [[nodiscard]] ClassA15Network& getNetwork() noexcept { return net_; }
    [[nodiscard]] const ClassA15PowerSupply& getSupply() const noexcept { return supply_; }
    [[nodiscard]] double getPlateCurrent() const noexcept { return plateCurrent_; }
    [[nodiscard]] double getScreenCurrent() const noexcept { return screenCurrent_; }
    [[nodiscard]] double getLoadCurrent() const noexcept { return iLoad_; }
    [[nodiscard]] double getPlateVoltage(int side) const noexcept { return side == 0 ? va1_ : va2_; }
    [[nodiscard]] double getScreenVoltage(int side) const noexcept { return side == 0 ? s1_ : s2_; }
    [[nodiscard]] int getLastOutputIterations() const noexcept { return outputIterations_; }

    /// The load is part of the solve, so no extra Thevenin back-EMF term is added downstream.
    static constexpr float kLoadImpedance = 0.0f;
    [[nodiscard]] constexpr float getLoadImpedance() const noexcept { return kLoadImpedance; }

    /**
     * @param vIn input-jack voltage (V)
     * @param backEMF speaker back-EMF held from the acoustic stage (V)
     * @return secondary (speaker terminal) voltage
     */
    [[nodiscard]] inline float processSample(float vIn, float backEMF = 0.0f) noexcept {
        // The Vib/Trem channel runs at every volume, as in the amp: its capacitors must follow
        // the moving LFO and supply, or raising the volume later would give a transient.
        vibTrem_.setSupplyVoltage(vVibNode_);
        const double vVib = vibTrem_.processSample(input_ != Input::Normal ? static_cast<double>(vIn) : 0.0);
        const double iR33 = (rails_.ht - vVibNode_) / kR33;
        vVibNode_ += (iR33 - vibTrem_.supplyCurrent()) / (kC20 * sampleRate_);
        const auto& o = net_.process(input_ != Input::VibTrem ? static_cast<double>(vIn) : 0.0, vVib, rails_.ht, vk_);
        solveOutput(o, rails_.ht, static_cast<double>(backEMF));
        loads_ = {plateCurrent_, screenCurrent_, o.supplyCurrent + iR33};
        stepSupply();
        return static_cast<float>(vs_);
    }

private:
    void stepSupply() noexcept {
        loadAcc_.transformer += loads_.transformer; loadAcc_.screen += loads_.screen; loadAcc_.preamp += loads_.preamp;
        if (++supplyPhase_ >= supplyDiv_) {
            const double k = 1.0 / supplyDiv_;
            const ClassA15PowerSupply::Loads avg{loadAcc_.transformer * k, loadAcc_.screen * k, loadAcc_.preamp * k};
            railsPrev_ = railsNext_;
            railsNext_ = supply_.process(avg);
            loadAcc_ = {};
            supplyPhase_ = 0;
        }
        const double f = static_cast<double>(supplyPhase_ + 1) / supplyDiv_;
        auto lerp = [f](double a, double b) { return a + f * (b - a); };
        rails_.reservoir = lerp(railsPrev_.reservoir, railsNext_.reservoir);
        rails_.ht = lerp(railsPrev_.ht, railsNext_.ht);
        rails_.chokeCurrent = railsNext_.chokeCurrent;
        rails_.rectifierCurrent = railsNext_.rectifierCurrent;
    }

    double solveDc(double g1, double g2, double ig1, double ig2, double vHt) noexcept {
        double vk = vk_ > 1.0 ? vk_ : 9.0, s1 = vHt, s2 = vHt;
        for (int it = 0; it < 60; ++it) {
            const auto t1 = valve_.evaluate(g1 - vk, s1 - vk, vHt - vk);
            const auto t2 = valve_.evaluate(g2 - vk, s2 - vk, vHt - vk);
            const double ik = t1.ia + t1.ig2 + t2.ia + t2.ig2 + ig1 + ig2;
            const double F0 = ik - vk / kRk;
            const double F1 = s1 - (vHt - kRscreen * t1.ig2);
            const double F2 = s2 - (vHt - kRscreen * t2.ig2);
            const double dik_dvk = -(t1.dIa_dVg + t1.dIa_dVs + t1.dIa_dVa + t1.dIs_dVg + t1.dIs_dVs + t1.dIs_dVa
                                   + t2.dIa_dVg + t2.dIa_dVs + t2.dIa_dVa + t2.dIs_dVg + t2.dIs_dVs + t2.dIs_dVa);
            double J[3][3] = {{dik_dvk - 1.0 / kRk, t1.dIa_dVs + t1.dIs_dVs, t2.dIa_dVs + t2.dIs_dVs},
                              {-kRscreen * (t1.dIs_dVg + t1.dIs_dVs + t1.dIs_dVa), 1.0 + kRscreen * t1.dIs_dVs, 0.0},
                              {-kRscreen * (t2.dIs_dVg + t2.dIs_dVs + t2.dIs_dVa), 0.0, 1.0 + kRscreen * t2.dIs_dVs}};
            double F[3] = {F0, F1, F2}, d[3];
            solveN<3>(J, F, d);
            vk -= d[0]; s1 -= d[1]; s2 -= d[2];
            if (std::abs(d[0]) + std::abs(d[1]) + std::abs(d[2]) < 1.0e-10) break;
        }
        const auto t1 = valve_.evaluate(g1 - vk, s1 - vk, vHt - vk);
        const auto t2 = valve_.evaluate(g2 - vk, s2 - vk, vHt - vk);
        plateCurrent_ = t1.ia + t2.ia;
        screenCurrent_ = t1.ig2 + t2.ig2;
        s1_ = s1; s2_ = s2; va1_ = va2_ = vHt;
        return vk;
    }

    void solveOutput(const ClassA15Network::Output& o, double vct, double emf) noexcept {
        const double vScreen = vct;
        const double T = 1.0 / sampleRate_;
        // Series Re-Le load with back-EMF (backward Euler, see PowerampEL84).
        double gq, hq;
        if (le_ > 0.0) {
            const double h = T / le_;
            gq = h / (1.0 + h * re_);
            hq = iLoad_ / (1.0 + h * re_);
        } else { gq = 1.0 / re_; hq = 0.0; }
        const double gC = 2.0 * kCk * sampleRate_;
        const double Jk = gC * vkCap_ + ikCap_;
        const double gSh = 2.0 * shuntC_ * sampleRate_;
        const double jSh = gSh * vs_ + iShunt_;
        const double gCore = (kZaa / kTap) / kPrimaryRcore;
        const double g1 = o.gridPin1, g2 = o.gridPin2;
        const double igSum = o.gridCurrent1 + o.gridCurrent2;
        EL84DataSheet::Result t1{}, t2{};
        double F[4], J[4][4];
        auto evalAt = [&](double vs, double vk, double s1, double s2) noexcept {
            const double va1 = vct - a_ * vs, va2 = vct + a_ * vs;
            t1 = valve_.evaluate(g1 - vk, s1 - vk, va1 - vk);
            t2 = valve_.evaluate(g2 - vk, s2 - vk, va2 - vk);
            F[0] = a_ * (t1.ia - t2.ia) - (gq * (vs - emf) + hq) - (gSh * vs - jSh) - gCore * vs;
            F[1] = t1.ia + t1.ig2 + t2.ia + t2.ig2 + igSum - (vk / kRk + gC * vk - Jk);
            F[2] = s1 - (vScreen - kRscreen * t1.ig2);
            F[3] = s2 - (vScreen - kRscreen * t2.ig2);
            const double s1k = t1.dIa_dVg + t1.dIa_dVs + t1.dIa_dVa, s2k = t2.dIa_dVg + t2.dIa_dVs + t2.dIa_dVa;
            const double q1k = t1.dIs_dVg + t1.dIs_dVs + t1.dIs_dVa, q2k = t2.dIs_dVg + t2.dIs_dVs + t2.dIs_dVa;
            J[0][0] = a_ * (-a_ * t1.dIa_dVa - a_ * t2.dIa_dVa) - gq - gSh - gCore;
            J[0][1] = -a_ * (s1k - s2k);
            J[0][2] = a_ * t1.dIa_dVs;
            J[0][3] = -a_ * t2.dIa_dVs;
            J[1][0] = -a_ * (t1.dIa_dVa + t1.dIs_dVa) + a_ * (t2.dIa_dVa + t2.dIs_dVa);
            J[1][1] = -(s1k + q1k + s2k + q2k) - 1.0 / kRk - gC;
            J[1][2] = t1.dIa_dVs + t1.dIs_dVs;
            J[1][3] = t2.dIa_dVs + t2.dIs_dVs;
            J[2][0] = -kRscreen * a_ * t1.dIs_dVa; J[2][1] = -kRscreen * q1k; J[2][2] = 1.0 + kRscreen * t1.dIs_dVs; J[2][3] = 0.0;
            J[3][0] = kRscreen * a_ * t2.dIs_dVa;  J[3][1] = -kRscreen * q2k; J[3][2] = 0.0; J[3][3] = 1.0 + kRscreen * t2.dIs_dVs;
            return 10.0 * std::abs(F[0]) + kRk * std::abs(F[1]) + std::abs(F[2]) + std::abs(F[3]);
        };
        double vs = vs_, vk = vk_, s1 = s1_, s2 = s2_;
        double r = evalAt(vs, vk, s1, s2);
        outputIterations_ = 0;
        for (int it = 0; it < 30 && r > 1.0e-9; ++it) {
            ++outputIterations_;
            double Jm[4][4], Fm[4] = {F[0], F[1], F[2], F[3]}, d[4];
            for (int i = 0; i < 4; ++i) for (int k = 0; k < 4; ++k) Jm[i][k] = J[i][k];
            solveN<4>(Jm, Fm, d);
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
            if (lambda == 1.0 && std::abs(d[0]) + std::abs(d[1]) + std::abs(d[2]) + std::abs(d[3]) < 1.0e-7) break;
        }
        const double va1 = vct - a_ * vs, va2 = vct + a_ * vs;
        const double iL = gq * (vs - emf) + hq;
        iShunt_ = gSh * vs - jSh;
        iLoad_ = iL;
        ikCap_ = gC * (vk - vkCap_) - ikCap_;
        vkCap_ = vk;
        vs_ = vs; vk_ = vk; s1_ = s1; s2_ = s2; va1_ = va1; va2_ = va2;
        plateCurrent_ = t1.ia + t2.ia;
        screenCurrent_ = t1.ig2 + t2.ig2;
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

    const EL84DataSheet::Table& valve_ = EL84DataSheet::Table::shared();
    double sampleRate_ = 48000.0;
    float volume_ = 0.5f, cut_ = 0.0f;
    double a_ = 11.547005383792516;
    double re_ = 6.2, le_ = 0.0004;

    ClassA15Network net_;
    VibTrem vibTrem_{VibTrem::Values::classA15()};
    Input input_ = Input::Normal;
    double vVibNode_ = VibTrem::Values::classA15().nominalNodeB;
    ClassA15PowerSupply supply_;
    ClassA15PowerSupply::Rails rails_{};
    ClassA15PowerSupply::Loads loads_{};
    ClassA15PowerSupply::Rails railsPrev_{}, railsNext_{};
    ClassA15PowerSupply::Loads loadAcc_{};
    int supplyDiv_ = 1, supplyPhase_ = 0;

    double vs_ = 0.0, vk_ = 9.0, s1_ = 315.0, s2_ = 315.0, va1_ = 315.0, va2_ = 315.0;
    double vkCap_ = 9.0, ikCap_ = 0.0;
    double iLoad_ = 0.0;
    int outputIterations_ = 0;
    double shuntC_ = kPrimaryCaa * (kZaa / kTap), iShunt_ = 0.0;
    double plateCurrent_ = 0.0, screenCurrent_ = 0.0;
};

} // namespace dsp::circuits::poweramps
