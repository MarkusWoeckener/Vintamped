// Analog Echo (#158): bucket-brigade delay after the DM-2 (MN3005 version).
//
// The references are solved here from the netlist of the factory schematic, not with the
// pedal's own code: complex nodal analysis for the dry path and the delay-line filters, the
// compander against its data-sheet law, the clock against the specified delay range.
#include "dsp/circuits/PedalRig.h"
#include "dsp/circuits/pedals/AnalogEcho.h"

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
using dsp::circuits::pedals::AnalogEcho;
using dsp::circuits::pedals::Compressor;
using dsp::circuits::pedals::Expander;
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

struct Paths { cd dry, pre, line, sum; };
/// pre: jack to compressor; dry: jack to output; line: compressor output to expander input; sum: expander output to jack (ECHO 1, INTENSITY 0).
Paths response(double f, double clock) {
    const cd s(0.0, 2.0 * kPi * f);
    const cd zIn = 1.0 / (s * 1e-6) + par(47e3, 10e3 + 1.0 / (s * 6.8e-9));
    Nodal n(4, f);
    n.r(0, 1, 10e3); n.c(1, 2, 47e-9); n.r(2, -1, 470e3); n.q(2, 3, 470e3); n.r(3, -1, 10e3); n.y(3, -1, 1.0 / zIn);
    const cd pre = -n.solve(3) / zIn * par(47e3, 1.0 / (s * 100e-12));
    const cd fb = par(par(47e3, 1.0 / (s * 100e-12)), 10e3 + 1.0 / (s * 6.8e-9));
    const cd zJ = par(100e3, 1e6), jack = zJ / (zJ + 470.0 + 1.0 / (s * 1e-6));
    const cd out = -fb / 47e3 * jack;

    Nodal a(6, f);
    a.r(0, 1, 10e3); a.c(1, -1, 6.8e-9); a.r(1, 2, 10e3); a.c(2, 4, 82e-9); a.r(2, 3, 10e3); a.c(3, -1, 330e-12);
    a.q(3, 4, 30e3); a.r(4, -1, 10e3); a.c(4, 5, 1e-6); a.r(5, -1, 100e3);
    const double lossy = 0.48 * clock / 40e3;
    const cd w = s / clock;
    const cd chip = std::exp(-2048.0 * w) * (1.0 - std::exp(-w)) / w * std::exp(-lossy * (1.0 - std::exp(-w)));
    // Outputs: node 0 behind 5k of the CANCEL trimmer, the other half with 100k to the supply.
    Nodal b(10, f);
    b.r(0, 9, 5e3); b.r(9, -1, 105e3); b.r(9, 1, 10e3); b.c(1, -1, 2.2e-9);
    b.r(1, 2, 10e3); b.c(2, 4, 33e-9); b.r(2, 3, 10e3); b.c(3, -1, 1e-9); b.q(3, 4, 30e3); b.r(4, -1, 10e3);
    b.r(4, 5, 10e3); b.c(5, 7, 39e-9); b.r(5, 6, 10e3); b.c(6, -1, 330e-12); b.q(6, 7, 20e3); b.r(7, -1, 10e3);
    b.c(7, 8, 10e-6); b.r(8, -1, 10e3); b.r(8, -1, 20e3);

    Nodal e(2, f);
    e.c(0, 1, 0.5e-6); e.r(1, -1, 50e3); e.r(1, -1, 50e3); e.y(1, -1, 1.0 / (47e3 + 1.0 / (s * 1e-6)));
    const cd echo = e.solve(1) / (47e3 + 1.0 / (s * 1e-6)) * -fb * jack;
    return {pre * out, pre, a.solve(5) * chip * b.solve(8), echo};
}

cd measure(AnalogEcho& p, double fs, double f, double amp, int settle, int n) {
    cd x{}, y{};
    for (int i = 0; i < settle + n; ++i) {
        const double ph = 2.0 * kPi * f * i / fs, v = amp * std::sin(ph);
        const double o = p.processSample(static_cast<float>(v));
        if (i >= settle) { const cd e(std::cos(ph), -std::sin(ph)); x += v * e; y += o * e; }
    }
    return y / x;
}

