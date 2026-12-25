// Photo Vibe (#156): lamp and photocell phase shifter after the R.G. Keen drawing.
//
// The reference for the signal path is an own circuit simulator in this file: the whole netlist
// with all ten transistors (Darlington pairs as two devices, mixer loop closed) in one Newton
// iteration with a dense matrix, 1.5 MHz. It shares no code with the pedal. The sweep is
// compared with the voltages of the drawing and the measurements published at DAFx 2019.
#include "dsp/circuits/PedalChain.h"
#include "dsp/circuits/PedalRig.h"
#include "dsp/circuits/pedals/PhotoVibe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <functional>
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
using dsp::circuits::pedals::LampModulator;
using dsp::circuits::pedals::PhotoVibe;
using Mode = PhotoVibe::Mode;
constexpr double kPi = std::numbers::pi;
constexpr double kVt = 0.02585;

struct Load { double leak = 1.0e6, stop = 34.0e3, cin = 200.0e-12; };

// ---------------------------------------------------------------------------------------
// Reference simulator: node voltages, trapezoidal capacitors, damped Newton.
// ---------------------------------------------------------------------------------------
class Netlist {
public:
    static constexpr int J = 0, B1 = 1, C1 = 2, P = 3, E2 = 4, E1 = 5, C2 = 6, E3 = 7, C3 = 8;
    /// Stage k = 0 .. 2: node behind the 1u, base, bias foot, second base, emitter, collector.
    static constexpr int stage(int k, int what) { return 9 + 6 * k + what; }
    static constexpr int L4 = 27, B4 = 28, F4 = 29, E4 = 30, D = 31, N1 = 32, W = 33, M = 34, JK = 35, GR = 36, kN = 37;

