// Sustain Fuzz (#110): four-transistor fuzz, '77 and '73 factory versions.
//
// The reference is an independent netlist of the drawings (ElectroSmash "Big Muff Pi Version3
// Schematic", Kit Rae "Version 2 Big Muff - Ram's Head 73#18") solved here by plain nodal
// analysis on all node voltages: DC by Newton, small signal by a complex nodal analysis with
// hybrid-pi transistors, and the large-signal transient by a full-node trapezoidal Newton.
#include "dsp/circuits/pedals/SustainFuzz.h"
#include "dsp/circuits/RigManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstring>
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
using dsp::circuits::pedals::SustainFuzz;
using cd = std::complex<double>;
constexpr double kPi = std::numbers::pi;

// ---------------------------------------------------------------------------------------
// Independent netlist (node names as on the drawings' stages; ground = -1, 9 V = -2).
// ---------------------------------------------------------------------------------------
enum N : int {
    IN_R2, B4, C4, E4, SUS_TOP, SUS_W, SUS_BOT, C5R19, B3, C3, E3, D34, C13R12, B2, C2, E2, D12,
    TONE_HP, TONE_LP, TONE_W, B1, C1, E1, VOL_TOP, JACK, GRID, NN
};
constexpr int GND = -1, VCC = -2;

struct Parts {
    double R2, C1, R14, R9, C10, R13, R22, C4, R23, C5, R19, R20, R17, C12, C6, R18, R21,
        C13, R12, R16, R15, C11, C7, R11, R10, C9, R5, R8, C8, C3, R7, R3, R6, R4, C2, beta;
};
// Values read off the two drawings (see the header comment of SustainFuzz.h).
constexpr Parts k77{39e3, 1e-6, 47e3, 470e3, 470e-12, 10e3, 100, 1e-6, 1e3, 100e-9, 10e3, 100e3, 470e3,
                    470e-12, 1e-6, 10e3, 150, 100e-9, 10e3, 100e3, 470e3, 470e-12, 1e-6, 10e3, 150, 4e-9,
                    22e3, 39e3, 10e-9, 100e-9, 430e3, 100e3, 15e3, 3.3e3, 100e-9, 300};
constexpr Parts k73{33e3, 0.1e-6, 100e3, 470e3, 470e-12, 12e3, 100, 0.1e-6, 820, 150e-9, 7.5e3, 100e3, 470e3,
                    470e-12, 0.1e-6, 12e3, 100, 100e-9, 7.5e3, 100e3, 470e3, 470e-12, 0.1e-6, 12e3, 100, 4e-9,
                    33e3, 33e3, 10e-9, 100e-9, 390e3, 100e3, 12e3, 3.3e3, 100e-9, 200};

struct Res { int a, b; double r; };
struct Cap { int a, b; double c; };
struct Bjt { int b, c, e; };
struct Pair { int a, k; };

struct Netlist {
    std::vector<Res> r;
    std::vector<Cap> c;
    std::array<Bjt, 4> q{{{B4, C4, E4}, {B3, C3, E3}, {B2, C2, E2}, {B1, C1, E1}}};
    std::array<Pair, 2> d{{{D34, C3}, {D12, C2}}};
    double r2 = 0, beta = 300;
};

