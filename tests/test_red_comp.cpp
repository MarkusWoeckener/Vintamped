// Red Comp (#155): OTA compressor after the drawings of ElectroSmash and General Guitar Gadgets.
//
// The reference is an own circuit simulator in this file: the whole netlist with all five
// transistors, three nonlinear OTA equations and both diodes in one Newton iteration, no
// partitioning, no delayed control current, 1.5 MHz. It shares no code with the pedal.
#include "dsp/circuits/pedals/RedComp.h"
#include "dsp/circuits/PedalRig.h"

#include <algorithm>
#include <array>
#include <cmath>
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
using dsp::circuits::pedals::RedComp;
constexpr double kPi = std::numbers::pi;
constexpr double kVt = 0.02585;

struct Load { double leak = 1.0e6, stop = 34.0e3, cin = 200.0e-12; };

// ---------------------------------------------------------------------------------------
// Reference simulator: node voltages, trapezoidal capacitors, damped Newton.
// ---------------------------------------------------------------------------------------
class Netlist {
public:
    enum { A, B1, E1, P2, M, P3, X, O, C, E, B3, B4, V8, E5, P5, VR, G, H, J, GR, N };

    Netlist(double sensitivity, double output, Load load, double fs) : h_(1.0 / fs) {
        const double a = dsp::circuits::pedals::taper::audio(output);
        r(kIn, A, 1e-3);                          // measures the input current
        r(A2, B1, 10e3);                          // R1 behind C1
        r(B1, VR, 1e6); r(E1, kGnd, 10e3);
        r(P2, kGnd, 1e6); r(P2, M, 1e3); r(M, P3, 1e3); r(kVcc, M, 470e3); r(P3, kGnd, 1e6); r(P3, X, 15e3);
        r(O, VR, 150e3); r(kVcc, C, 10e3); r(E, kGnd, 10e3); r(B3, kGnd, 1e6); r(B4, kGnd, 1e6);
        r(kVcc, V8, 150e3); r(E5, P5, 27e3 + (1.0 - sensitivity) * 500e3);
        r(kVcc, VR, 56e3); r(VR, kGnd, 22e3);
        r(G, H, 10e3); r(H, J, std::max((1.0 - a) * 50e3, 1e-2)); r(J, kGnd, a * 50e3);
        r(J, kGnd, load.leak); r(J, GR, std::max(load.stop, 1e-2));
        c(A, A2, 10e-9); c(E1, P2, 1e-6); c(P3, X, 10e-9); c(X, kGnd, 1e-6); c(O, VR, 1e-9);
        c(C, B3, 10e-9); c(E, B4, 10e-9); c(V8, kGnd, 10e-6); c(VR, kGnd, 10e-6); c(E, G, 50e-9); c(GR, kGnd, load.cin);
        v_ = {0, 1.5, 0.9, 4.1, 4.1, 4.1, 4.1, 2.3, 7.4, 1.6, 0, 0, 8.6, 8.0, 0.68, 2.5, 0, 0, 0, 0, 1.5};
        solve(0.0, true);
        for (auto& k : caps_) { k.v = at(k.a, 0.0) - at(k.b, 0.0); k.i = 0.0; }
    }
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
    [[nodiscard]] double control() const { return pin5(v_[P5]); }
    bool ok = true;

private:
    static constexpr int A2 = N, kN = N + 1, kGnd = -1, kVcc = -2, kIn = -3;
    struct Res { int a, b; double g; };
    struct Cap { int a, b; double c, v = 0, i = 0; };
    using Row = std::array<double, kN + 1>;
    void r(int a, int b, double ohm) { res_.push_back({a, b, 1.0 / ohm}); }
    void c(int a, int b, double f) { caps_.push_back({a, b, f}); }
    [[nodiscard]] double at(int n, double vin) const { return n >= 0 ? v_[static_cast<size_t>(n)] : n == kVcc ? 9.0 : n == kIn ? vin : 0.0; }
    static double pin5(double v) { return 500e-6 * std::exp((std::min(v, 0.9) - 0.71) / kVt); }