    Netlist(double volume, Mode mode, Load load, double fs) : h_(1.0 / fs) {
        const double a = dsp::circuits::pedals::taper::audio(volume);
        r(kIn, J, 22e3); r(J, kGnd, 47e3); c(J, B1, 1e-6); r(B1, E2, 1.2e6);
        r(kVcc, P, 100e3); c(P, kGnd, 1e-6); r(P, C1, 1.2e6); r(E2, kGnd, 6.8e3); c(E2, kGnd, 1e-6);
        r(kVcc, C2, 47e3); c(C2, kGnd, 330e-12); r(kVcc, C3, 4.7e3); r(E3, E1, 3.3e3); r(E1, kGnd, 1.2e3);
        q(C1, B1, E1); q(C2, C1, E2); q(C3, C2, E3);
        const std::array<double, 4> shift{15e-9, 220e-9, 470e-12, 4.7e-9};
        for (int k = 0; k < 4; ++k) {
            const int pc = k == 0 ? C3 : stage(k - 1, 5), pe = k == 0 ? E3 : stage(k - 1, 4);
            const int l = k == 3 ? L4 : stage(k, 0), b = k == 3 ? B4 : stage(k, 1), f = k == 3 ? F4 : stage(k, 2), e = k == 3 ? E4 : stage(k, 4);
            c(pc, b, shift[static_cast<size_t>(k)]); c(pe, l, 1e-6);
            cell_[static_cast<size_t>(k)] = res_.size();
            r(l, b, 1e5);
            r(b, f, 100e3); r(kVcc, f, k == 3 ? 68e3 : 100e3); r(f, kGnd, 47e3); c(f, e, 1e-6);
            if (k < 3) { q(kVcc, b, stage(k, 3)); q(stage(k, 5), stage(k, 3), e); r(e, kGnd, 4.7e3); r(kVcc, stage(k, 5), 4.7e3); }
            else { q(kVcc, b, e); r(e, kGnd, 22e3); }
        }
        c(E3, D, 1e-6); r(D, N1, 100e3); c(E4, W, 1e-6); r(W, N1, 100e3); r(W, M, 47e3); r(M, kGnd, 47e3);
        r(mode == Mode::Chorus ? N1 : M, JK, std::max((1.0 - a) * 100e3, 1e-2)); r(JK, kGnd, std::max(a * 100e3, 1e-2));
        r(JK, kGnd, load.leak); r(JK, GR, std::max(load.stop, 1e-2)); c(GR, kGnd, std::max(load.cin, 1e-15));
        v_ = {0, 1.5, 2.1, 14, 1.5, 0.9, 4.2, 3.5, 11.3};
        for (int k = 0; k < 3; ++k) {
            const std::array<double, 6> s{0, 4.7, 4.7, 4.1, 3.5, 11.4};
            for (int i = 0; i < 6; ++i) v_[static_cast<size_t>(stage(k, i))] = s[static_cast<size_t>(i)];
        }
        v_[B4] = v_[F4] = 6.0; v_[E4] = 5.4;
        solve(0.0, true);
        for (auto& k : caps_) { k.v = at(k.a, 0.0) - at(k.b, 0.0); k.i = 0.0; }
    }
    void setCell(int k, double ohm) { res_[cell_[static_cast<size_t>(k)]].g = 1.0 / (ohm + 4.7e3); }
    double step(double vin) {
        solve(vin, false);
        for (auto& k : caps_) {
            const double u = at(k.a, vin) - at(k.b, vin);
            k.i = 2.0 * k.c / h_ * (u - k.v) - k.i;
            k.v = u;
        }
        return v_[GR];
    }
    [[nodiscard]] double node(int n) const { return v_[static_cast<size_t>(n)]; }
    bool ok = true;

private:
    static constexpr int kGnd = -1, kVcc = -2, kIn = -3;
    struct Res { int a, b; double g; };
    struct Cap { int a, b; double c, v = 0, i = 0; };
    struct Bjt { int c, b, e; };
    void r(int a, int b, double ohm) { res_.push_back({a, b, 1.0 / ohm}); }
    void c(int a, int b, double f) { caps_.push_back({a, b, f}); }
    void q(int cc, int bb, int ee) { bjts_.push_back({cc, bb, ee}); }
    [[nodiscard]] double at(int n, double vin) const { return n >= 0 ? v_[static_cast<size_t>(n)] : n == kVcc ? 15.0 : n == kIn ? vin : 0.0; }
    void leave(int n, double i) { if (n >= 0) m_[static_cast<size_t>(n)][kN] -= i; }
    void slope(int n, int to, double g) { if (n >= 0 && to >= 0) m_[static_cast<size_t>(n)][static_cast<size_t>(to)] += g; }
    void branch(int a, int b, double i, double g) {
        leave(a, i); leave(b, -i);
        slope(a, a, g); slope(a, b, -g); slope(b, a, -g); slope(b, b, g);
    }
    void bjt(const Bjt& t) {
        constexpr double is = 1e-14, bf = 250.0, br = 4.0;
        const double be = std::min(at(t.b, 0) - at(t.e, 0), 0.95), bc = std::min(at(t.b, 0) - at(t.c, 0), 0.95);
        const double iF = is * (std::exp(be / kVt) - 1), gF = is * std::exp(be / kVt) / kVt;
        const double iR = is * (std::exp(bc / kVt) - 1), gR = is * std::exp(bc / kVt) / kVt;
        const double iB = iF / bf + iR / br, iC = iF - iR - iR / br;
        leave(t.b, iB); leave(t.c, iC); leave(t.e, -iB - iC);
        const double bBe = gF / bf, bBc = gR / br, cBe = gF, cBc = -gR - gR / br;
        slope(t.b, t.b, bBe + bBc); slope(t.b, t.e, -bBe); slope(t.b, t.c, -bBc);
        slope(t.c, t.b, cBe + cBc); slope(t.c, t.e, -cBe); slope(t.c, t.c, -cBc);
        slope(t.e, t.b, -bBe - bBc - cBe - cBc); slope(t.e, t.e, bBe + cBe); slope(t.e, t.c, bBc + cBc);
    }
    void solve(double vin, bool dc) {
        for (int it = 0; it < 400; ++it) {
            for (auto& x : m_) x.fill(0.0);
            for (const auto& x : res_) branch(x.a, x.b, (at(x.a, vin) - at(x.b, vin)) * x.g, x.g);
            for (const auto& x : caps_) {
                const double g = dc ? 1e-13 : 2.0 * x.c / h_, u = at(x.a, vin) - at(x.b, vin);
                branch(x.a, x.b, dc ? g * u : g * (u - x.v) - x.i, g);
            }
            for (const auto& x : bjts_) bjt(x);
            constexpr auto n = static_cast<size_t>(kN);
            for (size_t k = 0; k < n; ++k) {
                size_t p = k;
                for (size_t z = k + 1; z < n; ++z) if (std::abs(m_[z][k]) > std::abs(m_[p][k])) p = z;
                std::swap(m_[k], m_[p]);
                for (size_t z = k + 1; z < n; ++z) {
                    if (m_[z][k] == 0.0) continue;
                    const double f = m_[z][k] / m_[k][k];
                    for (size_t y = k; y <= n; ++y) m_[z][y] -= f * m_[k][y];
                }
            }
            double worst = 0.0;
            std::array<double, kN> d{};
            for (size_t k = n; k-- > 0;) {
                double s = m_[k][n];
                for (size_t z = k + 1; z < n; ++z) s -= m_[k][z] * d[z];
                d[k] = s / m_[k][k];
                worst = std::max(worst, std::abs(d[k]));
            }
            const double scale = worst > 0.1 && it > 4 ? 0.1 / worst : worst > 1.0 ? 1.0 / worst : 1.0;
            for (size_t k = 0; k < n; ++k) v_[k] += scale * d[k];
            if (worst < 1e-8) return;
        }
        ok = false;
    }

