#pragma once

#include "TriodeNodalNetwork.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Brit KT66 '65 head preamp: V1 (both channels, one shared cathode), volume/mixer
 *        network, V2a, V2b cathode follower and tone stack, solved as one nodal network with
 *        four ECC83 triodes.
 *
 * Source: Marshall "JTM 45 / Basic schematic for Marshall trem amps, types 1961, 1962, 1987/T",
 * drtube.com/schematics/marshall/jtm45tr.gif (URL + SHA-256 in
 * docs/reference-data/third-party-sources.md). The head (model 1987) is that chassis without
 * the tremolo valve; the drawing's V3 (gain stage and cathode follower) is V2 here.
 *
 *   V1: both triodes with 100k plates and ONE common cathode 820 || 250 uF; 68k / 68k grid
 *   feed per channel; .02 uF coupling capacitors into LOUDNESS I / II (1M each).
 *   High Treble channel (LOUDNESS I): 100 pF from the pot top to its wiper, 270k || 500 pF
 *   mixer resistor. Normal channel (LOUDNESS II): 270k mixer resistor.
 *   V2a: 100k plate, 820 cathode (no bypass capacitor drawn).
 *   V2b: cathode follower, grid on the V2a plate, anode on the preamp supply node, 100k to
 *   ground.
 *   Tone stack: 270 pF treble capacitor, 250k TREBLE, 56k slope, .02 uF to the treble pot
 *   bottom, BASS 1M as a variable resistor, MIDDLE 25k with the second .02 uF on its wiper.
 *   The TREBLE wiper drives the phase inverter (.02 uF into 1M).
 *   Supply: V1 and V2 share one node with 16 uF, 10k 1 W from the phase inverter node
 *   (printed 310 V / 380 V), which the power amp supplies sample by sample.
 *
 * Not printed on the drawing (assumptions, as on the Brit EL34 '69):
 *   - Pot tapers: audio (log) for LOUDNESS I/II, TREBLE, BASS and MIDDLE.
 *   - Input jacks: input I of a channel feeds the grid through 68k || 68k (34k, gain 1),
 *     input II through the 68k / 68k divider (Thevenin 34k, gain 1/2).
 *   - The phase inverter input (.02 uF into 1M to the bootstrapped tail node) is modelled as
 *     .02 uF into 1M to ground.
 */
class BritKT66HeadPreamp {
public:
    /// Input jacks, same order as the other dual-channel amps ("amp_input").
    enum class Input { TrebleHigh = 0, NormalHigh = 1, BothHigh = 2, TrebleLow = 3, NormalLow = 4 };

    static constexpr double kNominalRail = 380.0; // phase inverter node, replaced by setRailVoltage()
    static constexpr double kSupplyResistor = 10.0e3;

    BritKT66HeadPreamp() noexcept : lut_(wdf::makeDataSheet12AX7Params()) { prepare(192000.0); }

    void prepare(double rate) noexcept {
        rate_ = std::max(1000.0, rate);
        reset(rail_);
    }

    /// Operating point at the given phase-inverter-node voltage.
    void reset(double rail) noexcept {
        rail_ = rail;
        build(true);
        net_.solveOperatingPoint(sources(0.0));
        build(false);
        outDc_ = net_.v(PIG);
    }
    void reset() noexcept { reset(rail_); }

    // --- Original controls (0..1 rotation) ---
    void setLoudness1(double x) noexcept { setControl(loud1_, x); }   // High Treble volume
    void setLoudness2(double x) noexcept { setControl(loud2_, x); }   // Normal volume
    void setTreble(double x) noexcept { setControl(treble_, x); }
    void setMiddle(double x) noexcept { setControl(middle_, x); }
    void setBass(double x) noexcept { setControl(bass_, x); }
    [[nodiscard]] double getLoudness1() const noexcept { return loud1_; }
    [[nodiscard]] double getLoudness2() const noexcept { return loud2_; }
    [[nodiscard]] double getTreble() const noexcept { return treble_; }
    [[nodiscard]] double getMiddle() const noexcept { return middle_; }
    [[nodiscard]] double getBass() const noexcept { return bass_; }

    void setInput(int i) noexcept { input_ = static_cast<Input>(std::clamp(i, 0, 4)); }
    [[nodiscard]] Input getInput() const noexcept { return input_; }

    /// Phase inverter node voltage (V) for this sample.
    void setRailVoltage(double v) noexcept { rail_ = v; }
    /// Current drawn from the phase inverter node (A).
    [[nodiscard]] double supplyCurrent() const noexcept { return (rail_ - net_.v(VS)) / kSupplyResistor; }

    /**
     * @param vIn voltage at the guitar jack after the input coupling (V)
     * @return AC voltage at the TREBLE wiper (phase inverter input), V
     */
    double processSample(double vIn) noexcept {
        net_.step(sources(vIn));
        return net_.v(TW) - outDc_;
    }

    // Diagnostics
    [[nodiscard]] double nodeVoltage(int n) const noexcept { return net_.v(n); }
    [[nodiscard]] bool lastConverged() const noexcept { return net_.lastConverged(); }
    [[nodiscard]] int lastIterations() const noexcept { return net_.lastIterations(); }
    [[nodiscard]] double v1TrebleGridCurrent() const noexcept { return net_.gridCurrent(0); }
    [[nodiscard]] double v2aGridCurrent() const noexcept { return net_.gridCurrent(2); }
    [[nodiscard]] double v2bGridCurrent() const noexcept { return net_.gridCurrent(3); }

    // Node indices (public for tests)
    enum Node : int {
        GB = 0, PB,       // V1, High Treble channel
        GN, PN,           // V1, Normal channel
        K1,               // shared V1 cathode
        VB, WB, VN, WN,   // LOUDNESS I top / wiper, LOUDNESS II top / wiper
        G2, K2A, P2A,     // V2a (P2A is also the V2b grid)
        K2B,              // V2b cathode = tone stack input
        VS,               // preamp supply node (V1 and V2)
        TA, TW, TB, TS, TM, MW, // tone stack
        PIG,              // phase inverter grid (behind .02)
        kNodes
    };

private:
    void setControl(double& slot, double x) noexcept {
        x = std::clamp(x, 0.0, 1.0);
        if (x == slot) return;
        slot = x;
        build(false);
    }

    static double sect(double r) noexcept { return std::max(r, 1.0); }

    void build(bool dc) noexcept {
        auto& n = net_;
        n.begin();
        using pedals::taper::audio;
        // V1, both channels, one cathode
        n.resistor(GB, -1, 34.0e3);              // 68k || 68k (Norton input in b)
        n.resistor(GN, -1, 34.0e3);
        n.resistor(K1, -1, 820.0);
        n.resistor(PB, VS, 100.0e3);
        n.resistor(PN, VS, 100.0e3);
        // LOUDNESS I (High Treble) and LOUDNESS II (Normal), 1M audio
        const double t1 = audio(loud1_), t2 = audio(loud2_);
        n.resistor(VB, WB, sect((1.0 - t1) * 1.0e6));
        n.resistor(WB, -1, sect(t1 * 1.0e6));
        n.resistor(VN, WN, sect((1.0 - t2) * 1.0e6));
        n.resistor(WN, -1, sect(t2 * 1.0e6));
        n.resistor(WB, G2, 270.0e3);
        n.resistor(WN, G2, 270.0e3);
        // V2a / V2b
        n.resistor(K2A, -1, 820.0);
        n.resistor(P2A, VS, 100.0e3);
        n.resistor(K2B, -1, 100.0e3);
        // supply section
        n.resistor(VS, -1, kSupplyResistor);     // 10k from the PI node (Norton source in b)
        // tone stack
        const double tt = audio(treble_), tb = audio(bass_), tm = audio(middle_);
        n.resistor(TA, TW, sect((1.0 - tt) * 250.0e3));
        n.resistor(TW, TB, sect(tt * 250.0e3));
        n.resistor(K2B, TS, 56.0e3);
        n.resistor(TB, TM, sect(tb * 1.0e6));
        n.resistor(TM, MW, sect((1.0 - tm) * 25.0e3));
        n.resistor(MW, -1, sect(tm * 25.0e3));
        n.resistor(PIG, -1, 1.0e6);
        // capacitors
        n.capacitor(K1, -1, 250.0e-6);           // 0 shared cathode
        n.capacitor(PB, VB, 0.02e-6);            // 1
        n.capacitor(PN, VN, 0.02e-6);            // 2
        n.capacitor(VB, WB, 100.0e-12);          // 3 bright capacitor
        n.capacitor(WB, G2, 500.0e-12);          // 4 across the High Treble mixer resistor
        n.capacitor(VS, -1, 16.0e-6);            // 5
        n.capacitor(K2B, TA, 270.0e-12);         // 6 treble capacitor
        n.capacitor(TS, TB, 0.02e-6);            // 7
        n.capacitor(TS, MW, 0.02e-6);            // 8
        n.capacitor(TW, PIG, 0.02e-6);           // 9 phase inverter input
        n.addTriode(GB, K1, PB, &lut_, 1000.0);
        n.addTriode(GN, K1, PN, &lut_, 1000.0);
        n.addTriode(G2, K2A, P2A, &lut_, 1000.0);
        n.addTriode(P2A, K2B, VS, &lut_, 1000.0);
        n.finalize(rate_, dc);
    }

    std::array<double, kNodes> sources(double vIn) const noexcept {
        double vt = 0.0, vn = 0.0;
        switch (input_) {
            case Input::TrebleHigh: vt = vIn; break;
            case Input::NormalHigh: vn = vIn; break;
            case Input::BothHigh: vt = vn = vIn; break;
            case Input::TrebleLow: vt = 0.5 * vIn; break;
            case Input::NormalLow: vn = 0.5 * vIn; break;
        }
        std::array<double, kNodes> b{};
        b[GB] = vt / 34.0e3;
        b[GN] = vn / 34.0e3;
        b[VS] = rail_ / kSupplyResistor;
        return b;
    }

    wdf::Triode2DLUT lut_;
    TriodeNodalNetwork<kNodes, 4, 10> net_;
    double rate_ = 192000.0;
    double rail_ = kNominalRail;
    double outDc_ = 0.0;
    double loud1_ = 0.5, loud2_ = 0.0, treble_ = 0.5, middle_ = 0.5, bass_ = 0.5;
    Input input_ = Input::TrebleHigh;
};

} // namespace dsp::circuits::preamps