Netlist makeNet(const Parts& p, double sustain, double tone, double volume, double rLeak, double rStop, double cIn) {
    Netlist n;
    const double pot = 100e3;
    auto R = [&](int a, int b, double v) { n.r.push_back({a, b, std::max(v, 1.0)}); };
    auto C = [&](int a, int b, double v) { n.c.push_back({a, b, v}); };
    n.r2 = p.R2;
    n.beta = p.beta;
    C(IN_R2, B4, p.C1); R(B4, GND, p.R14); R(C4, B4, p.R9); C(C4, B4, p.C10); R(C4, VCC, p.R13); R(E4, GND, p.R22);
    C(C4, SUS_TOP, p.C4); R(SUS_TOP, SUS_W, (1 - sustain) * pot); R(SUS_W, SUS_BOT, sustain * pot); R(SUS_BOT, GND, p.R23);
    C(SUS_W, C5R19, p.C5); R(C5R19, B3, p.R19);
    R(B3, GND, p.R20); R(C3, B3, p.R17); C(C3, B3, p.C12); C(B3, D34, p.C6); R(C3, VCC, p.R18); R(E3, GND, p.R21);
    C(C3, C13R12, p.C13); R(C13R12, B2, p.R12);
    R(B2, GND, p.R16); R(C2, B2, p.R15); C(C2, B2, p.C11); C(B2, D12, p.C7); R(C2, VCC, p.R11); R(E2, GND, p.R10);
    C(C2, TONE_HP, p.C9); R(TONE_HP, GND, p.R5); R(C2, TONE_LP, p.R8); C(TONE_LP, GND, p.C8);
    R(TONE_HP, TONE_W, (1 - tone) * pot); R(TONE_W, TONE_LP, tone * pot); C(TONE_W, B1, p.C3);
    R(B1, VCC, p.R7); R(B1, GND, p.R3); R(C1, VCC, p.R6); R(E1, GND, p.R4);
    C(C1, VOL_TOP, p.C2); R(VOL_TOP, JACK, (1 - volume) * pot); R(JACK, GND, volume * pot);
    R(JACK, GND, rLeak); R(JACK, GRID, rStop);
    if (cIn > 0) C(GRID, GND, cIn);
    return n;
}

constexpr double kIs = 1e-14, kBr = 5.0, kVt = 0.02585, kIsD = 2.52e-9, kNd = 1.752;

// Transport Ebers-Moll: base and collector currents into the device.
void bjt(double vbe, double vbc, double bf, double& ib, double& ic, double& gbe_b, double& gbc_b, double& gbe_c, double& gbc_c) {
    const double eF = std::exp(std::min(vbe, 1.5) / kVt), eR = std::exp(std::min(vbc, 1.5) / kVt);
    const double iF = kIs * (eF - 1), iR = kIs * (eR - 1);
    ib = iF / bf + iR / kBr;
    ic = iF - iR * (1 + 1 / kBr);
    const double gF = kIs * eF / kVt, gR = kIs * eR / kVt;
    gbe_b = gF / bf; gbc_b = gR / kBr; gbe_c = gF; gbc_c = -gR * (1 + 1 / kBr);
}

// Solves A x = b (dense, partial pivoting).
template <class T>
std::vector<T> solve(std::vector<T> a, std::vector<T> b, int n) {
    for (int c = 0; c < n; ++c) {
        int p = c;
        for (int r = c + 1; r < n; ++r) if (std::abs(a[r * n + c]) > std::abs(a[p * n + c])) p = r;
        if (p != c) { for (int k = 0; k < n; ++k) std::swap(a[c * n + k], a[p * n + k]); std::swap(b[c], b[p]); }
        for (int r = c + 1; r < n; ++r) {
            const T f = a[r * n + c] / a[c * n + c];
            for (int k = c; k < n; ++k) a[r * n + k] -= f * a[c * n + k];
            b[r] -= f * b[c];
        }
    }
    std::vector<T> x(n);
    for (int r = n - 1; r >= 0; --r) {
        T s = b[r];
        for (int k = r + 1; k < n; ++k) s -= a[r * n + k] * x[k];
        x[r] = s / a[r * n + r];
    }
    return x;
}