    /// Adds a current leaving node n and its derivatives (Jacobian row, right-hand side -f).
    void leave(int n, double i) { if (n >= 0) m_[static_cast<size_t>(n)][kN] -= i; }
    void slope(int n, int to, double g) { if (n >= 0 && to >= 0) m_[static_cast<size_t>(n)][static_cast<size_t>(to)] += g; }
    void branch(int a, int b, double i, double g) {
        leave(a, i); leave(b, -i);
        slope(a, a, g); slope(a, b, -g); slope(b, a, -g); slope(b, b, g);
    }
    void bjt(int cc, int bb, int ee) {
        constexpr double is = 6.734e-15;
        const auto x = [](double u, double n) { return std::exp(std::min(u, 0.95) / (n * kVt)); };
        const double be = at(bb, 0) - at(ee, 0), bc = at(bb, 0) - at(cc, 0);
        const double iF = is * (x(be, 1) - 1), gF = is * x(be, 1) / kVt, iR = is * (x(bc, 1) - 1), gR = is * x(bc, 1) / kVt;
        const double iB = iF / 416.4 + is * (x(be, 1.259) - 1) + iR / 0.7371;
        const double gBe = gF / 416.4 + is * x(be, 1.259) / (1.259 * kVt), gBc = gR / 0.7371;
        const double iC = iF - iR - iR / 0.7371, gCc = gR + gR / 0.7371;
        leave(bb, iB); leave(cc, iC); leave(ee, -iB - iC);
        slope(bb, bb, gBe + gBc); slope(bb, ee, -gBe); slope(bb, cc, -gBc);
        slope(cc, bb, gF - gCc); slope(cc, ee, -gF); slope(cc, cc, gCc);
        slope(ee, bb, -gBe - gBc - gF + gCc); slope(ee, ee, gBe + gF); slope(ee, cc, gBc - gCc);
    }
    void diode(int a, int b) {
        const double u = std::min(at(a, 0) - at(b, 0), 1.0), e = 2.52e-9 * std::exp(u / (1.752 * kVt));
        branch(a, b, e - 2.52e-9, e / (1.752 * kVt));
    }
    void ota() {
        const double i = pin5(v_[P5]), di = i / kVt;
        const double t = std::tanh((v_[P3] - v_[P2]) / (2 * kVt)), dt = (1 - t * t) / (2 * kVt);
        leave(P5, i); slope(P5, P5, di);
        for (int s : {-1, 1}) {                  // base currents, current gain 125
            const int n = s > 0 ? P3 : P2;
            leave(n, i / 250 * (1 + s * t));
            slope(n, P5, di / 250 * (1 + s * t)); slope(n, P3, s * i / 250 * dt); slope(n, P2, -s * i / 250 * dt);
        }
        const double d = std::log10(std::max(i, 5e-10) / 5e-6);
        const double hi = std::exp(std::min((v_[O] - (9 - 1.2 - 0.15 * d)) / kVt, 30.0));
        const double lo = std::exp(std::min((0.5 + 0.05 * d - v_[O]) / kVt, 30.0));
        leave(O, -i * t + i * hi - i * lo);
        slope(O, P5, di * (-t + hi - lo)); slope(O, P3, -i * dt); slope(O, P2, i * dt); slope(O, O, i * (hi + lo) / kVt);
    }
    void solve(double vin, bool dc) {
        for (int it = 0; it < 400; ++it) {
            for (auto& q : m_) q.fill(0.0);
            for (const auto& q : res_) branch(q.a, q.b, (at(q.a, vin) - at(q.b, vin)) * q.g, q.g);
            for (const auto& q : caps_) {
                const double g = dc ? 1e-13 : 2.0 * q.c / h_, u = at(q.a, vin) - at(q.b, vin);
                branch(q.a, q.b, dc ? g * u : g * (u - q.v) - q.i, g);
            }
            bjt(kVcc, B1, E1); bjt(C, O, E); bjt(V8, B3, kGnd); bjt(V8, B4, kGnd); bjt(kVcc, V8, E5);
            diode(kGnd, B3); diode(kGnd, B4);
            ota();
            // Gauss with partial pivoting.
            for (size_t k = 0; k < kN; ++k) {
                size_t p = k;
                for (size_t q = k + 1; q < kN; ++q) if (std::abs(m_[q][k]) > std::abs(m_[p][k])) p = q;
                std::swap(m_[k], m_[p]);
                for (size_t q = k + 1; q < kN; ++q) {
                    if (m_[q][k] == 0.0) continue;
                    const double f = m_[q][k] / m_[k][k];
                    for (size_t z = k; z <= kN; ++z) m_[q][z] -= f * m_[k][z];
                }
            }
            double worst = 0.0;
            std::array<double, kN> d{};
            for (size_t k = kN; k-- > 0;) {
                double s = m_[k][kN];
                for (size_t z = k + 1; z < kN; ++z) s -= m_[k][z] * d[z];
                d[k] = s / m_[k][k];
                worst = std::max(worst, std::abs(d[k]));
            }
            const double scale = worst > 0.1 && it > 4 ? 0.1 / worst : worst > 1.0 ? 1.0 / worst : 1.0;
            for (size_t k = 0; k < kN; ++k) v_[k] += scale * d[k];
            if (worst < 1e-9) return;
        }
        ok = false;
    }