void testResponse() {
    const double fs = 384000.0;
    double worstDry = 0.0, worstEcho = 0.0;
    std::ostringstream m;
    for (double f : {82.0, 165.0, 330.0, 700.0, 1310.0, 1700.0, 2600.0}) {
        const double amp = 0.02;
        const int n = static_cast<int>(std::lround(std::floor(0.15 * f) * fs / f));
        std::array<cd, 2> got{};
        double clock = 0.0;
        for (int k = 0; k < 2; ++k) {
            AnalogEcho p;
            p.setRepeatRate(0.9f); p.setIntensity(0.0f); p.setEcho(static_cast<float>(k));
            p.setLoadParameters(1.0e6f);
            p.prepare(fs);
            clock = p.getClockFrequency();
            got[static_cast<size_t>(k)] = measure(p, fs, f, amp, static_cast<int>(0.35 * fs), n);
        }
        const Paths want = response(f, clock);
        worstDry = std::max(worstDry, std::abs(got[0] - want.dry));
        // Steady sine: the gain cells conduct 1 / 14k per volt of mean |v|. The compressor's
        // operating-point branch (10k, 10u, 10k) carries a little signal at low notes.
        const cd v = amp * want.pre, branch = 1.0 / (20e3 + 1e8 * cd(0.0, 2 * kPi * f * 10e-6));
        cd c = v;
        for (int k = 0; k < 200; ++k) c = 0.5 * (c - v / 20e3 / (std::abs(c) * 2 / kPi / 14e3 + branch));
        const cd b = want.line * c;
        const cd echo = got[1] - got[0], ref = -20e3 * std::abs(b) * 2 / kPi / 14e3 * b * want.sum / amp;
        const double err = std::abs(echo - ref) / std::abs(ref);
        worstEcho = std::max(worstEcho, err);
        m << f << " Hz " << std::abs(echo) << " (" << std::abs(ref) << ") " << 100 * err << " %  ";
    }
    std::ostringstream d; d << "worst complex error " << worstDry << " (limit 0.01)";
    report("dry path matches the netlist", worstDry < 0.01, d.str());
    m << "\n       worst relative error " << worstEcho << " (limit 0.05)";
    report("single echo: filters of the netlist, squared by the compander", worstEcho < 0.05, m.str());
}

void testCompander() {
    const double fs = 192000.0;
    auto sine = [&](auto&& step, double vrms) {
        double a = 0.0; int n = 0;
        for (int i = 0; i < 96000; ++i) {
            const double y = step(vrms * std::sqrt(2.0) * std::sin(2 * kPi * 1000.0 * i / fs));
            if (i >= 76800) { a += y * y; ++n; }
        }
        return std::sqrt(a / n);
    };
    bool ok = true;
    std::ostringstream m;
    for (double db : {0.0, -10.0, -20.0, -30.0, -40.0}) {
        const double in = 0.775 * std::pow(10.0, db / 20.0);
        Compressor c; c.prepare(fs, 220e-9);
        Expander e; e.prepare(fs, 220e-9);
        const double comp = 20 * std::log10(sine([&](double v) { return c.process(v / 20e3, 1.0 / 20e3); }, in) / 0.775);
        const double exp = 20 * std::log10(sine([&](double v) { return e.process(v); }, in) / 0.775);
        ok &= std::abs(comp - db / 2) < 0.5 && std::abs(exp - 2 * db) < 1.0;
        m << db << " dB: compressor " << comp << ", expander " << exp << ";  ";
    }
    report("compander 2:1 around 0.775 Vrms (data sheet +-1 dB)", ok, m.str());
}

void testClock() {
    AnalogEcho p;
    p.setRepeatRate(0.0f);
    const double slow = p.getDelaySeconds(), clock = p.getClockFrequency();
    p.setRepeatRate(1.0f);
    const double fast = p.getDelaySeconds();
    std::ostringstream m;
    m << 1e3 * fast << " .. " << 1e3 * slow << " ms (specified 20 .. 300), slowest clock " << clock << " Hz";
    report("REPEAT RATE covers the specified delay range", std::abs(slow - 0.3) < 1e-6 && std::abs(fast - 0.02) < 0.0015, m.str());

    // A click must come back after the delay time (plus the group delay of the filters).
    const double fs = 192000.0;
    AnalogEcho q;
    q.setRepeatRate(0.6f); q.setIntensity(0.0f); q.setEcho(1.0f);
    q.prepare(fs);
    double best = 0.0; int at = 0;
    for (int i = 0; i < static_cast<int>(0.4 * fs); ++i) {
        const double t = i / fs, y = q.processSample(static_cast<float>(t < 0.002 ? 0.2 * std::sin(kPi * t / 0.002) : 0.0));
        if (t > 0.03 && std::abs(y) > best) { best = std::abs(y); at = i; }
    }
    const double heard = at / fs - 0.001;
    std::ostringstream h; h << "echo after " << 1e3 * heard << " ms, delay line " << 1e3 * q.getDelaySeconds() << " ms";
    report("the echo arrives after 2048 clock periods", heard > q.getDelaySeconds() && heard < q.getDelaySeconds() + 0.001, h.str());
}