// Full-node Newton: capacitor companions gc (0 = open) with histories h; vin at the R2 source.
// Returns false if it does not converge.
bool nodalNewton(const Netlist& n, double vin, double gcScale, const std::vector<double>& h, std::vector<double>& v) {
    const int M = NN;
    for (int it = 0; it < 300; ++it) {
        std::vector<double> J(M * M, 0.0), F(M, 0.0);
        auto V = [&](int k) { return k == GND ? 0.0 : (k == VCC ? 9.0 : v[k]); };
        auto stampG = [&](int a, int b, double g) {
            const double i = g * (V(a) - V(b));
            if (a >= 0) { F[a] += i; J[a * M + a] += g; if (b >= 0) J[a * M + b] -= g; }
            if (b >= 0) { F[b] -= i; J[b * M + b] += g; if (a >= 0) J[b * M + a] -= g; }
        };
        for (int k = 0; k < M; ++k) { F[k] += 1e-12 * v[k]; J[k * M + k] += 1e-12; }
        // Source through R2.
        F[IN_R2] += (v[IN_R2] - vin) / n.r2; J[IN_R2 * M + IN_R2] += 1 / n.r2;
        for (auto& r : n.r) stampG(r.a, r.b, 1 / r.r);
        for (size_t k = 0; k < n.c.size(); ++k) {
            const auto& c = n.c[k];
            const double gc = gcScale * c.c;
            stampG(c.a, c.b, gc);
            if (c.a >= 0) F[c.a] -= h[k];
            if (c.b >= 0) F[c.b] += h[k];
        }
        for (auto& q : n.q) {
            double ib, ic, a1, a2, a3, a4;
            const double vbe = V(q.b) - V(q.e), vbc = V(q.b) - V(q.c);
            bjt(vbe, vbc, n.beta, ib, ic, a1, a2, a3, a4);
            F[q.b] += ib; F[q.c] += ic; F[q.e] -= ib + ic;
            // d/dvb, d/dvc, d/dve of ib and ic.
            const double dib[3] = {a1 + a2, -a2, -a1}, dic[3] = {a3 + a4, -a4, -a3};
            const int nodes[3] = {q.b, q.c, q.e};
            for (int j = 0; j < 3; ++j) {
                J[q.b * M + nodes[j]] += dib[j];
                J[q.c * M + nodes[j]] += dic[j];
                J[q.e * M + nodes[j]] -= dib[j] + dic[j];
            }
        }
        for (auto& d : n.d) {
            const double vd = V(d.a) - V(d.k), nvt = kNd * kVt;
            const double ep = std::exp(std::clamp(vd, -1.5, 1.5) / nvt), em = std::exp(-std::clamp(vd, -1.5, 1.5) / nvt);
            const double i = kIsD * (ep - em), g = kIsD * (ep + em) / nvt;
            F[d.a] += i; F[d.k] -= i;
            J[d.a * M + d.a] += g; J[d.a * M + d.k] -= g; J[d.k * M + d.k] += g; J[d.k * M + d.a] -= g;
        }
        auto dx = solve<double>(J, F, M);
        double step = 0;
        for (double x : dx) step = std::max(step, std::abs(x));
        const double scale = step > 0.1 ? 0.1 / step : 1.0; // damped
        for (int k = 0; k < M; ++k) v[k] -= scale * dx[k];
        if (step < 1e-11) return true;
    }
    return false;
}

std::vector<double> dcPoint(const Netlist& n) {
    std::vector<double> v(NN, 0.0), h(n.c.size(), 0.0);
    for (int k : {B4, B3, B2}) v[k] = 0.65;
    for (int k : {C4, C3, C2, C1}) v[k] = 4.5;
    v[B1] = 1.6; v[E1] = 1.0;
    nodalNewton(n, 0.0, 0.0, h, v);
    return v;
}

// Small-signal transfer vin -> output node at frequency f (hybrid-pi from the DC point).
cd acResponse(const Netlist& n, const std::vector<double>& dc, double f, int outNode) {
    const int M = NN;
    const cd s(0.0, 2 * kPi * f);
    std::vector<cd> Y(M * M, 0.0), I(M, 0.0);
    auto add = [&](int a, int b, cd y) {
        if (a >= 0) Y[a * M + a] += y;
        if (b >= 0) Y[b * M + b] += y;
        if (a >= 0 && b >= 0) { Y[a * M + b] -= y; Y[b * M + a] -= y; }
    };
    auto V = [&](int k) { return k < 0 ? (k == VCC ? 9.0 : 0.0) : dc[k]; };
    for (int k = 0; k < M; ++k) Y[k * M + k] += 1e-12;
    add(IN_R2, GND, 1 / n.r2); I[IN_R2] += 1 / n.r2; // unit source
    for (auto& r : n.r) add(r.a < 0 ? GND : r.a, r.b < 0 ? GND : r.b, 1 / r.r);
    for (auto& c : n.c) add(c.a < 0 ? GND : c.a, c.b < 0 ? GND : c.b, s * c.c);
    for (auto& q : n.q) {
        double ib, ic, a1, a2, a3, a4;
        bjt(V(q.b) - V(q.e), V(q.b) - V(q.c), n.beta, ib, ic, a1, a2, a3, a4);
        const double dib[3] = {a1 + a2, -a2, -a1}, dic[3] = {a3 + a4, -a4, -a3};
        const int nodes[3] = {q.b, q.c, q.e};
        for (int j = 0; j < 3; ++j) {
            Y[q.b * M + nodes[j]] += dib[j];
            Y[q.c * M + nodes[j]] += dic[j];
            Y[q.e * M + nodes[j]] -= dib[j] + dic[j];
        }
    }
    for (auto& d : n.d) {
        const double vd = V(d.a) - V(d.k), nvt = kNd * kVt;
        add(d.a, d.k, kIsD * (std::exp(vd / nvt) + std::exp(-vd / nvt)) / nvt);
    }
    return solve<cd>(Y, I, M)[static_cast<size_t>(outNode)];
}