    double h_;
    std::vector<Res> res_;
    std::vector<Cap> caps_;
    std::array<double, kN> v_{};
    std::array<Row, kN> m_{};
};

RedComp makePedal(double sensitivity, double output, double fs, Load load = {}) {
    RedComp p;
    p.setSensitivity(static_cast<float>(sensitivity));
    p.setOutput(static_cast<float>(output));
    p.setLoadParameters(static_cast<float>(load.leak), static_cast<float>(load.stop), static_cast<float>(load.cin));
    p.prepare(fs);
    return p;
}

void testOperatingPoint() {
    double worst = 0.0, worstI = 0.0;
    bool ok = true;
    std::ostringstream m;
    for (double s : {0.0, 0.5, 1.0}) {
        const RedComp p = makePedal(s, 0.5, 192000.0);
        const Netlist n(s, 0.5, {}, 192000.0);
        ok &= n.ok;
        const std::array<int, 6> out{Netlist::O, Netlist::C, Netlist::E, Netlist::B3, Netlist::B4, Netlist::V8};
        const std::array<int, 6> in{Netlist::B1, Netlist::E1, Netlist::P2, Netlist::M, Netlist::P3, Netlist::X};
        for (size_t i = 0; i < 6; ++i) {
            worst = std::max(worst, std::abs(p.getNodes()[i] - n.node(out[i])));
            worst = std::max(worst, std::abs(p.getInputNodes()[i] - n.node(in[i])));
        }
        worstI = std::max(worstI, std::abs(p.getControlCurrent() / n.control() - 1.0));
        m << "SENSITIVITY " << s << ": I_ABC " << p.getControlCurrent() * 1e6 << " uA (" << n.control() * 1e6 << "), C8 "
          << p.getDetectorVoltage() << " V; ";
    }
    m << "worst node " << worst * 1e3 << " mV (limit 5), I_ABC " << 100 * worstI << " % (limit 0.5)";
    report("operating point matches the netlist", ok && worst < 5e-3 && worstI < 5e-3, m.str());
}

/// Worst deviation of the waveform from the netlist (RMS, relative) for a level step.
void testWaveforms() {
    struct Case { double sens, out, quiet, loud, f; Load load; };
    const std::array<Case, 6> cases{{
        {1.0, 0.5, 0.002, 0.3, 400.0, {}},           // attack from full gain: clipped first cycles
        {0.5, 0.9, 0.010, 0.1, 110.0, {}},
        {0.0, 0.7, 0.050, 1.0, 1000.0, {}},          // hot input, least sensitivity
        {1.0, 1.0, 0.020, 0.05, 82.0, {470e3, 0.0, 1e-12}},
        {0.7, 0.3, 0.010, 0.2, 3000.0, {}},
        {1.0, 0.8, 0.001, 3.0, 220.0, {}},           // input stage at its limits
    }};
    const double fs = 192000.0;
    const int over = 8;
    double worst = 0.0, worstC8 = 0.0;
    bool ok = true;
    std::ostringstream m;
    for (const auto& c : cases) {
        RedComp p = makePedal(c.sens, c.out, fs, c.load);
        Netlist n(c.sens, c.out, c.load, fs * over);
        const auto x = [&](double t) { return (t < 0.01 ? c.quiet : c.loud) * std::sin(2 * kPi * c.f * t); };
        double err = 0.0, ref = 0.0, dc8 = 0.0;
        const int total = static_cast<int>(0.045 * fs);
        for (int i = 0; i < total; ++i) {
            double y = 0.0;
            for (int k = 1; k <= over; ++k) y = n.step(x((i + static_cast<double>(k) / over) / fs));
            const double o = p.processSample(static_cast<float>(x((i + 1) / fs)));
            err += (o - y) * (o - y);
            ref += y * y;
            dc8 = std::max(dc8, std::abs(p.getDetectorVoltage() - n.node(Netlist::V8)));
        }
        const double rel = std::sqrt(err / ref);
        ok &= n.ok && p.getFailedSolves() == 0 && std::isfinite(rel);
        worst = std::max(worst, rel);
        worstC8 = std::max(worstC8, dc8);
        m << c.f << " Hz " << c.quiet << " -> " << c.loud << " V: " << 100 * rel << " %, C8 " << dc8 * 1e3 << " mV\n       ";
    }
    m << "worst " << 100 * worst << " % (limit 1)";
    report("waveform and C8 match the netlist through attacks", ok && worst < 0.01 && worstC8 < 0.05, m.str());
}