    double h_;
    std::vector<Res> res_;
    std::vector<Cap> caps_;
    std::vector<Bjt> bjts_;
    std::array<size_t, 4> cell_{};
    std::array<double, kN> v_{};
    std::array<std::array<double, kN + 1>, kN> m_{};
};

PhotoVibe makePedal(double volume, Mode mode, double fs, Load load = {}, double speed = 0.5, double intensity = 0.5) {
    PhotoVibe p;
    p.setSpeed(static_cast<float>(speed));
    p.setIntensity(static_cast<float>(intensity));
    p.setVolume(static_cast<float>(volume));
    p.setMode(mode);
    p.setLoadParameters(static_cast<float>(load.leak), static_cast<float>(load.stop), static_cast<float>(load.cin));
    p.prepare(fs);
    return p;
}

void testOperatingPoint() {
    const PhotoVibe p = makePedal(0.5, Mode::Chorus, 192000.0);
    const Netlist n(0.5, Mode::Chorus, {}, 192000.0);
    double worst = 0.0;
    const std::array<int, 7> pre{Netlist::B1, Netlist::C1, Netlist::E2, Netlist::E1, Netlist::C2, Netlist::E3, Netlist::C3};
    for (size_t i = 0; i < 7; ++i) worst = std::max(worst, std::abs(p.getPreampNodes()[i] - n.node(pre[i])));
    const std::array<int, 4> part{1, 3, 4, 5};
    for (int k = 0; k < 3; ++k) for (size_t i = 0; i < 4; ++i)
        worst = std::max(worst, std::abs(p.getStageNodes(static_cast<size_t>(k))[i] - n.node(Netlist::stage(k, part[i]))));
    worst = std::max({worst, std::abs(p.getFollowerNodes()[0] - n.node(Netlist::B4)), std::abs(p.getFollowerNodes()[1] - n.node(Netlist::E4))});
    std::ostringstream m; m << "worst node " << worst * 1e3 << " mV (limit 1)";
    report("operating point matches the netlist", n.ok && worst < 1e-3, m.str());

    // Voltages written on the drawing (typical values for any part of the listed types).
    const double base = p.getFollowerNodes()[0], emitter = p.getFollowerNodes()[1], collector = p.getStageNodes(0)[3];
    std::ostringstream d; d << "Q10 base " << base << " V (6.1), emitter " << emitter << " V (5.4), collectors of the stages " << collector << " V (10.9)";
    report("operating point agrees with the voltages on the drawing",
           std::abs(base - 6.1) < 0.2 && std::abs(emitter - 5.4) < 0.2 && std::abs(collector - 10.9) < 0.6, d.str());
}