SustainFuzz makePedal(bool v73, float s, float t, float vol, double fs, float rLeak = 1e6f, float rStop = 0, float cIn = 0) {
    SustainFuzz p;
    p.setVersion(v73 ? SustainFuzz::Version::V73 : SustainFuzz::Version::V77);
    p.setSustain(s); p.setTone(t); p.setVolume(vol);
    p.setLoadParameters(rLeak, rStop, cIn);
    p.prepare(fs);
    return p;
}

// ---------------------------------------------------------------------------------------

void testValuesMatchDrawings() {
    auto same = [](const SustainFuzz::Values& a, const Parts& b) {
        const double x[] = {a.R2, a.C1, a.R14, a.R9, a.C10, a.R13, a.R22, a.C4, a.R23, a.C5, a.R19, a.R20, a.R17, a.C12,
                            a.C6, a.R18, a.R21, a.C13, a.R12, a.R16, a.R15, a.C11, a.C7, a.R11, a.R10, a.C9, a.R5, a.R8,
                            a.C8, a.C3, a.R7, a.R3, a.R6, a.R4, a.C2, a.betaF};
        const double y[] = {b.R2, b.C1, b.R14, b.R9, b.C10, b.R13, b.R22, b.C4, b.R23, b.C5, b.R19, b.R20, b.R17, b.C12,
                            b.C6, b.R18, b.R21, b.C13, b.R12, b.R16, b.R15, b.C11, b.C7, b.R11, b.R10, b.C9, b.R5, b.R8,
                            b.C8, b.C3, b.R7, b.R3, b.R6, b.R4, b.C2, b.beta};
        for (size_t i = 0; i < std::size(x); ++i) if (x[i] != y[i]) return false;
        return true;
    };
    const bool ok = same(SustainFuzz::kV77, k77) && same(SustainFuzz::kV73, k73);
    report("Sustain Fuzz: part values of both versions match the drawings", ok, ok ? "36 values each" : "mismatch");
}

void testDcPoint() {
    for (bool v73 : {false, true}) {
        const Parts& p = v73 ? k73 : k77;
        auto net = makeNet(p, 0.5, 0.5, 0.5, 1e6, 0, 0);
        const auto ref = dcPoint(net);
        auto ped = makePedal(v73, 0.5f, 0.5f, 0.5f, 96000.0);
        const auto got = ped.getDcPoint();
        const int nodes[12] = {B4, C4, E4, B3, C3, E3, B2, C2, E2, B1, C1, E1};
        double worst = 0;
        for (int i = 0; i < 12; ++i) worst = std::max(worst, std::abs(got[static_cast<size_t>(i)] - ref[static_cast<size_t>(nodes[i])]));
        std::ostringstream m;
        m << std::fixed << std::setprecision(3) << "Q4 C " << ref[C4] << " V, Q3 C " << ref[C3] << " V, Q2 C " << ref[C2]
          << " V, Q1 C " << ref[C1] << " V; worst node error " << std::scientific << worst << " V";
        // ElectroSmash: the input booster sits near 7 V; the other stages near half supply.
        const bool plausible = v73 ? (ref[C4] > 3.5 && ref[C4] < 6.0) : (ref[C4] > 6.5 && ref[C4] < 7.5);
        const bool ok = worst < 1e-6 && plausible && ref[C3] > 3.5 && ref[C3] < 5.5 && ref[C2] > 3.5 && ref[C2] < 5.5;
        report(std::string("Sustain Fuzz '") + (v73 ? "73" : "77") + ": DC operating point vs independent netlist", ok, m.str());
    }
}

