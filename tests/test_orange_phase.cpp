// Orange Phase (#154): four-stage JFET phaser, '74 (no feedback) and '77 (R15 22k).
//
// The references are solved here from the netlist of the drawing (General Guitar Gadgets
// "MXR Phase 90", 2015June30), not with the pedal's own code: a complex nodal analysis for
// the small-signal response, the LFO as an op-amp with a dominant pole and finite swing at a
// 50 ns step, and the large-signal path as differential equations at 64 times the rate.
#include "dsp/circuits/pedals/OrangePhase.h"
#include "dsp/circuits/PedalRig.h"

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
using dsp::circuits::pedals::OrangePhase;
using Version = OrangePhase::Version;
using cd = std::complex<double>;
constexpr double kPi = std::numbers::pi;
constexpr double kVref = 5.1, kVp = -2.021, kIdss = 5.367e-3, kLambda = 4.0e-3;
constexpr double kVt = 0.02585, kIs = 1.0e-14, kHfe = 100.0;

// ---------------------------------------------------------------------------------------
// Q5 operating point by bisection: E at Vref, two 150k from Vref and 150k from C into B,
// 56k from C to ground.
// ---------------------------------------------------------------------------------------
struct Dc { double vb, vc, ic; };
Dc mixerDc() {
    double lo = 4.0, hi = 5.1, vc = 0.0, ic = 0.0;
    for (int i = 0; i < 200; ++i) {
        const double vb = 0.5 * (lo + hi);
        ic = kIs * (std::exp((kVref - vb) / kVt) - 1.0);
        vc = (ic + vb / 150e3) / (1.0 / 56e3 + 1.0 / 150e3);
        const double f = 2.0 * (kVref - vb) / 150e3 + (vc - vb) / 150e3 + ic / kHfe;
        (f > 0.0 ? lo : hi) = vb;
    }
    return {lo, vc, ic};
}

// ---------------------------------------------------------------------------------------
// Small signal: dense complex nodal analysis (ideal op-amps as VCVS outputs with gain 1e7).
// ---------------------------------------------------------------------------------------
cd response(double f, double vGate, bool feedback, double rLeak, double rStop, double cIn) {
    enum { IN, A, P1, O0, V1P, V1M, V1O, V2P, V2M, V2O, V3P, V3M, V3O, V4P, V4M, V4O, B, C, M, J, G, NN };
    constexpr int nx = NN + 6;   // plus one current per voltage source (input, five op-amps)
    std::vector<cd> m(static_cast<size_t>(nx * (nx + 1)), cd{});
    auto at = [&](int r, int c) -> cd& { return m[static_cast<size_t>(r * (nx + 1) + c)]; };
    const cd s(0.0, 2.0 * kPi * f);
    auto adm = [&](int a, int b, cd y) {
        if (a >= 0) at(a, a) += y;
        if (b >= 0) at(b, b) += y;
        if (a >= 0 && b >= 0) { at(a, b) -= y; at(b, a) -= y; }
    };
    const double u = vGate - kVref - kVp;
    const double gds = u > 0.0 ? 2.0 * kIdss / (kVp * kVp) * u : 0.0;
    adm(IN, A, 1.0 / 10e3); adm(A, P1, s * 10e-9); adm(P1, -1, 1.0 / 470e3);
    const int in[4] = {O0, V1O, V2O, V3O}, vp[4] = {V1P, V2P, V3P, V4P}, vm[4] = {V1M, V2M, V3M, V4M},
              out[4] = {V1O, V2O, V3O, V4O};
    for (int k = 0; k < 4; ++k) {
        adm(in[k], vm[k], 1.0 / 10e3); adm(vm[k], out[k], 1.0 / 10e3);
        adm(in[k], vp[k], s * 47e-9); adm(vp[k], -1, 1.0 / 22e3 + gds);
    }
    if (feedback) adm(V4O, V2M, 1.0 / 22e3);
    adm(O0, B, 1.0 / 150e3); adm(V4O, B, 1.0 / 150e3); adm(C, B, 1.0 / 150e3);
    const Dc dc = mixerDc();
    const double gm = dc.ic / kVt;
    adm(B, -1, gm / kHfe); adm(C, -1, 1.0 / 56e3);
    at(C, B) += gm;
    adm(C, M, s * 47e-9); adm(M, -1, 1.0 / 150e3); adm(M, J, 1.0 / 10e3); adm(J, -1, 1.0 / rLeak);
    adm(J, G, 1.0 / std::max(rStop, 1e-3)); adm(G, -1, s * cIn + 1e-15);
    at(NN, IN) = 1.0; at(IN, NN) = 1.0; at(NN, nx) = 1.0;
    auto opAmp = [&](int row, int p, int n, int o) {
        at(o, row) += 1.0;
        at(row, o) += 1.0e-7; at(row, p) -= 1.0; at(row, n) += 1.0;
    };
    opAmp(NN + 1, P1, O0, O0);
    for (int k = 0; k < 4; ++k) opAmp(NN + 2 + k, vp[k], vm[k], out[k]);
    for (int i = 0; i < nx; ++i) {
        int p = i;
        for (int r = i + 1; r < nx; ++r) if (std::abs(at(r, i)) > std::abs(at(p, i))) p = r;
        for (int c = 0; c <= nx; ++c) std::swap(at(i, c), at(p, c));
        for (int r = 0; r < nx; ++r) if (r != i) {
            const cd q = at(r, i) / at(i, i);
            if (q != cd{}) for (int c = i; c <= nx; ++c) at(r, c) -= q * at(i, c);
        }
    }
    return at(G, nx) / at(G, G);
}