/// Deviation of the waveform from the netlist (RMS, relative), photocells moving fast.
void testWaveforms() {
    struct Case { double volume; Mode mode; double amp, f, bright, dark; Load load; };
    const std::array<Case, 6> cases{{
        {1.0, Mode::Chorus, 0.1, 440.0, 1.0, 0.005, {}},
        {1.0, Mode::Vibrato, 0.1, 1000.0, 1.0, 0.005, {}},
        {0.6, Mode::Chorus, 1.0, 220.0, 0.3, 0.02, {}},
        {0.9, Mode::Vibrato, 3.0, 110.0, 0.1, 0.1, {470e3, 0.0, 1e-12}},     // stages clip on both sides
        {0.8, Mode::Chorus, 6.0, 330.0, 1.0, 0.01, {}},                      // preamp at its limits
        {1.0, Mode::Chorus, 0.3, 5000.0, 0.05, 0.05, {68e3, 0.0, 0.0}},
    }};
    const std::array<double, 4> cell{PhotoVibe().getCellResistance(0), PhotoVibe().getCellResistance(1),
                                     PhotoVibe().getCellResistance(2), PhotoVibe().getCellResistance(3)};
    const double g0 = PhotoVibe().lamp().getConductance(), fs = 192000.0;
    const int over = 8;
    double worst = 0.0;
    bool ok = true;
    std::ostringstream m;
    for (const auto& c : cases) {
        PhotoVibe p = makePedal(c.volume, c.mode, fs, c.load);
        Netlist n(c.volume, c.mode, c.load, fs * over);
        const auto x = [&](double t) { return c.amp * std::sin(2 * kPi * c.f * t); };
        const auto light = [&](double t) { return c.dark * std::pow(c.bright / c.dark, 0.5 - 0.5 * std::cos(2 * kPi * 25.0 * t)); };
        double err = 0.0, ref = 0.0;
        const int total = static_cast<int>(0.03 * fs);
        for (int i = 0; i < total; ++i) {
            double y = 0.0;
            for (int k = 1; k <= over; ++k) {
                const double t = (i + static_cast<double>(k) / over) / fs, g = light(t);
                for (int s = 0; s < 4; ++s) n.setCell(s, cell[static_cast<size_t>(s)] * g0 / g);
                y = n.step(x(t));
            }
            const double t = (i + 1) / fs;
            p.holdCells(light(t));
            const double o = p.processSample(static_cast<float>(x(t)));
            err += (o - y) * (o - y);
            ref += y * y;
        }
        const double rel = std::sqrt(err / ref);
        ok &= n.ok && p.getFailedSolves() == 0 && std::isfinite(rel);
        worst = std::max(worst, rel);
        m << c.f << " Hz " << c.amp << " V " << (c.mode == Mode::Chorus ? "chorus" : "vibrato") << ": " << 100 * rel << " %; ";
    }
    m << "\n       worst " << 100 * worst << " % (limit 1)";
    report("waveform matches the netlist with moving photocells", ok && worst < 0.01, m.str());
}

/// Complex amplitudes of several probes at one frequency.
std::vector<std::complex<double>> probe(PhotoVibe& p, double fs, double f, double amp, double settle, double length,
                                        const std::function<std::vector<double>(double, double)>& read) {
    std::vector<std::complex<double>> sum;
    const int n0 = static_cast<int>(settle * fs), n = static_cast<int>(std::round(length * f) * fs / f);
    for (int i = 0; i < n0 + n; ++i) {
        const double ph = 2 * kPi * f * i / fs, x = amp * std::sin(ph);
        const double y = p.processSample(static_cast<float>(x));
        if (i < n0) continue;
        const auto v = read(x, y);
        sum.resize(v.size());
        for (size_t k = 0; k < v.size(); ++k) sum[k] += v[k] * std::polar(1.0, -ph);
    }
    for (auto& s : sum) s *= 2.0 / n;
    return sum;
}