// Pedal driven by a small sine; returns the complex gain at f (DFT over whole cycles).
cd measure(SustainFuzz& p, double f, double fs, double amp) {
    const int settle = static_cast<int>(0.6 * fs);
    const int cycles = std::max(4, static_cast<int>(f * 0.05));
    const int len = static_cast<int>(std::round(cycles * fs / f));
    const double w = 2 * kPi * f / fs;
    for (int i = 0; i < settle; ++i) (void)p.processSample(static_cast<float>(amp * std::sin(w * i)));
    cd acc = 0;
    double ref = 0;
    for (int i = settle; i < settle + len; ++i) {
        const double y = p.processSample(static_cast<float>(amp * std::sin(w * i)));
        acc += y * std::exp(cd(0, -w * i));
        ref += 1;
    }
    // x = amp sin(w i) = amp (e^{jwi} - e^{-jwi}) / 2j  -> DFT of the input: amp / (2j) * len
    const cd in = amp / cd(0, 2) * ref;
    return acc / in;
}

void testSmallSignal() {
    const double fs = 96000.0;
    struct S { bool v73; double sus, tone, vol; float rLeak, rStop, cIn; };
    const S settings[] = {{false, 0.0, 0.5, 1.0, 1e6f, 0, 0},   {false, 0.05, 0.0, 1.0, 1e6f, 0, 0},
                          {false, 0.05, 1.0, 0.5, 1e6f, 0, 0},  {false, 0.02, 0.5, 1.0, 1e6f, 34e3f, 200e-12f},
                          {true, 0.0, 0.5, 1.0, 1e6f, 0, 0},    {true, 0.05, 0.3, 0.7, 1e6f, 0, 0},
                          {true, 0.03, 0.8, 1.0, 1e6f, 34e3f, 200e-12f}};
    const double freqs[] = {60, 250, 1000, 3000, 8000};
    double worst = 0;
    std::string where;
    for (const auto& st : settings) {
        auto net = makeNet(st.v73 ? k73 : k77, st.sus, st.tone, st.vol, st.rLeak, st.rStop, st.cIn);
        const auto dc = dcPoint(net);
        const int out = st.cIn > 0 ? GRID : JACK;
        for (double f : freqs) {
            auto ped = makePedal(st.v73, float(st.sus), float(st.tone), float(st.vol), fs, st.rLeak, st.rStop, st.cIn);
            const double fw = fs / kPi * std::tan(kPi * f / fs);
            const cd h = acResponse(net, dc, fw, out);
            const double amp = 2e-5 / std::max(1e-3, std::abs(h)) * 100.0; // about 2 mV at the output
            const cd g = measure(ped, f, fs, std::min(amp, 1e-3));
            const double err = std::abs(20 * std::log10(std::abs(g) / std::abs(h)));
            if (err > worst) {
                std::ostringstream w;
                w << (st.v73 ? "'73" : "'77") << " sus " << st.sus << " tone " << st.tone << " vol " << st.vol << " at " << f
                  << " Hz (" << 20 * std::log10(std::abs(h)) << " dB)";
                where = w.str();
                worst = err;
            }
        }
    }
    std::ostringstream m;
    m << "7 settings x 5 frequencies, worst " << std::setprecision(3) << worst << " dB at " << where;
    report("Sustain Fuzz: small-signal response vs complex nodal analysis", worst < 0.1, m.str());
}

