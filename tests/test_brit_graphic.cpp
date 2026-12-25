// Brit Graphic 120 '72 (factory drawing "Orange Amplifier Graphic MK II, 120 Watt", 1972), issue #177.
//
// References, all independent of the processing path:
//  1. Idle DC: Ohm's law on every resistor, and the voltages printed on the 1974 drawing of the
//     same preamplifier supply (V2 node 370 V, V1 node 330 V, V1 anodes 170 V, V2b anode 275 V).
//  2. Tone network, VOLUME and F.A.C.: separate complex nodal solve of the passive networks,
//     driven with the measured anode phasors (frequency mapped by the trapezoidal rule).
//  3. BOOST: impedance of the V2a cathode network (15k || 15k || 1k pot with 2 mH + 0.47 uF).
//  4. Feedback current: secondary voltage at the 16 ohm tap over 15k.
//  5. Output power into 8 ohm: the nominal 120 W lies between the clean power (EL34 grids at
//     0 V, screens behind 1k) and full drive; every solve converges at full drive.
//  6. Rate independence, silence after a burst, F.A.C. switch and control directions.
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/BritGraphicAmplifier.h"

using Amp = dsp::circuits::BritGraphicAmplifier;
using cplx = std::complex<double>;

namespace {
int failures = 0;
void report(const std::string& name, bool ok, const std::string& detail) {
    std::printf("[%s] %s: %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (!ok) ++failures;
}
std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0, double d = 0.0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c, d);
    return buf;
}
double db(double x) { return 20.0 * std::log10(x); }

constexpr double kRate = 192000.0;
constexpr double kPi = std::numbers::pi;

struct Settings { double volume = 0.5, bass = 0.5, treble = 0.5, boost = 0.0; int fac = 0; };

std::unique_ptr<Amp> makeAmp(const Settings& s, double rate = kRate) {
    auto a = std::make_unique<Amp>();
    a->setSpeakerLoad(8.0, 0.0);
    a->setVolume(s.volume); a->setBass(s.bass); a->setTreble(s.treble); a->setBoost(s.boost); a->setFac(s.fac);
    a->prepare(rate);
    return a;
}

/// Phasors of all nodes, the triode anode currents, the feedback current and the output.
struct Phasors { std::vector<cplx> v; cplx ia3, fb, out; };
Phasors measure(Amp& a, double f, double amp, double rate = kRate, double settle = 0.1) {
    const int per = static_cast<int>(std::lround(rate / f));      // whole samples per period
    const double w = 2.0 * kPi / per;
    const int n0 = static_cast<int>(settle * rate) / per * per, n = std::max(per, static_cast<int>(0.04 * rate) / per * per);
    Phasors p;
    p.v.assign(Amp::kNodes, {});
    for (int k = 0; k < n0 + n; ++k) {
        const double y = a.processSample(static_cast<float>(amp * std::sin(w * k)));
        if (k < n0) continue;
        const cplx e = std::polar(2.0 / n, -w * k);
        for (int j = 0; j < Amp::kNodes; ++j) p.v[static_cast<std::size_t>(j)] += e * a.nodeVoltage(j);
        p.ia3 += e * a.anodeCurrent(2); p.fb += e * a.feedbackCurrent(); p.out += e * y;
    }
    return p;
}
double gainDb(const Settings& s, double f, double amp = 0.001, double rate = kRate) {
    auto a = makeAmp(s, rate);
    return db(std::abs(measure(*a, f, amp, rate).out) / amp);
}
double warped(double f) {   // analogue angular frequency of the trapezoidal rule
    const double per = std::round(kRate / f);
    return 2.0 * kRate * std::tan(kPi / per);
}

/// Small complex nodal solver; nodes 0..n-1, sources as fixed node voltages, -1 = ground.
struct Passive {
    int n;
    std::vector<std::vector<cplx>> Y;
    std::vector<cplx> I;
    explicit Passive(int nodes) : n(nodes), Y(static_cast<std::size_t>(nodes), std::vector<cplx>(static_cast<std::size_t>(nodes))), I(static_cast<std::size_t>(nodes)) {}
    cplx& y(int a, int b) { return Y[static_cast<std::size_t>(a)][static_cast<std::size_t>(b)]; }
    cplx& i(int a) { return I[static_cast<std::size_t>(a)]; }
    void add(int a, int b, cplx g) { y(a, a) += g; if (b >= 0) { y(b, b) += g; y(a, b) -= g; y(b, a) -= g; } }
    void source(int a, cplx v, cplx g) { y(a, a) += g; i(a) += g * v; }
    std::vector<cplx> solve() {
        for (int c = 0; c < n; ++c) {
            int p = c;
            for (int r = c + 1; r < n; ++r) if (std::abs(y(r, c)) > std::abs(y(p, c))) p = r;
            std::swap(Y[static_cast<std::size_t>(c)], Y[static_cast<std::size_t>(p)]); std::swap(i(c), i(p));
            for (int r = 0; r < n; ++r) if (r != c) {
                const cplx f = y(r, c) / y(c, c);
                for (int k = c; k < n; ++k) y(r, k) -= f * y(c, k);
                i(r) -= f * i(c);
            }
        }
        std::vector<cplx> x;
        for (int r = 0; r < n; ++r) x.push_back(i(r) / y(r, r));
        return x;
    }
};
double logPot(double x) { return (std::pow(81.0, x) - 1.0) / 80.0; }

