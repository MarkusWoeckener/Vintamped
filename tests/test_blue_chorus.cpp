// Blue Chorus (#157): bucket-brigade chorus after the CE-2.
//
// The references are solved here from the netlist of the factory schematic, not with the
// pedal's own code: complex nodal analysis for the dry and the wet path, the clock and LFO
// against published measurements, the chip against its data-sheet figures.
#include "dsp/circuits/PedalRig.h"
#include "dsp/circuits/pedals/BlueChorus.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace {
int g_failed = 0, g_passed = 0;
void report(const std::string& name, bool pass, const std::string& msg) {
    (pass ? g_passed : g_failed)++;
    std::cout << (pass ? "[PASS] " : "[FAIL] ") << name << "\n       " << msg << "\n";
}
using dsp::circuits::pedals::BlueChorus;
using dsp::circuits::pedals::BucketBrigade;
using cd = std::complex<double>;
constexpr double kPi = std::numbers::pi;

// ---------------------------------------------------------------------------------------
// Reference: dense complex nodal analysis. Transistors hFE 300 at the operating point of a
// 10k emitter resistor, ideal op-amps.
// ---------------------------------------------------------------------------------------
class Nodal {
public:
    explicit Nodal(int nodes, double f) : n_(nodes + 1), m_(static_cast<size_t>(n_ * (n_ + 1))), s_(0.0, 2.0 * kPi * f) {}
    void y(int a, int b, cd v) {
        if (a >= 0) at(a, a) += v;
        if (b >= 0) at(b, b) += v;
        if (a >= 0 && b >= 0) { at(a, b) -= v; at(b, a) -= v; }
    }
    void r(int a, int b, double v) { y(a, b, 1.0 / v); }
    void c(int a, int b, double v) { y(a, b, s_ * v); }
    void q(int b, int e, double rBase) {
        const double gm = (4.5 - 0.63) / (10e3 + rBase / 300.0) / 0.02585;
        y(b, e, gm / 300.0);
        at(e, b) -= gm; at(e, e) += gm;
    }
    cd solve(int out) {                                        // node 0 driven with 1 V
        at(n_ - 1, 0) = 1.0; at(0, n_ - 1) = 1.0; at(n_ - 1, n_) = 1.0;
        for (int i = 0; i < n_; ++i) {
            int p = i;
            for (int k = i + 1; k < n_; ++k) if (std::abs(at(k, i)) > std::abs(at(p, i))) p = k;
            for (int k = 0; k <= n_; ++k) std::swap(at(i, k), at(p, k));
            for (int k = 0; k < n_; ++k) if (k != i) {
                const cd f = at(k, i) / at(i, i);
                if (f != cd{}) for (int j = i; j <= n_; ++j) at(k, j) -= f * at(i, j);
            }
        }
        return at(out, n_) / at(out, out);
    }
private:
    cd& at(int r, int c) { return m_[static_cast<size_t>(r * (n_ + 1) + c)]; }
    int n_;
    std::vector<cd> m_;
    cd s_;
};
cd par(cd a, cd b) { return a * b / (a + b); }