// Large signal: the reduced port solver against a full-node trapezoidal Newton.
void testTransientAgainstFullNetlist() {
    const double fs = 96000.0;
    double worst = 0, peak = 0;
    for (bool v73 : {false, true}) {
        const Parts& p = v73 ? k73 : k77;
        auto net = makeNet(p, 1.0, 0.5, 1.0, 1e6, 34e3, 200e-12);
        auto v = dcPoint(net);
        std::vector<double> h(net.c.size());
        auto V = [&](int k) { return k < 0 ? 0.0 : v[static_cast<size_t>(k)]; };
        for (size_t k = 0; k < net.c.size(); ++k) h[k] = 2 * fs * net.c[k].c * (V(net.c[k].a) - V(net.c[k].b));
        auto ped = makePedal(v73, 1.0f, 0.5f, 1.0f, fs, 1e6f, 34e3f, 200e-12f);
        for (int i = 0; i < 4000; ++i) {
            const double x = 0.3 * std::sin(2 * kPi * 220 * i / fs) + 0.1 * std::sin(2 * kPi * 1330 * i / fs);
            const double y = ped.processSample(static_cast<float>(x));
            nodalNewton(net, static_cast<float>(x), 2 * fs, h, v);
            for (size_t k = 0; k < net.c.size(); ++k)
                h[k] = 2 * (2 * fs * net.c[k].c) * (V(net.c[k].a) - V(net.c[k].b)) - h[k];
            worst = std::max(worst, std::abs(y - v[GRID]));
            peak = std::max(peak, std::abs(v[GRID]));
        }
    }
    std::ostringstream m;
    m << "full SUSTAIN, 0.3 V + 0.1 V input, both versions: worst " << std::scientific << std::setprecision(2) << worst
      << " V at " << std::fixed << peak << " V peak";
    report("Sustain Fuzz: large-signal transient vs full-node netlist solver", worst < 1e-4 && peak > 0.2, m.str());
}

void testRobustness() {
    const double fs = 192000.0;
    long long failed = 0;
    bool finite = true;
    double peak = 0;
    for (bool v73 : {false, true})
        for (double amp : {0.01, 0.1, 0.5, 2.0})
            for (double f : {82.0, 440.0, 2500.0}) {
                auto ped = makePedal(v73, 1.0f, 0.5f, 1.0f, fs, 1e6f, 34e3f, 200e-12f);
                for (int i = 0; i < 24000; ++i) {
                    const float y = ped.processSample(static_cast<float>(amp * std::sin(2 * kPi * f * i / fs)));
                    finite = finite && std::isfinite(y);
                    peak = std::max(peak, double(std::abs(y)));
                }
                failed += ped.getFailedSolves();
            }
    std::ostringstream m;
    m << "0.01..2 V, 82..2500 Hz, full SUSTAIN: unconverged " << failed << ", peak " << std::setprecision(3) << peak << " V";
    report("Sustain Fuzz: Newton converges for hot inputs, output bounded", failed == 0 && finite && peak < 9.0, m.str());
}

// Steps and noise of +-2 V drive junctions far past conduction, where the pivots of the port
// system reach 1e10 and more.
void testExtremeSteps() {
    double peak = 0.0;
    long long failed = 0;
    bool finite = true;
    for (double fs : {44100.0, 192000.0})
        for (bool noise : {false, true}) {
            SustainFuzz ped;
            ped.prepare(fs);
            ped.setSustain(1.0f);
            ped.setVolume(1.0f);
            ped.setLoadParameters(1.0e6f, 34000.0f, 2.0e-10f);
            unsigned r = 1;
            for (int i = 0; i < static_cast<int>(fs); ++i) {
                r = r * 1664525u + 1013904223u;
                const double x = noise ? (r / 4294967296.0 - 0.5) * 4.0 : ((i / 37) & 1 ? 2.0 : -2.0);
                const double y = ped.processSample(static_cast<float>(x));
                finite = finite && std::isfinite(y);
                peak = std::max(peak, std::abs(y));
            }
            failed += ped.getFailedSolves();
        }
    std::ostringstream m;
    m << "+-2 V square and noise: unconverged " << failed << ", peak " << std::setprecision(3) << peak << " V";
    report("Sustain Fuzz: Newton converges for steps and noise, output bounded", failed == 0 && finite && peak < 9.0, m.str());
}