void testIdle() {
    const auto& d = Amp::idleOperatingPoint();
    const auto& v = d.v;
    const double i1 = v[Amp::K1] / 2.2e3, i3 = v[Amp::KB] / 100.0e3;
    double worst = 0.0;
    auto check = [&](double got, double want) { worst = std::max(worst, std::abs(got / want - 1.0)); };
    check((d.v[Amp::VD] - v[Amp::P1]) / 220.0e3, i1);
    check((d.railC - v[Amp::VD]) / 33.0e3, 2.0 * i1);
    check((d.railC - v[Amp::P2]) / 100.0e3, v[Amp::K2] * (2.0 / 15.0e3 + 1.0 / 1.0e3));
    check((d.railC - v[Amp::P3]) / 100.0e3, i3);
    check((v[Amp::K3] - v[Amp::KB]) / 1.5e3, i3);
    report("Idle currents satisfy Ohm's law", worst < 2.0e-3, fmt("largest deviation %.2e", worst));
    const double got[4] = {d.railC, d.v[Amp::VD], v[Amp::P1], v[Amp::P3]}, want[4] = {370.0, 330.0, 170.0, 275.0};
    const char* name[4] = {"V2 node", "V1 node", "V1 anode", "V2b anode"};
    for (int k = 0; k < 4; ++k)
        report(std::string("Printed voltage, ") + name[k], std::abs(got[k] / want[k] - 1.0) < 0.10, fmt("%.0f V, drawing %.0f V", got[k], want[k]));
    report("Reservoir below the winding peak", d.plate < 380.0 * std::sqrt(2.0) && d.plate > 480.0, fmt("%.0f V", d.plate));
    report("Bias from the 36 V winding", std::abs(d.bias + 47.5) < 1.0, fmt("%.1f V, %.1f mA anode current per valve", d.bias, 1000.0 * d.ia));
    auto a = makeAmp({.boost = 0.6});
    double peak = 0.0;
    for (int k = 0; k < 40000; ++k) peak = std::max(peak, std::abs(static_cast<double>(a->processSample(0.0f))));
    report("Starts at rest", peak < 0.02, fmt("largest output %.4f V", peak));
}

void testPassiveNetworks() {
    double worstTone = 0.0, worstFac = 0.0;
    const double freqs[4] = {80.0, 400.0, 2000.0, 6400.0};
    const Settings sets[3] = {{0.5, 0.5, 0.5, 0.0, 0}, {0.3, 0.9, 0.2, 0.0, 3}, {0.8, 0.1, 0.95, 0.0, 5}};
    for (const auto& s : sets) for (double f : freqs) {
        auto a = makeAmp(s);
        const Phasors p = measure(*a, f, 0.001);
        const cplx jw(0.0, warped(f));
        auto V = [&](int n) { return p.v[static_cast<std::size_t>(n)]; };
        enum { BT, BW, BB, TT, TW, TB, VW, kN };
        Passive t(kN);
        const double b = logPot(s.bass), h = logPot(s.treble), vol = logPot(s.volume);
        t.source(BT, V(Amp::TN), 1.0 / 100.0e3);
        t.add(BT, BW, 1.0 / ((1.0 - b) * 1.0e6) + jw * 2200.0e-12);
        t.add(BW, BB, 1.0 / (b * 1.0e6) + jw * 0.022e-6);
        t.add(BB, -1, 1.0 / 22.0e3);
        t.source(TT, V(Amp::TN), jw * 1500.0e-12);
        t.add(TT, TW, 1.0 / ((1.0 - h) * 1.0e6));
        t.add(TW, TB, 1.0 / (h * 1.0e6));
        t.add(TB, -1, jw * 0.01e-6);
        t.add(BW, TW, 1.0 / 100.0e3);
        t.add(TW, VW, 1.0 / ((1.0 - vol) * 1.0e6) + jw * 330.0e-12);
        t.add(VW, -1, 1.0 / (vol * 1.0e6));
        t.source(VW, V(Amp::P1B), jw * 1.6e-12);           // V1b: anode-grid and grid-cathode capacitance
        t.source(VW, V(Amp::K1B), jw * 1.6e-12);
        const auto x = t.solve();
        worstTone = std::max({worstTone, std::abs(x[VW] / V(Amp::VW) - 1.0), std::abs(x[TW] / V(Amp::TW) - 1.0)});

        static constexpr double chain[5] = {4700e-12, 4700e-12, 2200e-12, 1000e-12, 330e-12};
        cplx z = 1.0 / (jw * 0.068e-6);
        for (int k = 0; k < s.fac; ++k) z += 1.0 / (jw * chain[k]);
        Passive q(2);
        q.source(0, V(Amp::P1B), 1.0 / z);
        q.add(0, 1, 1.0 / 100.0e3);
        q.add(1, -1, 1.0 / 220.0e3);
        q.source(1, V(Amp::P2), jw * 1.6e-12);
        q.source(1, V(Amp::K2), jw * 1.6e-12);
        worstFac = std::max(worstFac, std::abs(q.solve()[1] / V(Amp::G2) - 1.0));
    }
    report("Tone network and VOLUME against nodal solve", worstTone < 0.01, fmt("largest complex deviation %.4f", worstTone));
    report("F.A.C. against nodal solve", worstFac < 0.01, fmt("largest complex deviation %.4f", worstFac));
}

