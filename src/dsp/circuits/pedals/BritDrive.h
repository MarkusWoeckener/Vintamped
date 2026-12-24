#pragma once

#include "dsp/circuits/pedals/OpAmpStage.h"
#include "dsp/circuits/pedals/PedalPort.h"
#include "dsp/circuits/pedals/PotTaper.h"
#include "dsp/wdf/Double4.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace dsp::circuits::pedals {

/**
 * @brief Brit Drive: two op-amp stages, LED clipper and three-band tone stack after the
 * Marshall Drive Master. Netlist, sources and value table: docs/pedal-references.md.
 *
 * Signal path (voltages relative to the 4.5 V bias rail, AC ground):
 *
 *  1. Input: R1 2M2 across the jack, C1 10n into R2 1M (15.9 Hz).
 *  2. IC1a TL072, non-inverting: R3 2k2 + C3 100n from pin 2 to ground (723 Hz). GAIN 100k
 *     has its wiper on the output: the track to pin 2 is the feedback resistor (in parallel
 *     with C2 100p), the rest of the track lies in series with the input of the next stage.
 *     One knob raises the gain of the first and lowers the input resistor of the second stage.
 *  3. IC1b TL072, inverting: C4 220n, R4 10k, C5 100n into pin 6, R5 680k || C6 220p feedback.
 *  4. C7 220n + R6 1k into two anti-parallel red LEDs to ground, loaded by the tone stack.
 *  5. BASS, MIDDLE, TREBLE (10k linear each) and VOLUME (20k log), R11 22k into C13 470p and
 *     R12 1M at the jack, with the amp's input network behind it.
 *
 * Steps 4 and 5 are one network without buffers: ten nodes, eight capacitors (trapezoidal
 * companions). The node matrix is inverted when a pot or the load changes; each sample needs
 * one matrix-vector product and the scalar Newton solve of the LED pair.
 */
class BritDrive {
public:
    // Red LED: 2.0 V at 20 mA (Vishay TLUR5400, GaAsP) less the drop of a few ohms of bulk
    // resistance and n Vt ln(20) gives 1.715 V at 1 mA; the clipper stays below 2 mA.
    static constexpr double kLedNVt = 2.0 * 0.02585;
    static constexpr double kLedIs = 3.9e-18;
    /// TL072: 3 MHz, 13 V/us; output swing on 9 V.
    static constexpr OpAmpSpec kTl072{3.0e6, 13.0, 2.0e5, 3.0, -3.0};

    BritDrive() noexcept { prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        const double K = 2.0 * sampleRate_;
        ic1a_.prepare(sampleRate_, kTl072);
        ic1b_.prepare(sampleRate_, kTl072);
        const double kh = K * kR2 * kC1;
        hpB0_ = kh / (kh + 1.0);
        hpA1_ = (1.0 - kh) / (kh + 1.0);
        gc2_ = K * kC2;
        rc3_ = 1.0 / (K * kC3);
        g3_ = 1.0 / (kR3 + rc3_);
        rc45_ = 1.0 / (K * kC45);
        gc6_ = K * kC6;
        updateGain();
        updateNetwork();
        reset();
    }

    void reset() noexcept {
        hpS_ = j2_ = s3_ = s45_ = j6_ = 0.0;
        s_.fill(0.0);
        ic1a_.reset();
        ic1b_.reset();
    }

