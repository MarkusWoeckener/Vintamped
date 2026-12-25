// Round Fuzz factory versions (#115): germanium default, silicon BC108C version.
#include "dsp/circuits/pedals/RoundFuzzGe.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>

namespace {
int g_failed = 0, g_passed = 0;
void report(const std::string& name, bool pass, const std::string& msg) {
    (pass ? g_passed : g_failed)++;
    std::cout << (pass ? "[PASS] " : "[FAIL] ") << name << "\n       " << msg << "\n";
}
using dsp::circuits::pedals::RoundFuzzGe;
constexpr double kPi = std::numbers::pi;

float run(RoundFuzzGe& f, int n, double amp, double freq, double fs, double* peak = nullptr, bool* finite = nullptr) {
    float y = 0.0f;
    for (int i = 0; i < n; ++i) {
        y = f.processSample(static_cast<float>(amp * std::sin(2.0 * kPi * freq * i / fs)));
        if (finite && !std::isfinite(y)) *finite = false;
        if (peak) *peak = std::max(*peak, double(std::abs(y)));
    }
    return y;
}

// Switching back to germanium gives exactly the output of a fresh germanium pedal.
void testGermaniumDefaultUnchanged() {
    const double fs = 192000.0;
    RoundFuzzGe a, b;
    for (auto* f : {&a, &b}) { f->setLoadParameters(1.0e6f, 34000.0f, 200.0e-12f); f->setFuzz(0.8f); f->setVolume(0.7f); f->prepare(fs); }
    b.setSilicon(true);
    run(b, 5000, 0.2, 196.0, fs);
    b.setSilicon(false);
    bool same = !a.getSilicon() && !b.getSilicon();
    for (int i = 0; i < 20000 && same; ++i) {
        const float x = static_cast<float>(0.2 * std::sin(2.0 * kPi * 196.0 * i / fs));
        const float ya = a.processSample(x), yb = b.processSample(x);
        same = std::memcmp(&ya, &yb, sizeof(float)) == 0;
    }
    report("Round Fuzz: germanium is the default and is restored bit-exactly", same, same ? "identical" : "differs");
}

// The germanium pair sits at the bias of a well-selected Fuzz Face: Q1 collector -0.5 to -0.7 V
// (ElectroSmash), Q2 collector -4.5 to -5 V (Fuzz Central).
void testGermaniumBias() {
    RoundFuzzGe f;
    f.setFuzz(1.0f);
    f.prepare(192000.0);
    run(f, 192000, 0.0, 440.0, 192000.0);
    const auto d = f.getDCState();
    const bool ok = d.vc1 <= -0.5f && d.vc1 >= -0.7f && d.vc2 <= -4.5f && d.vc2 >= -5.0f;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3) << "Q1 collector " << d.vc1 << " V, Q2 collector " << d.vc2 << " V";
    report("Round Fuzz Ge: collector voltages at the documented bias", ok, m.str());
}

// Silicon DC operating point satisfies KCL of the factory netlist (independent Ebers-Moll in double).
void testSiliconOperatingPoint() {
    RoundFuzzGe f;
    f.prepare(192000.0);
    f.setSilicon(true);
    // Mirror back to NPN voltages above ground.
    const auto op = f.getDCOperatingPoint();
    const auto d = f.getDCState(); // running state after reset and warm-up
    const double settle = std::max({std::abs(d.vb1 - op[0]), std::abs(d.vc1 - op[1]), std::abs(d.ve2 - op[2]), std::abs(d.vc2 - op[3])});
    const double vb1 = -double(op[0]), vc1 = -double(op[1]), ve2 = -double(op[2]), vc2 = -double(op[3]);
    // Injection-form Ebers-Moll (I_ES = I_CS = Is): alpha_F = hFE / (hFE + 1), alpha_R = BR / (BR + 1).
    const double vt = 0.026 * 1.05, is = 2.0e-3 * std::exp(-0.62 / vt), aF = 500.0 / 501.0, aR = 5.0 / 6.0;
    auto npn = [&](double vbe, double vbc, double& ic, double& ib) {
        const double iE = is * (std::exp(vbe / vt) - 1.0), iC = is * (std::exp(vbc / vt) - 1.0);
        ic = aF * iE - iC;
        ib = (iE - aR * iC) - ic;
    };
    double ic1, ib1, ic2, ib2;
    npn(vb1, vb1 - vc1, ic1, ib1);
    npn(vc1 - ve2, vc1 - vc2, ic2, ib2);
    const double ie2 = ic2 + ib2;
    const double r1 = ib1 - (ve2 - vb1) / 100000.0;                  // Q1 base: 100k from Q2 emitter
    const double r2 = (9.0 - vc1) / 33000.0 - ic1 - ib2;             // Q1 collector node
    const double r3 = ie2 - ve2 / 1000.0 - (ve2 - vb1) / 100000.0;   // Q2 emitter: 1k fuzz pot + 100k
    const double r4 = (9.0 - vc2) / (330.0 + 8200.0) - ic2;          // Q2 collector: 330R + 8k2
    const double worst = std::max({std::abs(r1), std::abs(r2), std::abs(r3), std::abs(r4)});
    const bool ok = worst < 1.0e-8 && settle < 1.0e-3 && vb1 > 0.5 && vb1 < 0.7 && vc2 > 3.0 && vc2 < 6.5;
    std::ostringstream m;
    m << std::fixed << std::setprecision(4) << "NPN: Vb1 " << vb1 << ", Vc1 " << vc1 << ", Ve2 " << ve2 << ", Vc2 " << vc2
      << " V; KCL residual " << std::scientific << worst << " A (< 1e-8), state after reset within " << settle << " V";
    report("Round Fuzz Si: DC operating point solves the factory netlist", ok, m.str());
}