void testCathodeAndFeedback() {
    double worstZ = 0.0, worstFb = 0.0;
    for (double boost : {0.0, 0.5, 1.0}) for (double f : {400.0, 2000.0, 4800.0}) {
        auto a = makeAmp({.volume = 0.2, .boost = boost});
        const Phasors p = measure(*a, f, 0.0005);
        const cplx jw(0.0, warped(f));
        const cplx lc = 8.0 + jw * 2.0e-3 + 1.0 / (jw * 0.47e-6);
        const double low = std::max(boost * 1.0e3, 1.0), up = std::max((1.0 - boost) * 1.0e3, 1.0);
        const cplx y = 2.0 / 15.0e3 + 1.0 / (up + 1.0 / (1.0 / low + 1.0 / lc));
        worstZ = std::max(worstZ, std::abs((p.ia3 + p.fb) / y / p.v[Amp::K2] - 1.0));
        worstFb = std::max(worstFb, std::abs(p.out * std::sqrt(2.0) / 15.0e3 / p.fb - 1.0));
    }
    report("BOOST network impedance", worstZ < 0.01, fmt("largest complex deviation %.4f", worstZ));
    report("Feedback current from the 16 ohm tap", worstFb < 0.01, fmt("largest complex deviation %.4f", worstFb));
}

void testPower() {
    double p5 = 0.0, full = 0.0;
    unsigned failed = 0;
    for (double amp : {0.03, 0.04, 0.05, 0.06, 0.07, 0.08, 0.1, 0.5}) {
        auto a = makeAmp({.volume = 0.65});
        const int per = 436, n0 = 218 * per, n = 40 * per;         // 440 Hz, 0.5 s to settle the supply
        cplx y1{}; double sq = 0.0, mean = 0.0;
        for (int k = 0; k < n0 + n; ++k) {
            const double y = a->processSample(static_cast<float>(amp * std::sin(2.0 * kPi * k / per)));
            if (k < n0) continue;
            y1 += std::polar(2.0 / n, -2.0 * kPi * k / per) * y; sq += y * y / n; mean += y / n;
        }
        const double fund = 0.5 * std::norm(y1), thd = std::sqrt(std::max(0.0, sq - mean * mean - fund) / fund);
        std::printf("    %.0f mV: %.1f W, THD %.1f %%\n", 1000.0 * amp, fund / 8.0, 100.0 * thd);
        if (thd < 0.05) p5 = std::max(p5, fund / 8.0);
        full = std::max(full, sq / 8.0);
        failed += a->getFailures();
    }
    report("Output power", p5 > 70.0 && p5 < 120.0 && full > 110.0 && full < 160.0, fmt("%.0f W below 5 %% THD, %.0f W at full drive (120 W nominal)", p5, full));
    for (double f : {82.0, 1000.0, 5000.0}) {
        auto a = makeAmp({.volume = 1.0, .bass = 1.0, .treble = 1.0, .boost = 1.0});
        for (int k = 0; k < 96000; ++k) (void)a->processSample(static_cast<float>(1.0 * std::sin(2.0 * kPi * f * k / kRate)));
        failed += a->getFailures();
    }
    report("Every solve converges at full drive", failed == 0, fmt("%.0f failed", failed));
}