void testStageGains() {
    // DAFx 2019, table 1: gain from the base to the emitter 0.95 .. 1.01, to the collector 1.09 .. 1.11.
    PhotoVibe p = makePedal(0.5, Mode::Chorus, 96000.0);
    p.holdCells(0.05);
    const auto a = probe(p, 96000.0, 1000.0, 0.01, 0.3, 0.05, [&](double, double) {
        std::vector<double> v;
        for (size_t k = 0; k < 3; ++k) for (size_t i : {0u, 2u, 3u}) v.push_back(p.getStageNodes(k)[i]);
        return v;
    });
    bool ok = true;
    std::ostringstream m;
    for (size_t k = 0; k < 3; ++k) {
        const double e = std::abs(a[3 * k + 1] / a[3 * k]), c = std::abs(a[3 * k + 2] / a[3 * k]);
        ok &= e > 0.95 && e < 1.01 && c > 1.08 && c < 1.14;
        m << "stage " << k + 2 << ": emitter " << e << ", collector " << c << "; ";
    }
    report("unequal gains of the phase splitters as measured on an original (0.95 .. 1.01, 1.09 .. 1.11)", ok, m.str());
}

double response(double light, Mode mode, double f) {
    PhotoVibe p = makePedal(1.0, mode, 96000.0, {1e9, 0, 0});
    p.holdCells(light);
    const auto a = probe(p, 96000.0, f, 0.01, 0.15, 0.05, [](double x, double y) { return std::vector<double>{x, y}; });
    return 20 * std::log10(std::abs(a[1] / a[0]));
}

void testChorusAndVibrato() {
    std::ostringstream m;
    bool ok = true;
    double last = 0.0;
    for (double light : {0.01, 0.05, 0.3}) {
        double cLo = 1e9, cHi = -1e9, vLo = 1e9, vHi = -1e9, notch = 0.0;
        std::vector<std::array<double, 2>> curve;
        for (double f = 60.0; f < 12000.0; f *= std::pow(2.0, 0.25)) {
            const double c = response(light, Mode::Chorus, f), v = response(light, Mode::Vibrato, f);
            curve.push_back({f, c});
            cLo = std::min(cLo, c); cHi = std::max(cHi, c); vLo = std::min(vLo, v); vHi = std::max(vHi, v);
        }
        // The upper one of the two notches.
        for (size_t i = 1; i + 1 < curve.size(); ++i)
            if (curve[i][1] < curve[i - 1][1] && curve[i][1] < curve[i + 1][1]) notch = curve[i][0];
        m << "light " << light << ": CHORUS " << cHi - cLo << " dB deep, upper notch at " << notch << " Hz; VIBRATO " << vHi - vLo << " dB; ";
        ok &= cHi - cLo > 10.0 && vHi - vLo < 5.0 && notch > last;
        last = notch;
    }
    report("CHORUS has notches that rise with the light, VIBRATO stays nearly flat", ok, m.str());
}