cd measure(OrangePhase& p, double fs, double f, double amp, int settle, int n) {
    cd x{}, y{};
    for (int i = 0; i < settle + n; ++i) {
        const double ph = 2.0 * kPi * f * i / fs;
        const double v = amp * std::sin(ph);
        const double o = p.processSample(static_cast<float>(v));
        if (i >= settle) { const cd e(std::cos(ph), -std::sin(ph)); x += v * e; y += o * e; }
    }
    return y / x;
}

void testSmallSignal() {
    const double fs = 192000.0;
    double worst = 0.0;
    std::string where;
    for (bool fb : {false, true})
        for (double vg : {3.05, 3.10, 3.15, 3.25, 3.45})
            for (double f : {50.0, 110.0, 250.0, 600.0, 1300.0, 3000.0, 8000.0}) {
                OrangePhase p;
                p.setVersion(fb ? Version::V77 : Version::V74);
                p.setLoadParameters(1.0e6f, 68.0e3f, 100.0e-12f);
                p.prepare(fs);
                p.setGateOverride(vg);
                const int n = static_cast<int>(std::lround(std::max(4.0, std::floor(0.1 * f)) * fs / f));
                const cd got = measure(p, fs, f, 1.0e-3, 38400, n);
                const cd want = response(std::tan(kPi * f / fs) * fs / kPi, vg, fb, 1.0e6, 68.0e3, 100.0e-12);
                const double err = std::abs(got - want);   // complex error, unity-gain pedal
                if (err > worst) {
                    worst = err;
                    std::ostringstream w; w << (fb ? "'77" : "'74") << " gate " << vg << " V, " << f << " Hz, |H| " << std::abs(want);
                    where = w.str();
                }
            }
    std::ostringstream m; m << "worst complex error " << worst << " (limit 0.01) at " << where;
    report("small-signal response matches the netlist at 70 points", worst < 0.01, m.str());

    // Sweep character: '74 has two full notches; the feedback of the '77 makes the upper one
    // shallower and adds a resonant peak above the '74 maximum.
    const auto scan = [&](bool fb, double depth) {
        double peak = 0.0; int notches = 0; double a = 0.0, b = 0.0;
        for (double f = 40.0; f < 15000.0; f *= 1.01) {
            const double h = std::abs(response(f, 3.25, fb, 1.0e6, 0.0, 0.0));
            peak = std::max(peak, h);
            if (b > 0.0 && b < a && b < h && b < depth) ++notches;
            a = b; b = h;
        }
        return std::pair{notches, peak};
    };
    const auto [n74, p74] = scan(false, 0.1);
    const auto [n77, p77] = scan(true, 0.5);
    std::ostringstream c; c << "'74: " << n74 << " notches, peak " << p74 << "; '77: " << n77 << " notches, peak " << p77;
    report("two notches, '77 more resonant", n74 == 2 && n77 == 2 && p77 > 1.2 * p74, c.str());
}