double settledRms(RedComp& p, double fs, double f, double amp, double settle) {
    double s = 0.0;
    const int n0 = static_cast<int>(settle * fs), n = static_cast<int>(std::round(0.1 * f) * fs / f);
    for (int i = 0; i < n0 + n; ++i) {
        const double y = p.processSample(static_cast<float>(amp * std::sin(2 * kPi * f * i / fs)));
        if (i >= n0) s += y * y;
    }
    return std::sqrt(s / n);
}

void testCompression() {
    const double fs = 96000.0;
    std::ostringstream m;
    std::array<double, 5> db{};
    const std::array<double, 5> in{0.0005, 0.005, 0.02, 0.08, 0.32};
    for (size_t i = 0; i < in.size(); ++i) {
        RedComp p = makePedal(1.0, 1.0, fs);
        db[i] = 20 * std::log10(settledRms(p, fs, 440.0, in[i], 1.0));
        m << 20 * std::log10(in[i] / std::sqrt(2.0)) << " dBV in: " << db[i] << " dBV out; ";
    }
    const double linear = (db[1] - db[0]) / 20.0, squeezed = (db[4] - db[2]) / (2 * 12.04);
    m << "\n       slope " << linear << " below, " << squeezed << " dB/dB above the threshold";
    report("full SENSITIVITY: linear when quiet, output nearly constant when loud", linear > 0.8 && squeezed < 0.25 && squeezed > -0.1, m.str());

    // SENSITIVITY sets the gain of quiet notes: I_ABC follows 27k .. 527k.
    RedComp a = makePedal(1.0, 1.0, fs), b = makePedal(0.0, 1.0, fs);
    const double range = 20 * std::log10(settledRms(a, fs, 440.0, 0.0002, 0.2) / settledRms(b, fs, 440.0, 0.0002, 0.2));
    const double want = 20 * std::log10(a.getControlCurrent() / b.getControlCurrent());
    std::ostringstream r; r << range << " dB between the ends of the knob, I_ABC ratio " << want << " dB";
    report("SENSITIVITY range follows the control current", std::abs(range - want) < 0.7 && range > 20.0, r.str());
}

void testTiming() {
    const double fs = 96000.0;
    RedComp p = makePedal(1.0, 1.0, fs);
    const double rest = p.getDetectorVoltage();
    double t = 0.0;
    const auto run = [&](double amp, double dur) {
        for (int i = 0; i < static_cast<int>(dur * fs); ++i, t += 1 / fs) (void)p.processSample(static_cast<float>(amp * std::sin(2 * kPi * 440.0 * t)));
    };
    run(0.2, 1.5);
    const double held = p.getDetectorVoltage();
    // Attack: time until C8 has made 90 % of its way.
    RedComp q = makePedal(1.0, 1.0, fs);
    double attack = 0.0;
    while (q.getDetectorVoltage() > rest - 0.9 * (rest - held) && attack < 1.0) {
        (void)q.processSample(static_cast<float>(0.2 * std::sin(2 * kPi * 440.0 * attack)));
        attack += 1 / fs;
    }
    // Release: C8 through R13 towards the rest voltage; tau = 150k x 10u, slightly less by the base of Q5.
    double release = 0.0;
    while (p.getDetectorVoltage() < rest - (rest - held) / std::exp(1.0) && release < 5.0) { (void)p.processSample(0.0f); release += 1 / fs; }
    std::ostringstream m;
    m << "C8 " << rest << " V -> " << held << " V, attack " << attack * 1e3 << " ms (C8 90 %), release time constant " << release << " s (R13 C8 = 1.5 s)";
    report("attack in milliseconds, release with R13 C8", attack < 0.05 && attack > 5e-4 && std::abs(release - 1.5) < 0.1, m.str());
}