    void setGain(float v) noexcept { if (store(gain_, v)) updateGain(); }
    void setBass(float v) noexcept { if (store(bass_, v)) updateNetwork(); }
    void setMiddle(float v) noexcept { if (store(middle_, v)) updateNetwork(); }
    void setTreble(float v) noexcept { if (store(treble_, v)) updateNetwork(); }
    void setVolume(float v) noexcept { if (store(volume_, v)) updateNetwork(); }
    void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        const double leak = std::max(static_cast<double>(rLeak), 1000.0);
        const double stop = std::max(static_cast<double>(rStopper), 0.0), c = std::max(static_cast<double>(cIn), 0.0);
        if (leak == rLeak_ && stop == rStopper_ && c == cIn_) return;
        rLeak_ = leak; rStopper_ = stop; cIn_ = c;
        updateNetwork();
    }

    [[nodiscard]] float getGain() const noexcept { return gain_; }
    [[nodiscard]] float getBass() const noexcept { return bass_; }
    [[nodiscard]] float getMiddle() const noexcept { return middle_; }
    [[nodiscard]] float getTreble() const noexcept { return treble_; }
    [[nodiscard]] float getVolume() const noexcept { return volume_; }
    /// Mid-band gains of the two op-amp stages.
    [[nodiscard]] double getFirstStageGain() const noexcept { return 1.0 + rFeedback_ / kR3; }
    [[nodiscard]] double getSecondStageGain() const noexcept { return kR5 / rSeries_; }

    [[nodiscard]] float getOutputImpedance() const noexcept {
        const double rs = seriesOhms();
        return static_cast<float>(rs * kR12 / (rs + kR12));
    }
    [[nodiscard]] OutputPort getOutputPort() const noexcept { return {seriesOhms(), 0.0, kR12, kC13}; }
    [[nodiscard]] static InputLoad getInputLoad() noexcept { return {static_cast<float>(kR1 * kR2 / (kR1 + kR2)), 0.0f}; }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. C1 / R2.
        const double x = static_cast<double>(vIn);
        const double vPlus = hpB0_ * x + hpS_;
        hpS_ = -hpB0_ * x - hpA1_ * vPlus;

        // 2. IC1a: v- = alpha * vOut + gamma.
        const double gamma1 = (g3_ * s3_ - j2_) * invG1_;
        const double v1 = ic1a_.solve(vPlus, alpha1_, gamma1);
        const double vMinus1 = alpha1_ * v1 + gamma1;
        j2_ = 2.0 * gc2_ * (v1 - vMinus1) - j2_;
        s3_ += 2.0 * rc3_ * (vMinus1 - s3_) * g3_;

        // 3. IC1b.
        const double gamma2 = (g45_ * (v1 - s45_) - j6_) * invG2_;
        const double v2 = ic1b_.solve(0.0, alpha2_, gamma2);
        const double vMinus2 = alpha2_ * v2 + gamma2;
        s45_ += 2.0 * rc45_ * (v1 - s45_ - vMinus2) * g45_;
        j6_ = 2.0 * gc6_ * (v2 - vMinus2) - j6_;

        // 4. Clip node: open-circuit voltage of the whole network, then the LED pair.
        std::array<double, kCaps> q;
        for (size_t k = 0; k < kCaps; ++k) q[k] = g_[k] * s_[k];
        const double drive = g_[0] * (v2 - s_[0]);
        double open = zD_ * drive;
        for (size_t k = 1; k < kCaps; ++k) open += h_[k] * q[k];
        const double vD = solveLeds(open);
        const double into = drive - (open - vD) / zD_;

        // 5. Voltages across the capacitor branches and their new states.
        double vGrid = 0.0;
        for (size_t k = 1; k < kCaps; ++k) {
            double v = h_[k] * into;
            for (size_t j = 1; j < kCaps; ++j) v += p_[k][j] * q[j];
            const double i = g_[k] * (v - s_[k]);
            if (k == kOut) vGrid = v;
            else if (k == kGrid && useGridPole_) vGrid = s_[k] + rc_[k] * i; // voltage across C_in
            s_[k] += 2.0 * rc_[k] * i;
        }
        s_[0] += 2.0 * rc_[0] * g_[0] * (v2 - vD - s_[0]);
        if (volume_ <= 1.0e-6f) [[unlikely]] return 0.0f;
        return static_cast<float>(vGrid);
    }