void testOperatingPoint() {
    OrangePhase p;
    p.prepare(192000.0);
    for (int i = 0; i < 192000; ++i) (void)p.processSample(0.0f);
    const Dc dc = mixerDc();
    std::ostringstream m; m << "base " << p.getBaseVoltage() << " V (" << dc.vb << "), collector " << p.getCollectorVoltage() << " V (" << dc.vc << ")";
    report("Q5 operating point", std::abs(p.getBaseVoltage() - dc.vb) < 1e-3 && std::abs(p.getCollectorVoltage() - dc.vc) < 5e-3, m.str());
}

void testJfet() {
    double d = 0.0, worst = 0.0;
    const double idss = OrangePhase::drainCurrent(-kVp, 10.0, d);
    // Slope against a central difference, and current continuity across all region limits.
    for (double u : {-0.1, 0.02, 0.2, 0.5})
        for (double v = -1.0; v < 1.0; v += 0.0137) {
            double x = 0.0;
            const double h = 1e-6, num = (OrangePhase::drainCurrent(u, v + h, x) - OrangePhase::drainCurrent(u, v - h, x)) / (2 * h);
            (void)OrangePhase::drainCurrent(u, v, d);
            worst = std::max(worst, std::abs(num - d));
        }
    std::ostringstream m; m << "I_DSS at 10 V " << idss * 1e3 << " mA (5.367 x 1.04), worst slope error " << worst << " S";
    report("JFET law", std::abs(idss - kIdss * 1.04) < 1e-9 && worst < 2e-8, m.str());
}

// ---------------------------------------------------------------------------------------
// LFO reference: IC6 as a dominant-pole op-amp (1 MHz) with its swing limits, explicit
// steps of 50 ns. Nodes: C7, inverting input (C8 to the output), gate.
// ---------------------------------------------------------------------------------------
struct Cycle { double period, duty, gLow, gHigh, gMean; };

template <class Step>
Cycle analyse(Step&& step, double dt, double tSettle, double tRun) {
    // Period from upward crossings of the C7 voltage through 5 V; duty = rising share.
    double t = 0.0, prev = 0.0, first = -1.0, last = -1.0, lo = 1e9, hi = -1e9, sum = 0.0;
    long n = 0, rising = 0; int cycles = 0;
    for (; t < tSettle + tRun; t += dt) {
        const auto [v7, vg] = step();
        if (t > tSettle) {
            if (prev < 5.0 && v7 >= 5.0) { if (first < 0) first = t; else ++cycles; last = t; }
            lo = std::min(lo, vg); hi = std::max(hi, vg); sum += vg; ++n; rising += v7 > prev;
        }
        prev = v7;
    }
    return {(last - first) / std::max(cycles, 1), static_cast<double>(rising) / static_cast<double>(n), lo, hi, sum / static_cast<double>(n)};
}