void testControls() {
    auto d = [](Settings lo, Settings hi, double f) { return gainDb(hi, f) - gainDb(lo, f); };
    report("VOLUME raises the level", d({.volume = 0.3}, {.volume = 0.7}, 440.0) > 12.0, "0.3 to 0.7 at 440 Hz");
    const double bass = d({.bass = 0.0}, {.bass = 1.0}, 80.0), treble = d({.treble = 0.0}, {.treble = 1.0}, 4800.0);
    report("BASS works at 80 Hz", bass > 10.0, fmt("%.1f dB", bass));
    report("TREBLE works at 4.8 kHz", treble > 15.0, fmt("%.1f dB", treble));
    const Settings b1{.volume = 0.2, .boost = 1.0}, b0{.volume = 0.2, .boost = 0.0};
    const double lo = d(b0, b1, 100.0), hi = d(b0, b1, 4800.0);
    report("BOOST lifts the upper range, not the bass", hi > 10.0 && std::abs(lo) < 1.0, fmt("%.1f dB at 100 Hz, %.1f dB at 4.8 kHz", lo, hi));
    double last = 1.0e9; bool falling = true; std::string all;
    for (int k = 0; k < Amp::kFacPositions; ++k) {
        const double g = gainDb({.fac = k}, 100.0) - gainDb({.fac = k}, 4800.0);
        falling = falling && g < last; last = g; all += fmt(" %.1f", g);
    }
    report("F.A.C. removes more bass per step", falling, "100 Hz against 4.8 kHz:" + all + " dB");
}

void testStability() {
    const Settings s{.volume = 0.6, .boost = 0.5, .fac = 1};
    const double g176 = gainDb(s, 1000.0, 0.001, 176000.0), g192 = gainDb(s, 1000.0), g384 = gainDb(s, 1000.0, 0.001, 384000.0), g48 = gainDb(s, 1000.0, 0.001, 48000.0);
    report("Rate independence", std::max({std::abs(g176 - g192), std::abs(g384 - g192), std::abs(g48 - g192)}) < 0.3,
           fmt("48k %.2f, 176k %.2f, 192k %.2f, 384k %.2f dB", g48, g176, g192, g384));
    for (double rate : {48000.0, 192000.0}) {
        auto a = makeAmp({.volume = 1.0, .bass = 1.0, .treble = 1.0, .boost = 1.0}, rate);
        const int n = static_cast<int>(rate);
        double tail = 0.0;
        for (int k = 0; k < 2 * n; ++k) {
            const double y = a->processSample(k < n / 10 ? static_cast<float>(0.3 * std::sin(2.0 * kPi * 330.0 * k / rate)) : 0.0f);
            if (k > 2 * n - n / 10) tail = std::max(tail, std::abs(y));
        }
        report("Quiet after a burst, all controls full", tail < 0.1 && a->getFailures() == 0, fmt("%.0f Hz: %.4f V", rate, tail));
    }
    auto a = makeAmp({.volume = 0.5});
    double peak = 0.0;
    for (int k = 0; k < 60000; ++k) {
        if (k % 5000 == 2500) a->setFac((k / 5000) % 6);
        peak = std::max(peak, std::abs(static_cast<double>(a->processSample(0.0f))));
    }
    report("F.A.C. switches without a click at rest", peak < 0.05, fmt("largest output %.4f V", peak));
}
} // namespace

// The host and the oversampling switch prepare a playing amp again, at the same or another rate.
void testPrepareAgain() {
    double worst = 0.0;
    unsigned failed = 0;
    for (int fac = 0; fac < Amp::kFacPositions; ++fac) for (double before : {48000.0, kRate}) {
        const Settings s{.volume = 0.6, .boost = 0.5, .fac = fac};
        auto fresh = makeAmp(s), again = makeAmp(s, before);
        auto in = [](int k) { return static_cast<float>(0.05 * std::sin(2.0 * kPi * 440.0 * k / kRate)); };
        for (int k = 0; k < 4000; ++k) (void)again->processSample(in(k));
        again->prepare(kRate);
        for (int k = 0; k < 4000; ++k)
            worst = std::max(worst, std::abs(static_cast<double>(again->processSample(in(k))) - fresh->processSample(in(k))));
        failed += again->getFailures();
    }
    report("Prepared again while playing", worst < 1.0e-6 && failed == 0,
           fmt("largest difference to a new amp %.2g V, %.0f solver failures, all F.A.C. positions", worst, static_cast<double>(failed)));
}

int main() {
    testIdle();
    testPassiveNetworks();
    testCathodeAndFeedback();
    testPower();
    testControls();
    testStability();
    testPrepareAgain();
    std::printf("%s (%d failures)\n", failures ? "FAILED" : "ALL PASSED", failures);
    return failures ? 1 : 0;
}