struct Tail { std::vector<double> rms, bright; };
Tail tail(float rate, float intensity, double seconds) {
    const double fs = 192000.0;
    AnalogEcho p;
    p.setRepeatRate(rate); p.setIntensity(intensity); p.setEcho(1.0f);
    p.prepare(fs);
    const double d = p.getDelaySeconds();
    Tail out;
    unsigned s = 1;
    double e = 0.0, de = 0.0, prev = 0.0; int n = 0, window = 0;
    for (int i = 0; i < static_cast<int>(seconds * fs); ++i) {
        const double t = i / fs;
        s = s * 1664525u + 1013904223u;
        const double y = p.processSample(static_cast<float>(t < 0.03 ? 0.3 * (s / 2147483648.0 - 1.0) : 0.0));
        e += y * y; de += (y - prev) * (y - prev); prev = y; ++n;
        if (t >= (window + 0.8) * d) {
            out.rms.push_back(std::sqrt(e / n));
            out.bright.push_back(std::sqrt(de / e) * fs / (2 * kPi));
            e = de = 0.0; n = 0; ++window;
        }
    }
    return out;
}

void testRepeats() {
    const auto half = tail(0.0f, 0.5f, 2.4), one = tail(0.0f, 0.0f, 1.3);
    std::ostringstream m;
    m << "INTENSITY 0.5: ";
    for (size_t k = 1; k < 6; ++k) m << 1e3 * half.rms[k] << " mV " << half.bright[k] << " Hz, ";
    m << "INTENSITY 0: second repeat " << 1e3 * one.rms[2] << " mV";
    bool falling = true;
    for (size_t k = 2; k < 6; ++k) falling &= half.rms[k] < half.rms[k - 1];
    report("repeats die away and lose treble; none after the first at INTENSITY 0",
           falling && half.bright[1] < 0.6 * half.bright[0] && half.bright[4] < half.bright[1] && one.rms[2] < 1e-3 * one.rms[1], m.str());

    bool ok = true;
    std::ostringstream o;
    for (float rate : {0.0f, 0.5f, 1.0f}) {
        const auto full = tail(rate, 1.0f, 8.0), low = tail(rate, 0.6f, 8.0);
        const double hold = full.rms.back();
        ok &= hold > 0.05 && hold < 1.5 && std::abs(full.rms.back() / full.rms[full.rms.size() - 2] - 1.0) < 0.2 && low.rms.back() < 1e-4;
        o << "rate " << rate << ": full INTENSITY settles at " << hold << " V (" << full.bright.back() << " Hz), at 0.6 " << low.rms.back() << " V;  ";
    }
    report("full INTENSITY self-oscillates at a bounded level", ok, o.str());
}

void testConvergence() {
    auto render = [](int over) {
        const double fs = 48000.0 * over;
        AnalogEcho p;
        p.setRepeatRate(0.8f); p.setIntensity(0.5f); p.setEcho(1.0f);
        p.setLoadParameters(1.0e6f, 68.0e3f, 100.0e-12f);
        p.prepare(fs);
        std::vector<double> y;
        for (int i = 0; i < 24000 * over; ++i) {
            const double t = i / fs;
            const double x = t < 0.2 ? 0.2 * std::sin(2 * kPi * 220.0 * t) + 0.1 * std::sin(2 * kPi * 1870.0 * t) : 0.0;
            const double o = p.processSample(static_cast<float>(x));
            if (i % over == 0) y.push_back(o);
        }
        return y;
    };
    const auto a = render(4), b = render(32);
    double e = 0.0, r = 0.0;
    for (size_t i = 0; i < a.size(); ++i) { e += (a[i] - b[i]) * (a[i] - b[i]); r += b[i] * b[i]; }
    std::ostringstream m; m << "192 kHz against 1536 kHz with repeats: " << 20 * std::log10(std::sqrt(e / r)) << " dB";
    report("echoes independent of the sample rate", std::sqrt(e / r) < 0.02, m.str());
}