void testLfo() {
    // Trimmer: gate at 3.10 V with C7 at the lower threshold (independent bisection).
    const double beta = 150.0 / 620.0, c7Low = kVref + beta * (1.0 - kVref);
    double a = 0.0, b = 1.0;
    for (int i = 0; i < 100; ++i) {
        const double t = 0.5 * (a + b), r = 1e6 + t * (1 - t) * 250e3;
        ((t * kVref / r + c7Low / 3.9e6) / (1 / r + 1 / 3.9e6) < 3.10 ? a : b) = t;
    }
    const double wiper = a * kVref, rBias = 1e6 + a * (1 - a) * 250e3;

    bool ok = true;
    std::ostringstream m;
    for (double speed : {0.5, 0.8, 1.0}) {
        const double rs = 4700.0 + 500e3 * dsp::circuits::pedals::taper::audio(1.0 - speed);
        const double tau = rs * 15e-6;
        const double dt = 50e-9;
        double v7 = c7Low, vo = 8.0, vm = c7Low, vg = 3.1;
        const auto ref = analyse([&] {
            const double vplus = kVref + beta * (vo - kVref);
            const double dvo = std::clamp(2.0 * kPi * 1e6 * (vplus - vm), -0.5e6, 0.5e6);
            const double voNew = std::clamp(vo + dt * dvo, 1.0, 8.0);
            const double i19 = (v7 - vm) / 150e3, i18 = (v7 - vg) / 3.9e6;
            vm += (voNew - vo) + dt * i19 / 10e-9;
            v7 += dt * ((vo - v7) / rs - i19 - i18) / 15e-6;
            vg += dt * ((wiper - vg) / rBias + i18) / 47e-9;
            vo = voNew;
            return std::pair{v7, vg};
        }, dt, 0.4 + tau, 4.2 * tau);
        OrangePhase p;
        p.setSpeed(static_cast<float>(speed));
        p.prepare(192000.0);
        const auto got = analyse([&] { (void)p.processSample(0.0f); return std::pair{p.getTimingCapVoltage(), p.getGateVoltage()}; },
                                 1.0 / 192000.0, 0.4 + tau, 4.2 * tau);
        const bool good = std::abs(got.period / ref.period - 1.0) < 0.005 && std::abs(got.duty - ref.duty) < 0.01
                          && std::abs(got.gLow - ref.gLow) < 1e-3 && std::abs(got.gHigh - ref.gHigh) < 1e-3;
        ok &= good;
        m << (speed == 0.5 ? "" : "\n       ") << "SPEED " << speed << ": period " << got.period * 1e3 << " ms (" << ref.period * 1e3
          << "), rising " << got.duty * 100 << " % (" << ref.duty * 100 << "), gate " << got.gLow << " .. " << got.gHigh
          << " V (" << ref.gLow << " .. " << ref.gHigh << ")";
    }
    report("LFO matches the op-amp netlist", ok, m.str());

    // DAFx24 paper 13: 3.25 V offset, 0.15 V amplitude, 65 % duty, 2 Hz, quoted for its pedal.
    double lo = 0.0, hi = 1.0, period = 0.0;
    Cycle c{};
    for (int i = 0; i < 14; ++i) {
        const double x = 0.5 * (lo + hi);
        OrangePhase p;
        p.setSpeed(static_cast<float>(x));
        p.prepare(8000.0);
        c = analyse([&] { (void)p.processSample(0.0f); return std::pair{p.getTimingCapVoltage(), p.getGateVoltage()}; }, 1.0 / 8000.0, 2.0, 6.0);
        period = c.period;
        (period > 0.5 ? lo : hi) = x;
    }
    std::ostringstream d;
    d << "at 2 Hz (SPEED " << lo << "): offset " << 0.5 * (c.gLow + c.gHigh) << " V (3.25), amplitude " << 0.5 * (c.gHigh - c.gLow)
      << " V (0.15), rising " << 100 * c.duty << " % (65)";
    report("gate signal near the published measurement", std::abs(0.5 * (c.gLow + c.gHigh) - 3.25) < 0.05
           && std::abs(0.5 * (c.gHigh - c.gLow) - 0.15) < 0.04 && std::abs(c.duty - 0.65) < 0.10, d.str());

    auto periodAt = [](float x, double run) {
        OrangePhase p; p.setSpeed(x); p.prepare(8000.0);
        return analyse([&] { (void)p.processSample(0.0f); return std::pair{p.getTimingCapVoltage(), p.getGateVoltage()}; }, 1.0 / 8000.0, 1.0, run).period;
    };
    const double slow = periodAt(0.0f, 24.0), fast = periodAt(1.0f, 3.0);
    std::ostringstream r; r << "slowest " << 1.0 / slow << " Hz, fastest " << 1.0 / fast << " Hz";
    report("SPEED range (tenths of a hertz to several hertz)", 1.0 / slow > 0.08 && 1.0 / slow < 0.3 && 1.0 / fast > 4.0 && 1.0 / fast < 15.0, r.str());
}