private:
    static constexpr double kR1 = 2.2e6, kR2 = 1.0e6, kC1 = 10.0e-9;
    static constexpr double kGainPot = 100.0e3, kC2 = 100.0e-12, kR3 = 2200.0, kC3 = 100.0e-9;
    static constexpr double kC45 = 220.0e-9 * 100.0e-9 / 320.0e-9, kR4 = 10.0e3; // C4 and C5 in series
    static constexpr double kR5 = 680.0e3, kC6 = 220.0e-12;
    static constexpr double kC7 = 220.0e-9, kR6 = 1000.0;
    static constexpr double kR7 = 1500.0, kR8 = 680.0, kR9 = 680.0, kR10 = 100.0;
    static constexpr double kC8 = 100.0e-9, kC9 = 4.7e-9, kC10 = 220.0e-9, kC11 = 10.0e-9, kC12 = 68.0e-9;
    static constexpr double kTonePot = 10.0e3, kVolumePot = 20.0e3;
    static constexpr double kR11 = 22.0e3, kC13 = 470.0e-12, kR12 = 1.0e6;
    static constexpr double kMinTrack = 1.0; // wiper contact

    enum Node : size_t { D, N, B, T1, MW, MT, T3, W, L, O, kNodes };
    /// Capacitor branches (series resistor included): C7, C9, C10, C11, C8, C12, C13, C_in.
    static constexpr size_t kCaps = 8, kOut = 6, kGrid = 7;
    using Matrix = std::array<std::array<double, kNodes>, kNodes>;

    static bool store(float& pot, float v) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        return std::exchange(pot, c) != c;
    }
    [[nodiscard]] static double track(double ohms) noexcept { return std::max(ohms, kMinTrack); }

    /// Node voltage of the LED pair behind (open, zD_): v + zD_ * 2 Is sinh(v / nVt) = open.
    [[nodiscard]] double solveLeds(double open) const noexcept {
        const double a = std::abs(open);
        // Below 1 V the pair conducts about 1 nA (1 uV across the network).
        if (a < 1.0) return open;
        // Both starts lie above the root of the convex function: Newton falls monotonically.
        double v = std::min(a, kLedNVt * std::log(a / (zD_ * kLedIs)));
        for (int it = 0; it < 30; ++it) {
            const double i = kLedIs * dsp::wdf::expInline(v / kLedNVt); // the reverse LED is off
            const double step = (v + zD_ * i - a) / (1.0 + zD_ * i / kLedNVt);
            v -= step;
            if (std::abs(step) < 1.0e-9) break;
        }
        return open < 0.0 ? -v : v;
    }

    /// Series resistance at the wiper of VOLUME plus R11. The tone stack at the
    /// TREBLE wiper counts with its impedance at 500 Hz (10 k at 10, 1 k at 0).
    [[nodiscard]] double seriesOhms() const noexcept {
        const double w = taper::audio(static_cast<double>(volume_)), t = static_cast<double>(treble_);
        const double source = 1000.0 + 8700.0 * t;
        const double lower = track(w * kVolumePot), upper = track((1.0 - w) * kVolumePot) + source;
        return kR11 + lower * upper / (lower + upper);
    }

    void updateGain() noexcept {
        const double x = static_cast<double>(gain_);
        rFeedback_ = track(x * kGainPot);
        rSeries_ = track((1.0 - x) * kGainPot) + kR4;
        const double gf1 = 1.0 / rFeedback_ + gc2_;
        invG1_ = 1.0 / (gf1 + g3_);
        alpha1_ = gf1 * invG1_;
        g45_ = 1.0 / (rSeries_ + rc45_);
        const double gf2 = 1.0 / kR5 + gc6_;
        invG2_ = 1.0 / (gf2 + g45_);
        alpha2_ = gf2 * invG2_;
    }

    void updateNetwork() noexcept {
        constexpr size_t gnd = kNodes;
        struct Branch { size_t a, b; double r, c; };
        useGridPole_ = cIn_ >= 1.0e-13;
        const std::array<Branch, kCaps> caps{{
            {D, gnd, kR6, kC7}, {D, T3, 0.0, kC9}, {N, MW, 0.0, kC10}, {T3, MT, kR10, kC11},
            {N, B, 0.0, kC8}, {T1, gnd, 0.0, kC12}, {O, gnd, 0.0, kC13}, {O, gnd, rStopper_, cIn_}}};
        Matrix G{};
        auto add = [&G](size_t a, size_t b, double g) {
            G[a][a] += g;
            if (b == gnd) return;
            G[b][b] += g; G[a][b] -= g; G[b][a] -= g;
        };
        for (size_t k = 0; k < kCaps; ++k) {
            const bool on = k != kGrid || useGridPole_;
            rc_[k] = on ? 1.0 / (2.0 * sampleRate_ * caps[k].c) : 0.0;
            g_[k] = on ? 1.0 / (caps[k].r + rc_[k]) : 0.0;
            if (!on) s_[k] = 0.0;
            add(caps[k].a, caps[k].b, g_[k]);
        }
        const double b = static_cast<double>(bass_), m = static_cast<double>(middle_), t = static_cast<double>(treble_);
        const double w = taper::audio(static_cast<double>(volume_));
        add(D, N, 1.0 / kR7);
        add(N, T1, 1.0 / kR8);
        add(B, gnd, 1.0 / kR9);
        add(T1, B, 1.0 / track(b * kTonePot));
        add(B, gnd, 1.0 / track((1.0 - b) * kTonePot));
        add(MW, gnd, 1.0 / track(m * kTonePot));
        add(MT, MW, 1.0 / track((1.0 - m) * kTonePot));
        add(T1, W, 1.0 / track(t * kTonePot));
        add(W, T3, 1.0 / track((1.0 - t) * kTonePot));
        add(W, L, 1.0 / track((1.0 - w) * kVolumePot));
        add(L, gnd, 1.0 / track(w * kVolumePot));
        add(L, O, 1.0 / kR11);
        add(O, gnd, 1.0 / kR12 + 1.0 / rLeak_);
        invert(G);
        auto z = [&G](size_t a, size_t c) { return a == gnd || c == gnd ? 0.0 : G[a][c]; };
        zD_ = G[D][D];
        for (size_t k = 1; k < kCaps; ++k) {
            h_[k] = z(caps[k].a, D) - z(caps[k].b, D);
            for (size_t j = 1; j < kCaps; ++j)
                p_[k][j] = z(caps[k].a, caps[j].a) - z(caps[k].a, caps[j].b) - z(caps[k].b, caps[j].a) + z(caps[k].b, caps[j].b);
        }
    }

    /// In-place Gauss-Jordan; the node matrix is symmetric and diagonally dominant (no pivoting).
    static void invert(Matrix& a) noexcept {
        for (size_t k = 0; k < kNodes; ++k) {
            const double d = 1.0 / a[k][k];
            a[k][k] = 1.0;
            for (auto& x : a[k]) x *= d;
            for (size_t i = 0; i < kNodes; ++i) {
                if (i == k) continue;
                const double f = std::exchange(a[i][k], 0.0);
                for (size_t j = 0; j < kNodes; ++j) a[i][j] -= f * a[k][j];
            }
        }
    }

    double sampleRate_ = 48000.0;
    float gain_ = 0.5f, bass_ = 0.5f, middle_ = 0.5f, treble_ = 0.5f, volume_ = 0.5f;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;

    OpAmpStage ic1a_, ic1b_;
    double hpB0_ = 1.0, hpA1_ = 0.0, hpS_ = 0.0;
    double rFeedback_ = 5.0e4, rSeries_ = 6.0e4;
    double gc2_ = 0.0, rc3_ = 0.0, g3_ = 0.0, rc45_ = 0.0, g45_ = 0.0, gc6_ = 0.0;
    double invG1_ = 1.0, alpha1_ = 0.5, invG2_ = 1.0, alpha2_ = 0.5;
    double j2_ = 0.0, s3_ = 0.0, s45_ = 0.0, j6_ = 0.0;

    // Clipper and tone network: branch k has conductance g_, companion resistance rc_, state s_.
    std::array<double, kCaps> g_{}, rc_{}, s_{}, h_{};
    std::array<std::array<double, kCaps>, kCaps> p_{};
    double zD_ = 1000.0;
    bool useGridPole_ = false;
};

} // namespace dsp::circuits::pedals