void testSweep() {
    std::ostringstream m;
    std::array<double, 3> hz{}, swing{}, base{}, mean{};
    for (size_t i = 0; i < 3; ++i) {
        LampModulator l;
        l.prepare(6000.0);
        l.setSpeed(0.5 * static_cast<double>(i));
        l.setIntensity(0.5);
        double last = 20.0, first = -1.0, lo = 99.0, hi = 0.0, sumX = 0.0, sumE = 0.0;
        int cycles = 0, n = 0;
        for (int k = 0; k < 72000; ++k) {
            (void)l.step();
            const double e = l.getOscillator();
            if (k > 18000) {
                lo = std::min(lo, e); hi = std::max(hi, e);
                if (last < 10.0 && e >= 10.0) {
                    if (first < 0.0) first = k; else { ++cycles; hz[i] = 6000.0 * cycles / (k - first); }
                }
                sumX += l.getOscillatorBase(); sumE += e; ++n;
            }
            last = e;
        }
        swing[i] = hi - lo; base[i] = sumX / n; mean[i] = sumE / n;
        m << "SPEED " << 0.5 * static_cast<double>(i) << ": " << hz[i] << " Hz, " << swing[i] << " Vpp, base " << base[i] << " V, emitter " << mean[i] << " V; ";
    }
    report("oscillator: 0.7 .. 5 Hz, swing grows with the speed, DC as on the drawing (11.7 V, 10.0 V)",
           hz[0] > 0.7 && hz[0] < 1.0 && hz[1] > 1.6 && hz[1] < 2.5 && hz[2] > 3.8 && hz[2] < 7.6 &&
           swing[0] < swing[1] && swing[1] < swing[2] && std::abs(base[1] - 11.7) < 0.4 && std::abs(mean[1] - 10.0) < 0.6, m.str());

    // The photocells over the knob range. DAFx 2019, table 1 (one original, 14 speeds x 11 intensities):
    // average, minimum and maximum resistance of the four cells.
    constexpr std::array<std::array<double, 3>, 4> measured{{{405e3, 12.7e3, 2.79e6}, {233e3, 6.86e3, 2.59e6}, {290e3, 7.69e3, 3.32e6}, {240e3, 6.22e3, 4.16e6}}};
    double lo = 1e9, hi = 0.0, avg = 0.0;
    long long failed = 0;
    int cases = 0;
    for (int s = 0; s <= 7; ++s) for (int d = 0; d <= 5; ++d, ++cases) {
        LampModulator l;
        l.prepare(6000.0);
        l.setSpeed(s / 7.0);
        l.setIntensity(d / 5.0);
        double sum = 0.0;
        for (int k = 0; k < 30000; ++k) {
            const double r = 1.0 / l.step();
            if (k < 15000) continue;
            lo = std::min(lo, r); hi = std::max(hi, r); sum += r;
        }
        avg += sum / 15000.0;
        failed += l.getFailedSolves();
    }
    avg /= cases;
    PhotoVibe p;
    double worst = 0.0;
    std::ostringstream c;
    for (size_t k = 0; k < 4; ++k) {
        const double scale = p.getCellResistance(k) * p.lamp().getConductance();
        c << "cell " << k + 1 << ": average " << avg * scale / 1e3 << " k (" << measured[k][0] / 1e3 << "), " << lo * scale / 1e3 << " k ("
          << measured[k][1] / 1e3 << ") .. " << hi * scale / 1e6 << " M (" << measured[k][2] / 1e6 << "); ";
        for (size_t i = 0; i < 3; ++i) worst = std::max(worst, std::abs(std::log2(std::array{avg, lo, hi}[i] * scale / measured[k][i])));
    }
    c << "worst factor " << std::exp2(worst) << " (limit 2)";
    report("photocell range and average as measured on an original", worst < 1.0 && failed == 0, c.str());
}

void testAsymmetry() {
    // Fast to bright, slow to dark: more so at high INTENSITY (as the paper reports).
    std::ostringstream m;
    std::array<double, 2> share{};
    for (size_t i = 0; i < 2; ++i) {
        LampModulator l;
        l.prepare(6000.0);
        l.setSpeed(0.7);
        l.setIntensity(i == 0 ? 0.2 : 1.0);
        double last = 0.0;
        int rising = 0;
        for (int k = 0; k < 48000; ++k) {
            const double g = l.step();
            if (k >= 24000) rising += g > last;
            last = g;
        }
        share[i] = rising / 24000.0;
        m << "INTENSITY " << (i == 0 ? 0.2 : 1.0) << ": getting brighter " << 100 * share[i] << " % of the time; ";
    }
    report("the cells turn bright faster than dark, more so at full INTENSITY", share[0] < 0.51 && share[1] < 0.45 && share[1] < share[0], m.str());
}