// ---------------------------------------------------------------------------------------
// Large signal: the netlist as differential equations (backward Euler at 64x, every implicit
// node by bisection), fixed gate.
// ---------------------------------------------------------------------------------------
double jfet(double vg, double v) {
    // Terminal form: source and drain chosen by the sign of the channel voltage.
    const double vds = std::abs(v), vgs = v >= 0.0 ? vg - kVref : vg - (kVref + v);
    const double u = vgs - kVp;
    double i = 0.0;
    if (u > 0.0) i = kIdss / (kVp * kVp) * (vds < u ? (2 * u - vds) * vds : u * u) * (1 + kLambda * vds);
    return v >= 0.0 ? i : -i;
}
template <class F> double bisect(F&& f, double lo, double hi) {   // f increasing
    for (int i = 0; i < 44; ++i) { const double x = 0.5 * (lo + hi); (f(x) < 0.0 ? lo : hi) = x; }
    return 0.5 * (lo + hi);
}
double lim(double v) { return std::clamp(v, 1.0 - kVref, 8.0 - kVref); }

void testLargeSignal() {
    const double fs = 48000.0;
    const int over = 64, n = 480;
    double worst = 0.0;
    std::ostringstream m;
    for (bool fb : {false, true})
        for (double amp : {0.3, 1.5}) {
            const double vg = 3.2, f0 = 400.0;
            OrangePhase p;
            p.setVersion(fb ? Version::V77 : Version::V74);
            p.setLoadParameters(1.0e6f);
            p.prepare(fs * 8);
            p.setGateOverride(vg);
            const double h = 1.0 / (fs * over);
            double qIn = 0.0, x9 = 0.0; std::array<double, 4> q{};   // capacitor voltages
            { const Dc dc = mixerDc(); x9 = dc.vc; }
            double err = 0.0, ref2 = 0.0;
            for (int i = 0; i < n; ++i) {
                double y = 0.0;
                for (int k = 0; k < over; ++k) {
                    const double t = (i * over + k + 1) * h;
                    const double vin = amp * std::sin(2 * kPi * f0 * t);
                    qIn += h * ((vin - qIn) / 480e3) / 10e-9 / (1 + h / (480e3 * 10e-9));
                    const double v0 = lim((vin - qIn) * 470.0 / 480.0);
                    std::array<double, 4> vp{};
                    auto plus = [&](size_t s, double vi) {
                        return bisect([&](double v) { return v / 22e3 + jfet(vg, v) - 47e-9 * (vi - v - q[s]) / h; }, -9.0, 9.0);
                    };
                    vp[0] = plus(0, v0);
                    const double v1 = lim(2 * vp[0] - v0);
                    vp[1] = plus(1, v1);
                    double v3 = 0.0, v4 = 0.0;
                    auto chain = [&](double v2) {
                        vp[2] = plus(2, v2); v3 = lim(2 * vp[2] - v2);
                        vp[3] = plus(3, v3); v4 = lim(2 * vp[3] - v3);
                    };
                    double v2 = lim(2 * vp[1] - v1);
                    if (fb) {
                        const double kf = 10.0 / 22.0;
                        for (int it = 0; it < 30; ++it) { chain(v2); v2 = lim((2 + kf) * vp[1] - v1 - kf * v4); }
                    }
                    chain(v2);
                    const std::array<double, 4> vi{v0, v1, v2, v3};
                    for (size_t s = 0; s < 4; ++s) q[s] = vi[s] - vp[s];
                    // Mixer: collector voltage as a function of the base voltage, then the base node.
                    const double rL = 1.0 / (1.0 / 150e3 + 1.0 / 1010e3);
                    double vc = 0.0;
                    auto base = [&](double vb) {
                        const double iF = kIs * std::exp((kVref - vb) / kVt);
                        auto col = [&](double c) {
                            const double iR = kIs * std::exp((c - vb) / kVt);
                            return c / 56e3 + (c - vb) / 150e3 + (c - x9) / (rL + h / 47e-9) - (iF - iR - (iR - kIs) / 5.0);
                        };
                        vc = bisect(col, -6.0, 6.0);
                        const double iR = kIs * std::exp((vc - vb) / kVt);
                        return -((kVref + v0 - vb) / 150e3 + (kVref + v4 - vb) / 150e3 + (vc - vb) / 150e3
                                 + (iF - kIs) / kHfe + (iR - kIs) / 5.0);
                    };
                    const double vb = bisect(base, 4.2, 9.0);
                    (void)base(vb);
                    const double i9 = (vc - x9) / (rL + h / 47e-9);
                    x9 += h * i9 / 47e-9;
                    y = i9 * rL * 1000.0 / 1010.0;
                }
                double o = 0.0;
                for (int k = 0; k < 8; ++k) o = p.processSample(static_cast<float>(amp * std::sin(2 * kPi * f0 * (i * 8 + k + 1) / (fs * 8))));
                if (i > 200) { err += (o - y) * (o - y); ref2 += y * y; }
            }
            const double rel = std::sqrt(err / ref2);
            worst = std::max(worst, rel);
            m << (fb ? "'77 " : "'74 ") << amp << " V: " << 100 * rel << " %  ";
        }
    report("large-signal waveform matches the netlist (limit 1 %)", worst < 0.01, m.str());
}