void testVersionsAndMute() {
    const double fs = 96000.0;
    auto a = makePedal(false, 0.7f, 0.5f, 0.8f, fs), b = makePedal(false, 0.7f, 0.5f, 0.8f, fs);
    b.setVersion(SustainFuzz::Version::V73);
    double diff = 0;
    for (int i = 0; i < 4000; ++i) {
        const float x = static_cast<float>(0.1 * std::sin(2 * kPi * 196 * i / fs));
        diff = std::max(diff, double(std::abs(a.processSample(x) - b.processSample(x))));
    }
    auto c = makePedal(false, 0.7f, 0.5f, 0.8f, fs), d = makePedal(false, 0.7f, 0.5f, 0.8f, fs);
    d.setVersion(SustainFuzz::Version::V73);
    d.setVersion(SustainFuzz::Version::V77);
    bool same = true;
    for (int i = 0; i < 4000 && same; ++i) {
        const float x = static_cast<float>(0.1 * std::sin(2 * kPi * 196 * i / fs));
        const float yc = c.processSample(x), yd = d.processSample(x);
        same = std::memcmp(&yc, &yd, sizeof(float)) == 0;
    }
    auto m = makePedal(false, 1.0f, 0.5f, 0.0f, fs);
    double muted = 0;
    for (int i = 0; i < 2000; ++i) muted = std::max(muted, double(std::abs(m.processSample(static_cast<float>(0.5 * std::sin(i * 0.05)))))) ;
    std::ostringstream msg;
    msg << "'77 vs '73 differ by up to " << std::setprecision(3) << diff << " V; switching back is bit-exact: " << (same ? "yes" : "no")
        << "; VOLUME 0 output " << muted << " V";
    report("Sustain Fuzz: version switch and VOLUME 0", diff > 0.01 && same && muted == 0.0, msg.str());
}

} // namespace

// Every pedal in the rig must run only its own circuit: its output may not depend on the
// knob settings left in the other pedals. (A missing break once sent the Brit Fuzz MkII
// through the Sustain Fuzz, so the Sustain Fuzz knobs changed the Brit Fuzz sound.)
void testRigRoutesEachPedalToItsOwnCircuit() {
    using dsp::circuits::PedalType;
    using dsp::circuits::RigManager;
    using dsp::circuits::RigPreset;
    constexpr int kLast = static_cast<int>(PedalType::OrangePhase);
    auto render = [](int type, float otherKnobs) {
        auto rig = std::make_unique<RigManager>();
        rig->prepare(48000.0, 128);
        rig->setRigPreset(RigPreset::Tweed59);
        rig->setPedalBypass(false);
        for (int q = 1; q <= kLast; ++q) { // leave other settings in every other pedal
            if (q == type) continue;
            rig->setPedalType(static_cast<PedalType>(q));
            rig->setPedalDrive(otherKnobs);
            rig->setPedalTone(otherKnobs);
            rig->setPedalLevel(otherKnobs);
        }
        rig->setPedalType(static_cast<PedalType>(type));
        rig->setPedalDrive(0.7f);
        rig->setPedalTone(0.5f);
        rig->setPedalLevel(0.5f);
        rig->reset();
        std::vector<float> y;
        std::vector<float> b(128);
        for (int k = 0; k < 30; ++k) {
            for (int i = 0; i < 128; ++i)
                b[static_cast<size_t>(i)] = 0.2f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 196.0 * (k * 128 + i) / 48000.0));
            rig->processBlock(b.data(), 128);
            y.insert(y.end(), b.begin(), b.end());
        }
        return y;
    };
    double worst = 0.0;
    int worstType = 0;
    for (int t = 1; t <= kLast; ++t) {
        const auto a = render(t, 0.0f), c = render(t, 1.0f);
        double d = 0.0;
        for (size_t n = 0; n < a.size(); ++n) d = std::max(d, static_cast<double>(std::abs(a[n] - c[n])));
        if (d > worst) { worst = d; worstType = t; }
    }
    std::ostringstream msg;
    msg << kLast << " pedals, other pedals' knobs at 0 vs 1: worst output difference " << worst;
    if (worst > 0.0) msg << " (pedal type " << worstType << ")";
    report("Rig: every pedal type runs only its own circuit", worst == 0.0, msg.str());
}

int main() {
    std::cout << "=== Sustain Fuzz (#110) ===\n";
    testValuesMatchDrawings();
    testDcPoint();
    testSmallSignal();
    testTransientAgainstFullNetlist();
    testRobustness();
    testExtremeSteps();
    testVersionsAndMute();
    testRigRoutesEachPedalToItsOwnCircuit();
    std::cout << "\n" << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