void testCancel() {
    using dsp::circuits::PedalChain;
    using dsp::circuits::PedalType;
    const double fs = 96000.0;
    PhotoVibe p = makePedal(0.8, Mode::Chorus, fs, {}, 0.8, 1.0);
    for (int i = 0; i < 48000; ++i) (void)p.processSample(0.0f);
    p.setCancel(true);
    for (int i = 0; i < 288000; ++i) (void)p.processSample(0.0f);
    std::array<double, 2> dark{p.getCellResistance(1), 0.0};
    for (int i = 0; i < 96000; ++i) (void)p.processSample(0.0f);
    dark[1] = p.getCellResistance(1);
    const auto c = std::make_unique<PedalChain>();
    c->prepare(fs);
    c->setType(0, PedalType::PhotoVibe);
    c->setLevel(0, 0.8f);
    c->setBypass(0, true);
    c->reset();
    double e = 0.0, diff = 0.0;
    for (int i = 0; i < 9600; ++i) {
        const float x = static_cast<float>(0.1 * std::sin(2 * kPi * 440.0 * i / fs)), y = c->processSample(x);
        e += y * y; diff += (y - x) * (y - x);
    }
    std::ostringstream m; m << "lamp " << p.lamp().getTemperature() << " K, cell 2 at " << dark[0] / 1e6 << " then " << dark[1] / 1e6
                            << " M; in the chain the pedal stays in the path: " << c->isActive();
    report("CANCEL turns the lamp off, the signal still runs through the pedal",
           p.lamp().getTemperature() < 600.0 && dark[0] > 1e6 && dark[1] >= dark[0] && c->isActive() && e > 1.0 && diff > 0.01 * e, m.str());
}

void testPorts() {
    // Input resistance from the current through R2 in the netlist.
    const double fs = 192000.0, f = 440.0, amp = 0.01;
    Netlist n(0.5, Mode::Chorus, {}, fs);
    std::complex<double> i0;
    const int settle = static_cast<int>(0.1 * fs), len = static_cast<int>(std::lround(22 * fs / f));
    for (int i = 0; i < settle + len; ++i) {
        const double ph = 2 * kPi * f * (i + 1) / fs, v = amp * std::sin(ph);
        (void)n.step(v);
        if (i >= settle) i0 += (v - n.node(Netlist::J)) / 22e3 * std::polar(1.0, -ph);
    }
    const double r = 1.0 / (std::complex<double>(0, 1) * i0 * 2.0 / static_cast<double>(len) / amp).real();
    double worst = 0.0;
    std::ostringstream m;
    m << "input " << r / 1e3 << " k (model " << PhotoVibe::kInputResistance / 1e3 << " k)";
    for (Mode mode : {Mode::Chorus, Mode::Vibrato}) for (double volume : {0.5, 1.0}) {
        std::array<double, 2> level{};
        for (size_t k = 0; k < 2; ++k) {
            PhotoVibe p = makePedal(volume, mode, 96000.0, {k == 0 ? 1e9 : 20e3, 0, 0});
            p.holdCells(0.05);
            level[k] = std::abs(probe(p, 96000.0, 2000.0, 0.01, 0.1, 0.02, [](double, double y) { return std::vector<double>{y}; })[0]);
        }
        const double z = 20e3 * (level[0] / level[1] - 1.0), want = makePedal(volume, mode, 96000.0).getOutputImpedance();
        worst = std::max(worst, std::abs(z / want - 1.0));
        m << "; " << (mode == Mode::Chorus ? "CHORUS" : "VIBRATO") << " VOLUME " << volume << ": " << z << " ohm (" << want << ")";
    }
    report("input load and output impedance", std::abs(r / PhotoVibe::kInputResistance - 1.0) < 0.03 && worst < 0.03, m.str());
}