void testRobust() {
    bool finite = true; int iter = 0; double peak = 0.0;
    for (double fs : {44100.0, 192000.0, 384000.0})
        for (bool fb : {false, true})
            for (float speed : {0.0f, 0.5f, 1.0f}) {
                OrangePhase p;
                p.setVersion(fb ? Version::V77 : Version::V74);
                p.setSpeed(speed);
                p.setLoadParameters(1.0e6f, 68.0e3f, 100.0e-12f);
                p.prepare(fs);
                unsigned s = 1;
                for (int i = 0; i < 60000; ++i) {
                    s = s * 1664525u + 1013904223u;
                    const double t = i / fs;
                    const float x = i < 40000 ? static_cast<float>(4.0 * std::sin(2 * kPi * 97.0 * t) + 8.0 * (s / 4294967296.0 - 0.5)) : 0.0f;
                    if (i % 9973 == 0) p.setVersion(p.getVersion() == Version::V77 ? Version::V74 : Version::V77);
                    const float y = p.processSample(x);
                    finite &= std::isfinite(y) != 0;
                    peak = std::max(peak, static_cast<double>(std::abs(y)));
                }
                if (p.getWorstIterations() < 0) iter = 1000;
                iter = std::max(iter, p.getWorstIterations());
            }
    std::ostringstream m; m << "8 V peak noise: worst feedback iterations " << iter << ", output peak " << peak << " V";
    report("solvers converge at every sample, output bounded", finite && iter < 30 && peak < 9.0, m.str());

    OrangePhase q;
    q.prepare(192000.0);
    double rest = 0.0;
    for (int i = 0; i < 384000; ++i) { const double y = q.processSample(0.0f); if (i > 192000) rest = std::max(rest, std::abs(y)); }
    std::ostringstream r; r << "output without input " << rest << " V";
    report("silence stays silent", rest < 1e-6, r.str());

    auto rig = std::make_unique<dsp::circuits::PedalRig>();
    rig->prepare(48000.0, 64);
    rig->setPedalType(dsp::circuits::PedalType::OrangePhase);
    std::vector<float> x(4800);
    double a = 0.0, b = 0.0;
    for (int pass = 0; pass < 2; ++pass) {
        rig->setPedalDrive(pass ? 1.0f : 0.0f);
        rig->reset();
        for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3f * static_cast<float>(std::sin(2 * kPi * 440.0 * static_cast<double>(i) / 48000.0));
        rig->processBlock(x.data(), x.size());
        for (float v : x) (pass ? b : a) += v * v;
    }
    std::ostringstream w; w << "energy slow " << a << ", fast " << b;
    report("PedalRig: SPEED reaches the circuit", a > 1.0 && std::abs(a - b) > 0.01 * a, w.str());
}
} // namespace

int main() {
    std::cout << std::setprecision(5);
    testJfet();
    testOperatingPoint();
    testSmallSignal();
    testLfo();
    testLargeSignal();
    testRobust();
    std::cout << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