cd sallenKey(double f, double cIn, double rBias, bool withOutput) {
    Nodal n(withOutput ? 7 : 6, f);
    n.c(0, 1, cIn); n.r(1, -1, rBias);
    n.r(1, 2, 10e3); n.c(2, -1, 3.3e-9); n.r(2, 3, 10e3); n.c(3, 5, 8.2e-9); n.r(3, 4, 10e3); n.c(4, -1, 470e-12);
    n.q(4, 5, rBias + 30e3); n.r(5, -1, 10e3);
    if (withOutput) { n.c(5, 6, 33e-9); n.r(6, -1, 1e6); n.r(6, -1, 47e3); }
    return n.solve(withOutput ? 6 : 5);
}
struct Paths { cd dry, wet; };
Paths response(double f, double clock, double rLeak, double rStop, double cIn) {
    const cd s(0.0, 2.0 * kPi * f);
    const cd zIn = 1.0 / (s * 0.47e-6) + par(47e3, 10e3 + 1.0 / (s * 6.8e-9));
    Nodal n(4, f);
    n.r(0, 1, 1e3); n.c(1, 2, 47e-9); n.r(2, -1, 470e3); n.q(2, 3, 470e3); n.r(3, -1, 10e3); n.y(3, -1, 1.0 / zIn);
    const cd pre = -n.solve(3) / zIn * par(47e3, 1.0 / (s * 100e-12));
    const cd fb = par(par(47e3, 1.0 / (s * 100e-12)), 10e3 + 1.0 / (s * 6.8e-9));
    const cd zG = rStop + 1.0 / (s * cIn), zJ = par(par(100e3, rLeak), zG);
    const cd jack = zJ / (zJ + 470.0 + 1.0 / (s * 1e-6)) / (s * cIn * zG);
    // 512 clock periods, output hold of one period, charge left behind in the transfers.
    const cd w = s / clock;
    const cd chip = std::exp(-512.0 * w) * (1.0 - std::exp(-w)) / w * std::exp(-0.12 * clock / 40e3 * (1.0 - std::exp(-w)));
    const cd out = -fb / 47e3 * jack;
    return {pre * out, pre * out * sallenKey(f, 33e-9, 100e3, false) * chip * sallenKey(f, 33e-9, 330e3, true)};
}

cd measure(BlueChorus& p, double fs, double f, double amp, int settle, int n) {
    cd x{}, y{};
    for (int i = 0; i < settle + n; ++i) {
        const double ph = 2.0 * kPi * f * i / fs;
        const double o = p.processSample(static_cast<float>(amp * std::sin(ph)));
        if (i >= settle) { const cd e(std::cos(ph), -std::sin(ph)); x += amp * std::sin(ph) * e; y += o * e; }
    }
    return y / x;
}

void testResponse() {
    const double fs = 768000.0;                                // far above the filters: no warping to correct
    double worst = 0.0, at = 0.0;
    for (double f : {41.0, 82.0, 165.0, 330.0, 700.0, 1310.0, 2600.0, 4100.0, 6600.0, 9000.0}) {
        BlueChorus p;
        p.setDepth(0.0f);
        p.setLoadParameters(1.0e6f, 68.0e3f, 100.0e-12f);
        p.prepare(fs);
        const int n = static_cast<int>(std::lround(std::max(4.0, std::floor(0.1 * f)) * fs / f));
        const cd got = measure(p, fs, f, 2.0e-3, 400000, n);
        const Paths want = response(f, p.getClockFrequency(), 1.0e6, 68.0e3, 100.0e-12);
        const double err = std::abs(got - want.dry - want.wet);
        if (err > worst) { worst = err; at = f; }
    }
    std::ostringstream m;
    const Paths a = response(330.0, 110e3, 1e6, 0.001, 1e-13), b = response(6600.0, 110e3, 1e6, 0.001, 1e-13);
    m << "worst complex error " << worst << " at " << at << " Hz (limit 0.01); |dry| " << std::abs(a.dry) << ", |wet| "
      << std::abs(a.wet) << " at 330 Hz, |wet| " << std::abs(b.wet) << " at 6.6 kHz";
    report("dry and wet path match the netlist from 41 Hz to 9 kHz", worst < 0.01, m.str());
}