void testPorts() {
    // Input resistance at 440 Hz: loss in a 100k series resistor, solved with the netlist's own nodes.
    const double fs = 192000.0, f = 440.0, amp = 0.01;
    Netlist n(0.5, 0.5, {}, fs);
    double re = 0.0, im = 0.0;
    const int settle = static_cast<int>(0.4 * fs), len = static_cast<int>(std::lround(44 * fs / f));
    for (int i = 0; i < settle + len; ++i) {
        const double ph = 2 * kPi * f * (i + 1) / fs, v = amp * std::sin(ph);
        (void)n.step(v);
        const double current = (v - n.node(Netlist::A)) / 1e-3;
        if (i >= settle) { re += current * std::sin(ph); im += current * std::cos(ph); }
    }
    re *= 2.0 / len / amp; im *= 2.0 / len / amp;
    const double y2 = re * re + im * im, r = re / y2;
    // Output: open-circuit voltage and the voltage into 20k give the impedance at the jack.
    double worst = 0.0;
    std::ostringstream m;
    m << "input " << r / 1e3 << " k (model " << RedComp::kInputResistance / 1e3 << " k)";
    for (double out : {0.5, 0.9, 1.0}) {
        RedComp a = makePedal(0.5, out, 96000.0, {1e9, 0, 0}), b = makePedal(0.5, out, 96000.0, {20e3, 0, 0});
        const double open = settledRms(a, 96000.0, 2000.0, 0.001, 0.2), loaded = settledRms(b, 96000.0, 2000.0, 0.001, 0.2);
        const double z = 20e3 * (open / loaded - 1.0), want = a.getOutputImpedance();
        worst = std::max(worst, std::abs(z / want - 1.0));
        m << "; OUTPUT " << out << ": " << z << " ohm (" << want << ")";
    }
    report("input load and output impedance", std::abs(r / RedComp::kInputResistance - 1.0) < 0.05 && worst < 0.03, m.str());
}

void testRobust() {
    bool finite = true;
    long long failed = 0;
    int iter = 0;
    double peak = 0.0;
    for (double fs : {44100.0, 176400.0, 384000.0})
        for (double s : {0.0, 0.5, 1.0}) {
            RedComp p = makePedal(s, 1.0, fs);
            unsigned rnd = 1;
            for (int i = 0; i < 80000; ++i) {
                rnd = rnd * 1664525u + 1013904223u;
                const double t = i / fs;
                const float x = i < 50000 ? static_cast<float>(4.0 * std::sin(2 * kPi * 97.0 * t) + 8.0 * (rnd / 4294967296.0 - 0.5)) : 0.0f;
                if (i % 9973 == 0) p.setSensitivity(static_cast<float>(rnd % 100) / 99.0f);
                const float y = p.processSample(x);
                finite &= std::isfinite(y) != 0;
                peak = std::max(peak, static_cast<double>(std::abs(y)));
            }
            failed += p.getFailedSolves();
            iter = std::max(iter, p.getWorstIterations());
        }
    std::ostringstream m; m << "8 V peak noise: failed solves " << failed << ", worst iterations " << iter << ", output peak " << peak << " V";
    report("solver converges at every sample, output bounded", finite && failed == 0 && peak < 9.0, m.str());

    RedComp q = makePedal(1.0, 1.0, 192000.0);
    double rest = 0.0;
    for (int i = 0; i < 192000; ++i) rest = std::max(rest, static_cast<double>(std::abs(q.processSample(0.0f))));
    std::ostringstream r; r << "output without input " << rest << " V from the first sample on";
    report("silence stays silent", rest < 1e-5, r.str());

    auto rig = std::make_unique<dsp::circuits::PedalRig>();
    rig->prepare(48000.0, 64);
    rig->setPedalType(dsp::circuits::PedalType::RedComp);
    std::vector<float> x(4800);
    std::array<double, 4> e{};
    for (size_t pass = 0; pass < 4; ++pass) {
        rig->setPedalDrive(pass & 1 ? 1.0f : 0.0f);
        rig->setPedalLevel(pass & 2 ? 0.8f : 0.4f);
        rig->reset();
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.01f * static_cast<float>(std::sin(2 * kPi * 440.0 * static_cast<double>(i) / 48000.0));
        rig->processBlock(x.data(), x.size());
        for (float v : x) e[pass] += v * v;
    }
    std::ostringstream w; w << "energy " << e[0] << " / " << e[1] << " (SENSITIVITY), " << e[2] << " / " << e[3] << " (OUTPUT up)";
    report("PedalRig: both knobs reach the circuit", e[1] > 4 * e[0] && e[2] > 2 * e[0] && e[3] > 2 * e[1], w.str());
}
} // namespace

int main() {
    std::cout << std::setprecision(5);
    testOperatingPoint();
    testWaveforms();
    testCompression();
    testTiming();
    testPorts();
    testRobust();
    std::cout << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