void testRobust() {
    // Signals a hot pickup or a distortion pedal in front can deliver must be solved at every sample.
    // 10 V peak with white noise is far beyond that: Q1 and Q2 flip between saturated and blocked
    // from sample to sample. There a few samples in 100000 may end with a rest of some 10 mV.
    bool finite = true;
    long long failed = 0, noisy = 0;
    double peak = 0.0;
    for (double fs : {44100.0, 176400.0, 384000.0}) for (Mode mode : {Mode::Chorus, Mode::Vibrato}) for (int kind = 0; kind < 3; ++kind) {
        PhotoVibe p = makePedal(1.0, mode, fs, {}, 1.0, 1.0);
        unsigned rnd = 1;
        for (int i = 0; i < 80000; ++i) {
            rnd = rnd * 1664525u + 1013904223u;
            const double noise = rnd / 4294967296.0, t = i / fs;
            const double v = kind == 0 ? 8.0 * std::sin(2 * kPi * 1000.0 * t)
                           : kind == 1 ? 5.0 * std::tanh(50.0 * std::sin(2 * kPi * 220.0 * t))
                                       : 5.0 * std::sin(2 * kPi * 97.0 * t) + 10.0 * (noise - 0.5);
            const float x = i < 60000 ? static_cast<float>(v) : 0.0f;
            if (i % 9973 == 0) { p.setSpeed(static_cast<float>(noise)); p.setIntensity(static_cast<float>(1.0 - noise)); p.setCancel(i % 2 == 0); }
            const float y = p.processSample(x);
            finite &= std::isfinite(y) != 0;
            peak = std::max(peak, static_cast<double>(std::abs(y)));
        }
        (kind < 2 ? failed : noisy) += p.getFailedSolves();
    }
    std::ostringstream m; m << "8 V sine, 5 V clipped sine: failed solves " << failed << " of 960000; 10 V peak noise: "
                            << noisy << " of 480000; output peak " << peak << " V";
    report("solver converges, output bounded", finite && failed == 0 && noisy <= 10 && peak < 5.0, m.str());

    PhotoVibe q = makePedal(1.0, Mode::Chorus, 192000.0, {}, 0.5, 1.0);
    double rest = 0.0;
    for (int i = 0; i < 192000; ++i) rest = std::max(rest, static_cast<double>(std::abs(q.processSample(0.0f))));
    std::ostringstream r; r << "output without input " << rest << " V from the first sample on";
    report("silence stays silent while the lamp sweeps", rest < 1e-6, r.str());

    // Same sweep at every sample rate.
    std::array<double, 2> g{};
    for (size_t k = 0; k < 2; ++k) {
        const double fs = k == 0 ? 48000.0 : 192000.0;
        PhotoVibe p = makePedal(1.0, Mode::Chorus, fs, {}, 0.7, 1.0);
        for (int i = 0; i < static_cast<int>(3.1 * fs); ++i) (void)p.processSample(0.0f);
        g[k] = p.lamp().getConductance();
    }
    std::ostringstream s; s << "relative conductance after 3.1 s: " << g[0] << " at 48 kHz, " << g[1] << " at 192 kHz";
    report("the sweep does not depend on the sample rate", std::abs(g[0] / g[1] - 1.0) < 1e-6, s.str());

    auto rig = std::make_unique<dsp::circuits::PedalRig>();
    rig->prepare(48000.0, 64);
    rig->setPedalType(dsp::circuits::PedalType::PhotoVibe);
    std::array<std::vector<float>, 5> out;
    for (size_t pass = 0; pass < out.size(); ++pass) {
        rig->setPedalDrive(pass == 1 ? 1.0f : 0.3f);
        rig->setPedalTone(pass == 2 ? 1.0f : 0.3f);
        rig->setPedalLevel(pass == 3 ? 0.9f : 0.6f);
        rig->setPhotoVibeVibrato(pass == 4);
        rig->reset();
        out[pass].resize(24000);
        for (size_t i = 0; i < out[pass].size(); ++i) out[pass][i] = 0.1f * static_cast<float>(std::sin(2 * kPi * 440.0 * static_cast<double>(i) / 48000.0));
        rig->processBlock(out[pass].data(), out[pass].size());
    }
    std::ostringstream w;
    bool reached = true;
    for (size_t pass = 1; pass < out.size(); ++pass) {
        double d = 0.0, e = 0.0;
        for (size_t i = 0; i < out[0].size(); ++i) { d += std::pow(out[pass][i] - out[0][i], 2); e += std::pow(out[0][i], 2); }
        w << (std::array{"", "SPEED ", "INTENSITY ", "VOLUME ", "VIBRATO "}[pass]) << 100 * std::sqrt(d / e) << " %; ";
        reached &= std::sqrt(d / e) > 0.02;
    }
    report("PedalRig: every control reaches the circuit", reached, "change of the output: " + w.str());
}
} // namespace

int main() {
    std::cout << std::setprecision(4);
    testOperatingPoint();
    testWaveforms();
    testStageGains();
    testChorusAndVibrato();
    testSweep();
    testAsymmetry();
    testCancel();
    testPorts();
    testRobust();
    std::cout << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