void testClockAndLfo() {
    auto range = [](float depth) {
        BlueChorus p;
        p.setRate(0.3f); p.setDepth(depth);
        p.prepare(48000.0);
        double lo = 1e9, hi = 0.0;
        for (int i = 0; i < 48000 * 3; ++i) {
            (void)p.processSample(0.0f);
            lo = std::min(lo, p.getClockFrequency()); hi = std::max(hi, p.getClockFrequency());
        }
        return std::pair{lo, hi};
    };
    const auto rest = range(0.0f), noon = range(0.5f), full = range(1.0f);
    std::ostringstream m;
    m << "DEPTH 0: " << rest.first / 1e3 << " kHz (110 measured); noon: " << noon.first / 1e3 << " .. " << noon.second / 1e3
      << " kHz (100 .. 128 measured); full: " << full.first / 1e3 << " .. " << full.second / 1e3 << " kHz = "
      << 512e3 / full.second << " .. " << 512e3 / full.first << " ms";
    report("clock sweep as measured on a unit", std::abs(rest.first / 110e3 - 1) < 0.002 && std::abs(rest.second / 110e3 - 1) < 0.002
           && std::abs(noon.first / 100e3 - 1) < 0.04 && std::abs(noon.second / 128e3 - 1) < 0.04, m.str());

    auto rate = [](float r) {
        BlueChorus p;
        p.setRate(r);
        p.prepare(8000.0);
        int crossings = 0, first = 0, last = 0;
        double prev = 0.0;
        for (int i = 0; i < 8000 * 20; ++i) {
            (void)p.processSample(0.0f);
            const double t = p.getTriangle();
            if (prev < 0.0 && t >= 0.0) { if (!crossings) first = i; ++crossings; last = i; }
            prev = t;
        }
        return 8000.0 * (crossings - 1) / (last - first);
    };
    const double slow = rate(0.0f), fast = rate(1.0f);
    // Fastest: R30 / (4 C19 R29 R32); slowest: the same with 10k of 110k and the pot's source resistance.
    const double wantFast = 47.0 / (4.0 * 0.1 * 33.0), wantSlow = wantFast * (10.0 / 110.0) / (1.0 + 10e3 * 100e3 / 110e3 / 1e6);
    std::ostringstream r;
    r << slow << " .. " << fast << " Hz (parts: " << wantSlow << " .. " << wantFast << "; measured about 0.3 .. 3.5)";
    report("LFO rate range", std::abs(slow / wantSlow - 1) < 0.01 && std::abs(fast / wantFast - 1) < 0.01, r.str());
}

// Third harmonic and up, relative to the fundamental, of the chip alone.
double thd(double supply, double vrms) {
    BucketBrigade<1024> b(supply);
    const int n = 4000, k = 100;                               // 1 kHz at a 40 kHz clock
    std::array<cd, 12> h{};
    for (int i = 0; i < n + 2000; ++i) {
        const double y = b.tick(vrms * std::sqrt(2.0) * std::sin(2 * kPi * k * i / n));
        if (i >= 2000) for (size_t j = 1; j < h.size(); ++j) h[j] += y * std::polar(1.0, -2 * kPi * static_cast<double>(j) * k * i / n);
    }
    double s = 0.0;
    for (size_t j = 2; j < h.size(); ++j) s += std::norm(h[j]);
    return std::sqrt(s / std::norm(h[1]));
}

void testChip() {
    const double a = thd(15.0, 0.78), b = thd(15.0, 1.2), c = thd(9.0, 0.72);
    std::ostringstream m;
    m << "15 V: " << 100 * a << " % at 0.78 Vrms (0.5), " << 100 * b << " % at 1.2 Vrms (2.5); 9 V: " << 100 * c << " % at 0.72 Vrms";
    report("bucket-brigade distortion as in the data sheet", std::abs(a - 0.005) < 0.001 && std::abs(b - 0.025) < 0.002 && std::abs(c - b) < 1e-3, m.str());

    BucketBrigade<1024> d;
    int first = -1; double sum = 0.0, biggest = 0.0;
    for (int i = 0; i < 2000; ++i) {
        const double y = d.tick(i == 0 ? 0.01 : 0.0);
        if (first < 0 && y > 0.0) first = i;
        sum += y; biggest = std::max(biggest, y);
    }
    std::ostringstream l;
    l << "an input sample leaves after " << first << " clock periods, charge " << sum / 0.01 << ", largest cell " << biggest / 0.01;
    report("1024 stages delay by 512 clock periods", first == 512 && std::abs(sum / 0.01 - 1.0) < 1e-4, l.str());
}