void testSiliconRobustAndHotter() {
    const double fs = 192000.0;
    bool finite = true;
    double worstPeak = 0.0;
    for (float fuzz : {0.0f, 0.5f, 1.0f}) {
        for (double amp : {0.01, 0.3, 1.5}) {
            RoundFuzzGe f;
            f.setLoadParameters(1.0e6f, 34000.0f, 200.0e-12f);
            f.setFuzz(fuzz);
            f.setVolume(1.0f);
            f.prepare(fs);
            f.setSilicon(true);
            run(f, 40000, amp, 110.0, fs, &worstPeak, &finite);
        }
    }
    report("Round Fuzz Si: finite and bounded over FUZZ x level", finite && worstPeak < 9.0,
           "peak " + std::to_string(worstPeak) + " V");

    auto gain = [&](bool si) {
        RoundFuzzGe f;
        f.setLoadParameters(1.0e6f, 34000.0f, 200.0e-12f);
        f.setFuzz(1.0f);
        f.setVolume(1.0f);
        f.prepare(fs);
        f.setSilicon(si);
        double s = 0.0, c = 0.0;
        for (int i = 0; i < 96000; ++i) {
            const double ph = 2.0 * kPi * 1000.0 * i / fs;
            const double y = f.processSample(static_cast<float>(1.0e-4 * std::sin(ph)));
            if (i >= 48000) { s += y * std::sin(ph); c += y * std::cos(ph); }
        }
        return 20.0 * std::log10(std::hypot(s, c) / (24000.0 * 1.0e-4));
    };
    const double gGe = gain(false), gSi = gain(true);
    std::ostringstream m;
    m << std::fixed << std::setprecision(1) << "small-signal gain at full FUZZ: Ge " << gGe << " dB, Si " << gSi << " dB";
    report("Round Fuzz Si: BC108C (hFE 500) gives more gain than the germanium pair", gSi > gGe + 3.0, m.str());
}
// Solver precision: with no input the silicon pedal must be silent (no Newton jitter).
void testSiliconSilentAtRest() {
    RoundFuzzGe f;
    f.setLoadParameters(1.0e6f, 34000.0f, 200.0e-12f);
    f.setFuzz(1.0f);
    f.setVolume(1.0f);
    f.prepare(192000.0);
    f.setSilicon(true);
    double peak = 0.0;
    for (int i = 0; i < 192000; ++i) {
        const float y = f.processSample(0.0f);
        if (i > 96000) peak = std::max(peak, double(std::abs(y)));
    }
    report("Round Fuzz Si: silent input stays below 1 uV (no solver jitter)", peak < 1.0e-6,
           "peak " + std::to_string(peak * 1.0e6) + " uV");
}
} // namespace

int main() {
    std::cout << "=== Round Fuzz version tests ===\n";
    testGermaniumDefaultUnchanged();
    testGermaniumBias();
    testSiliconOperatingPoint();
    testSiliconRobustAndHotter();
    testSiliconSilentAtRest();
    std::cout << "\nROUND FUZZ VERSIONS: " << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