void testRobust() {
    bool finite = true; double peak = 0.0;
    for (double fs : {44100.0, 192000.0, 384000.0}) {
        AnalogEcho p;
        p.setRepeatRate(1.0f); p.setIntensity(1.0f); p.setEcho(1.0f);
        p.prepare(fs);
        unsigned s = 1;
        for (int i = 0; i < 100000; ++i) {
            s = s * 1664525u + 1013904223u;
            const float y = p.processSample(static_cast<float>(4.0 * std::sin(2 * kPi * 97.0 * i / fs) + 8.0 * (s / 4294967296.0 - 0.5)));
            finite &= std::isfinite(y) != 0;
            peak = std::max(peak, static_cast<double>(std::abs(y)));
            if (i % 5000 == 0) { p.setRepeatRate(static_cast<float>(s % 100) / 99.0f); p.setIntensity(static_cast<float>(s % 7) / 6.0f); }
        }
    }
    std::ostringstream m; m << "output peak " << peak << " V";
    report("8 V peak noise: finite, bounded by the op-amp swing", finite && peak < 6.1, m.str());

    AnalogEcho q;
    q.setIntensity(1.0f);
    q.prepare(192000.0);
    double rest = 0.0;
    for (int i = 0; i < 384000; ++i) rest = std::max(rest, static_cast<double>(std::abs(q.processSample(0.0f))));
    std::ostringstream r; r << "output without input " << rest << " V";
    report("silence stays silent", rest < 1e-6, r.str());

    auto rig = std::make_unique<dsp::circuits::PedalRig>();
    rig->prepare(48000.0, 64);
    rig->setPedalType(dsp::circuits::PedalType::AnalogEcho);
    std::array<double, 4> e{};
    std::array<std::vector<float>, 4> out;
    for (size_t pass = 0; pass < 4; ++pass) {
        rig->setPedalDrive(pass == 1 ? 1.0f : 0.8f);
        rig->setPedalTone(pass == 2 ? 1.0f : 0.5f);
        rig->setPedalLevel(pass == 3 ? 0.8f : 0.2f);
        rig->reset();
        out[pass].resize(24000);
        for (size_t i = 0; i < out[pass].size(); ++i) out[pass][i] = 0.3f * static_cast<float>(std::sin(2 * kPi * 440.0 * static_cast<double>(i) / 48000.0));
        rig->processBlock(out[pass].data(), out[pass].size());
        for (size_t i = 0; i < out[pass].size(); ++i) e[pass] += std::pow(out[pass][i] - out[0][i], 2.0);
    }
    std::ostringstream w; w << "change by REPEAT RATE " << e[1] << ", ECHO " << e[2] << ", INTENSITY " << e[3];
    report("PedalRig: all three knobs reach the circuit", e[1] > 1.0 && e[2] > 1.0 && e[3] > 1.0, w.str());

    // Neither another pedal in between nor the footswitch may bring back old echoes.
    double left = 0.0;
    for (bool footswitch : {false, true}) {
        std::vector<float> loud(9600), quiet(19200, 0.0f);
        for (size_t i = 0; i < loud.size(); ++i) loud[i] = 0.5f * static_cast<float>(std::sin(2 * kPi * 440.0 * static_cast<double>(i) / 48000.0));
        rig->processBlock(loud.data(), loud.size());
        // 10 ms of silence with the pedal out of the path empties the resampler.
        std::vector<float> gap(480, 0.0f);
        if (footswitch) rig->setPedalBypass(true); else rig->setPedalType(dsp::circuits::PedalType::None);
        rig->processBlock(gap.data(), gap.size());
        if (footswitch) rig->setPedalBypass(false); else rig->setPedalType(dsp::circuits::PedalType::AnalogEcho);
        rig->processBlock(quiet.data(), quiet.size());
        for (size_t i = 1500; i < quiet.size(); ++i) left = std::max(left, static_cast<double>(std::abs(quiet[i])));
    }
    std::ostringstream c; c << "output after switching back " << left;
    report("the delay line is empty after a pedal change", left < 1e-5, c.str());
}
} // namespace

int main() {
    std::cout << std::setprecision(5);
    testCompander();
    testClock();
    testResponse();
    testRepeats();
    testConvergence();
    testRobust();
    std::cout << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