// The clock runs asynchronously to the samples: the result must not depend on the sample rate.
void testConvergence() {
    auto render = [](int over) {
        const double fs = 48000.0 * over;
        BlueChorus p;
        p.setRate(1.0f); p.setDepth(1.0f);
        p.setLoadParameters(1.0e6f, 68.0e3f, 100.0e-12f);
        p.prepare(fs);
        std::vector<double> y;
        for (int i = 0; i < 48000 * over; ++i) {
            const double t = i / fs;
            const double x = 0.4 * std::sin(2 * kPi * 220.0 * t) + 0.2 * std::sin(2 * kPi * 1870.0 * t);
            const double o = p.processSample(static_cast<float>(x));
            if (i % over == 0 && i > 24000 * over) y.push_back(o);
        }
        return y;
    };
    const auto a = render(4), b = render(32);
    double e = 0.0, r = 0.0;
    for (size_t i = 0; i < a.size(); ++i) { e += (a[i] - b[i]) * (a[i] - b[i]); r += b[i] * b[i]; }
    std::ostringstream m;
    m << "192 kHz against 1536 kHz, full sweep, 0.6 V peak: " << 20 * std::log10(std::sqrt(e / r)) << " dB";
    report("sweep independent of the sample rate", std::sqrt(e / r) < 0.01, m.str());
}

void testRobust() {
    bool finite = true; double peak = 0.0;
    for (double fs : {44100.0, 192000.0, 384000.0}) {
        BlueChorus p;
        p.setRate(1.0f); p.setDepth(1.0f);
        p.prepare(fs);
        unsigned s = 1;
        for (int i = 0; i < 60000; ++i) {
            s = s * 1664525u + 1013904223u;
            const float y = p.processSample(static_cast<float>(4.0 * std::sin(2 * kPi * 97.0 * i / fs) + 8.0 * (s / 4294967296.0 - 0.5)));
            finite &= std::isfinite(y) != 0;
            peak = std::max(peak, static_cast<double>(std::abs(y)));
            if (i % 5000 == 0) { p.setRate(static_cast<float>(s % 100) / 99.0f); p.setDepth(static_cast<float>(s % 7) / 6.0f); }
        }
    }
    std::ostringstream m; m << "output peak " << peak << " V";
    report("8 V peak noise: finite, bounded by the op-amp swing", finite && peak < 6.1, m.str());

    BlueChorus q;
    q.prepare(192000.0);
    double rest = 0.0;
    for (int i = 0; i < 192000; ++i) rest = std::max(rest, static_cast<double>(std::abs(q.processSample(0.0f))));
    std::ostringstream r; r << "output without input " << rest << " V";
    report("silence stays silent", rest < 1e-6, r.str());

    auto rig = std::make_unique<dsp::circuits::PedalRig>();
    rig->prepare(48000.0, 64);
    rig->setPedalType(dsp::circuits::PedalType::BlueChorus);
    std::array<double, 3> e{};
    std::array<std::vector<float>, 3> out;
    for (size_t pass = 0; pass < 3; ++pass) {
        rig->setPedalDrive(pass == 1 ? 1.0f : 0.0f);
        rig->setPedalLevel(pass == 2 ? 1.0f : 0.3f);
        rig->reset();
        out[pass].resize(24000);
        for (size_t i = 0; i < out[pass].size(); ++i) out[pass][i] = 0.3f * static_cast<float>(std::sin(2 * kPi * 440.0 * static_cast<double>(i) / 48000.0));
        rig->processBlock(out[pass].data(), out[pass].size());
        for (size_t i = 0; i < out[pass].size(); ++i) e[pass] += std::pow(out[pass][i] - out[0][i], 2.0);
    }
    std::ostringstream w; w << "change by RATE " << e[1] << ", by DEPTH " << e[2];
    report("PedalRig: RATE and DEPTH reach the circuit", e[1] > 1.0 && e[2] > 1.0, w.str());

    // Another pedal in between must not leave old sound in the delay line.
    std::vector<float> loud(4800, 0.5f), quiet(4800, 0.0f);
    rig->processBlock(loud.data(), loud.size());
    rig->setPedalType(dsp::circuits::PedalType::None);
    rig->setPedalType(dsp::circuits::PedalType::BlueChorus);
    rig->processBlock(quiet.data(), quiet.size());
    double left = 0.0;
    for (size_t i = 1500; i < quiet.size(); ++i) left = std::max(left, static_cast<double>(std::abs(quiet[i])));
    std::ostringstream c; c << "output after switching back " << left;
    report("the delay line is empty after a pedal change", left < 1e-3, c.str());
}
} // namespace

int main() {
    std::cout << std::setprecision(5);
    testChip();
    testResponse();
    testClockAndLfo();
    testConvergence();
    testRobust();
    std::cout << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
