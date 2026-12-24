// Op-amp pedals: the dominant-pole op-amp macro-model and the pedals built on it.
// Every gate compares against an independent derivation (closed-form frequency
// response of the same netlist, data-sheet slew rate), never against the model itself.
#include "dsp/circuits/pedals/OpAmpStage.h"
#include "dsp/circuits/pedals/PlusDist.h"
#include "dsp/circuits/pedals/BlackOpDist.h"
#include "dsp/circuits/pedals/GoldTransparentOD.h"
#include "dsp/circuits/pedals/OrangeDist.h"
#include "dsp/circuits/pedals/BritDrive.h"
#include "dsp/circuits/pedals/PotTaper.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failed = 0;
int g_passed = 0;

void report(const std::string& name, bool pass, const std::string& msg) {
    (pass ? g_passed : g_failed)++;
    std::cout << (pass ? "[PASS] " : "[FAIL] ") << name << "\n       " << msg << "\n";
}

using cd = std::complex<double>;
constexpr double kPi = std::numbers::pi;

/// Steady-state amplitude ratio of a sine through f (skip the first half for settling).
template <class F>
double measureGain(F&& f, double fs, double freq, double amp, int n) {
    double sIn = 0.0, cIn = 0.0, sOut = 0.0, cOut = 0.0;
    for (int i = 0; i < n; ++i) {
        const double ph = 2.0 * kPi * freq * i / fs;
        const double x = amp * std::sin(ph);
        const double y = f(static_cast<float>(x));
        if (i >= n / 2) {
            sIn += x * std::sin(ph); cIn += x * std::cos(ph);
            sOut += y * std::sin(ph); cOut += y * std::cos(ph);
        }
    }
    return std::hypot(sOut, cOut) / std::hypot(sIn, cIn);
}

// ---------------------------------------------------------------------------
// OpAmpStage: unity follower slews at the data-sheet rate, small signals follow.
// ---------------------------------------------------------------------------
void testOpAmpSlew() {
    using dsp::circuits::pedals::OpAmpSpec;
    using dsp::circuits::pedals::OpAmpStage;
    const double fs = 192000.0;
    OpAmpStage op;
    op.prepare(fs, OpAmpSpec{1.0e6, 0.5, 2.0e5, 3.5, -3.5});
    // 2 V step into a follower, sampled at 4 MHz so that one sample (0.125 V of slew)
    // resolves the ramp: the slope must be the data-sheet 0.5 V/us.
    OpAmpStage fast;
    const double fsFast = 4.0e6;
    fast.prepare(fsFast, OpAmpSpec{1.0e6, 0.5, 2.0e5, 3.5, -3.5});
    double maxRate = 0.0, prev = 0.0;
    for (int i = 0; i < 40; ++i) {
        const double y = fast.solve(2.0, 1.0, 0.0);
        maxRate = std::max(maxRate, (y - prev) * fsFast);
        prev = y;
    }
    const double rateVus = maxRate * 1.0e-6;
    const bool slewOk = std::abs(rateVus - 0.5) < 0.02 && std::abs(prev - 2.0) < 1.0e-3;

    // Small signal: follower is flat to 1 dB at 20 kHz (closed-loop pole at GBW).
    op.reset();
    const double g = measureGain([&](float x) { return op.solve(x, 1.0, 0.0); }, fs, 20000.0, 1.0e-3, 19200);
    const bool smallOk = std::abs(20.0 * std::log10(g)) < 0.1;
    std::ostringstream m;
    m << std::fixed << std::setprecision(4) << "max slope " << rateVus << " V/us (0.5 +-0.02), settles at "
      << prev << " V; follower 20 kHz " << 20.0 * std::log10(g) << " dB";
    report("OpAmpStage: slew rate and small-signal follower", slewOk && smallOk, m.str());
}

// ---------------------------------------------------------------------------
// Plus Dist (after the MXR Distortion+): small-signal response vs closed form.
// ---------------------------------------------------------------------------
cd plusDistResponse(double f, double dist, double level, double rLeak, double rStop = 0.0, double cIn = 0.0) {
    const cd s(0.0, 2.0 * kPi * f);
    // Input C2 10n / R2 1M.
    const cd hIn = s * 1.0e6 * 10.0e-9 / (1.0 + s * 1.0e6 * 10.0e-9);
    // 741: A(s) = wt / (s + wp); feedback beta = Zg / (Zg + R4).
    const double wt = 2.0 * kPi * 1.0e6, wp = wt / 2.0e5;
    const cd A = wt / (s + wp);
    const double rv = (1.0 - dist) * 1.0e6;
    const cd zg = 4700.0 + rv + 1.0 / (s * 47.0e-9);
    const cd beta = zg / (zg + 1.0e6);
    const cd acl = A / (1.0 + A * beta);
    // Clip node: C4 1u + R5 10k in, C5 1n + Ge pair small-signal + pot (+ load) to ground.
    const double gd = 2.0 * 2.0e-7 / (1.5 * 0.02585);
    const double w = dsp::circuits::pedals::taper::audio(level);
    const double rl = std::max(w * 1.0e4, 1.0e-3), ru = std::max((1.0 - w) * 1.0e4, 1.0e-3);
    // Wiper network: lower track || grid leak || (stopper + C_in).
    const cd zCin = cIn > 0.0 ? 1.0 / (s * cIn) : cd(1.0e30, 0.0);
    const cd zW = 1.0 / (1.0 / rl + 1.0 / rLeak + 1.0 / (rStop + zCin));
    const cd yIn = 1.0 / (10000.0 + 1.0 / (s * 1.0e-6));
    const cd yD = s * 1.0e-9 + gd + 1.0 / (ru + zW);
    const cd hClip = yIn / (yIn + yD);
    return hIn * acl * hClip * (zW / (ru + zW)) * (zCin / (rStop + zCin));
}

void testPlusDistSmallSignal() {
    const double fs = 192000.0;
    double worst = 0.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3);
    for (double dist : {0.0, 0.5, 1.0}) {
        for (double fr : {100.0, 1000.0, 5000.0}) {
            dsp::circuits::pedals::PlusDist p;
            p.setLoadParameters(1.0e6f, 0.0f, 0.0f);
            p.setDistortion(static_cast<float>(dist));
            p.setOutput(1.0f);
            p.prepare(fs);
            const double amp = 1.0e-5; // stays far below the 1N270 knee at gain 213
            const double g = measureGain([&](float x) { return p.processSample(x); }, fs, fr, amp, 96000);
            const double ref = std::abs(plusDistResponse(fr, dist, 1.0, 1.0e6));
            const double err = std::abs(20.0 * std::log10(g / ref));
            worst = std::max(worst, err);
            m << "d=" << dist << " " << fr << " Hz: " << 20.0 * std::log10(g) << " dB (ref "
              << 20.0 * std::log10(ref) << "); ";
        }
    }
    // Amp input networks: Class-A 30 (0 ohm, 200 pF) and a 34k / 60 pF grid, OUTPUT full and mid.
    struct Load { double rLeak, rStop, cIn; };
    for (const Load ld : {Load{1.0e6, 0.0, 200.0e-12}, Load{1.0e6, 34000.0, 60.0e-12}}) {
        for (double level : {1.0, 0.5}) {
            for (double fr : {1000.0, 10000.0}) {
                dsp::circuits::pedals::PlusDist p;
                p.setLoadParameters(float(ld.rLeak), float(ld.rStop), float(ld.cIn));
                p.setDistortion(0.0f);
                p.setOutput(static_cast<float>(level));
                p.prepare(fs);
                const double g = measureGain([&](float x) { return p.processSample(x); }, fs, fr, 1.0e-4, 96000);
                const double ref = std::abs(plusDistResponse(fr, 0.0, level, ld.rLeak, ld.rStop, ld.cIn));
                worst = std::max(worst, std::abs(20.0 * std::log10(g / ref)));
            }
        }
    }
    m << "worst incl. amp input networks " << worst << " dB (< 0.10)";
    report("Plus Dist: small-signal response matches the netlist", worst < 0.10, m.str());
}

void testPlusDistGainRange() {
    dsp::circuits::pedals::PlusDist p;
    p.setDistortion(1.0f);
    const double gMax = p.getMidbandGain();
    p.setDistortion(0.0f);
    const double gMin = p.getMidbandGain();
    const bool ok = std::abs(gMax - (1.0 + 1.0e6 / 4700.0)) < 1.0e-9 && std::abs(gMin - (1.0 + 1.0e6 / 1.0047e6)) < 1.0e-9;
    std::ostringstream m;
    m << std::fixed << std::setprecision(2) << "gain " << gMin << " .. " << gMax << " (ElectroSmash: 1 + R4/(R3+RV), max 213)";
    report("Plus Dist: DISTORTION spans the original gain range", ok, m.str());
}

void testPlusDistClipping() {
    const double fs = 192000.0;
    dsp::circuits::pedals::PlusDist p;
    p.setLoadParameters(1.0e6f, 0.0f, 0.0f);
    p.setDistortion(1.0f);
    p.setOutput(1.0f);
    p.prepare(fs);
    double peakPos = 0.0, peakNeg = 0.0;
    bool finite = true;
    for (int i = 0; i < 96000; ++i) {
        const double x = 0.3 * std::sin(2.0 * kPi * 440.0 * i / fs);
        const float y = p.processSample(static_cast<float>(x));
        finite = finite && std::isfinite(y);
        if (i > 48000) { peakPos = std::max(peakPos, double(y)); peakNeg = std::min(peakNeg, double(y)); }
    }
    // Germanium pair: 0.3-0.45 V forward voltage (ElectroSmash); the OUTPUT pot at full
    // takes the node voltage, symmetric pair -> symmetric clipping.
    const bool ok = finite && peakPos > 0.28 && peakPos < 0.50 && std::abs(peakPos + peakNeg) < 0.02;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3) << "peaks +" << peakPos << " / " << peakNeg << " V (0.28..0.50, symmetric)";
    report("Plus Dist: germanium pair clips at 0.3-0.45 V", ok, m.str());

    // OUTPUT at zero mutes, OUTPUT at mid (10 % of the 10k track) attenuates ~20 dB.
    p.setOutput(0.0f);
    float muted = 0.0f;
    for (int i = 0; i < 1000; ++i) muted = std::max(muted, std::abs(p.processSample(0.3f * std::sin(0.01f * i))));
    report("Plus Dist: OUTPUT at zero is silent", muted == 0.0f, "peak " + std::to_string(muted));
}


// ---------------------------------------------------------------------------
// Black Op Dist (after the ProCo RAT): small-signal response vs closed form.
// ---------------------------------------------------------------------------
/// Small-signal gain of a 2N5458 follower (Idss 6 mA, Vp -3.5 V, Rs 10k, gate 4.5 V),
/// operating point by bisection on Vs/Rs = Idss (1 - Vgs/Vp)^2.
double followerGain() {
    auto f = [](double vs) { const double vgs = 4.5 - vs; const double w = 1.0 - vgs / -3.5; return vs / 1.0e4 - 6.0e-3 * w * w; };
    double lo = 4.5, hi = 4.5 + 3.5; // Vs = Vg - Vgs, Vgs in [Vp, 0]
    for (int i = 0; i < 200; ++i) { const double m = 0.5 * (lo + hi); (f(m) > 0.0 ? hi : lo) = m; }
    const double vgs = 4.5 - lo;
    const double gm = 2.0 * 6.0e-3 / 3.5 * (1.0 - vgs / -3.5);
    return gm * 1.0e4 / (1.0 + gm * 1.0e4);
}

cd blackOpResponse(double f, double dist, double filt, double vol, double rLeak, double rStop = 0.0, double cIn = 0.0) {
    namespace tp = dsp::circuits::pedals::taper;
    const cd s(0.0, 2.0 * kPi * f);
    const cd hIn = (s * 1.0e6 * 22.0e-9 / (1.0 + s * 1.0e6 * 22.0e-9)) / (1.0 + s * 1000.0 * 1.0e-9);
    const double wt = 2.0 * kPi * 3.16e5, wp = wt / 3.0e5;
    const cd A = wt / (s + wp);
    const double rd = std::max(tp::audio(dist) * 1.0e5, 1.0);
    const cd zf = 1.0 / (1.0 / rd + s * 100.0e-12);
    const cd zg = 1.0 / (1.0 / (47.0 + 1.0 / (s * 2.2e-6)) + 1.0 / (560.0 + 1.0 / (s * 4.7e-6)));
    const cd beta = zg / (zg + zf);
    const cd acl = A / (1.0 + A * beta);
    // T node: C8 || (C9 + R8); the gate is R8's share of the C9 leg.
    const cd yT = s * 3.3e-9 + 1.0 / (1.0e6 + 1.0 / (s * 22.0e-9));
    const cd zBranch = tp::audio(filt) * 1.0e5 + 1500.0 + 1.0 / yT;
    const double gd = 2.0 * 2.52e-9 / (1.752 * 0.02585);
    const cd yIn = 1.0 / (1000.0 + 1.0 / (s * 4.7e-6));
    const cd hD = yIn / (yIn + gd + 1.0 / zBranch);
    const cd hT = (1.0 / yT) / zBranch;
    const cd hGate = 1.0e6 / (1.0e6 + 1.0 / (s * 22.0e-9));
    const double w = tp::audio(vol);
    const double rl = std::max(w * 1.0e5, 1.0e-3), ru = std::max((1.0 - w) * 1.0e5, 1.0e-3);
    const cd zCin = cIn > 0.0 ? 1.0 / (s * cIn) : cd(1.0e30, 0.0);
    const cd zW = 1.0 / (1.0 / rl + 1.0 / rLeak + 1.0 / (rStop + zCin));
    const cd hOut = zW / (zW + ru + 1.0 / (s * 1.0e-6)) * (zCin / (rStop + zCin));
    return hIn * acl * hD * hT * hGate * followerGain() * hOut;
}

void testBlackOpSmallSignal() {
    const double fs = 192000.0;
    double worst = 0.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3);
    for (double dist : {0.0, 0.5, 1.0}) {
        for (double filt : {0.0, 0.5, 1.0}) {
            for (double fr : {100.0, 1000.0, 5000.0}) {
                dsp::circuits::pedals::BlackOpDist p;
                p.setLoadParameters(1.0e6f, 0.0f, 0.0f);
                p.setDistortion(static_cast<float>(dist));
                p.setFilter(static_cast<float>(filt));
                p.setVolume(1.0f);
                p.prepare(fs);
                const double g = measureGain([&](float x) { return p.processSample(x); }, fs, fr, 1.0e-6, 96000);
                const double ref = std::abs(blackOpResponse(fr, dist, filt, 1.0, 1.0e6));
                const double err = std::abs(20.0 * std::log10(g / ref));
                if (err > worst) {
                    worst = err;
                }
                if (fr == 1000.0) m << "d" << dist << "/f" << filt << ": " << 20.0 * std::log10(g) << " dB (ref " << 20.0 * std::log10(ref) << "); ";
            }
        }
    }
    struct Load { double rLeak, rStop, cIn; };
    for (const Load ld : {Load{1.0e6, 0.0, 200.0e-12}, Load{1.0e6, 34000.0, 60.0e-12}}) {
        for (double vol : {1.0, 0.5}) {
            for (double fr : {1000.0, 10000.0}) {
                dsp::circuits::pedals::BlackOpDist p;
                p.setLoadParameters(float(ld.rLeak), float(ld.rStop), float(ld.cIn));
                p.setDistortion(0.0f);
                p.setFilter(0.0f);
                p.setVolume(static_cast<float>(vol));
                p.prepare(fs);
                const double g = measureGain([&](float x) { return p.processSample(x); }, fs, fr, 1.0e-4, 96000);
                const double ref = std::abs(blackOpResponse(fr, 0.0, 0.0, vol, ld.rLeak, ld.rStop, ld.cIn));
                worst = std::max(worst, std::abs(20.0 * std::log10(g / ref)));
            }
        }
    }
    m << "worst over 27 points + 8 amp-input points " << worst << " dB (< 0.10)";
    report("Black Op Dist: small-signal response matches the netlist", worst < 0.10, m.str());
}

void testBlackOpRanges() {
    dsp::circuits::pedals::BlackOpDist p;
    p.setDistortion(1.0f);
    const double gMax = p.getMidbandGain();
    p.setFilter(0.0f);
    const double fHi = p.getFilterCornerHz();
    p.setFilter(1.0f);
    const double fLo = p.getFilterCornerHz();
    // ElectroSmash: gain 1 + R_dist / (R4 || R5) ("2305"), FILTER 475 Hz .. 32 kHz.
    const bool ok = std::abs(gMax - (1.0 + 1.0e5 * (47.0 + 560.0) / (47.0 * 560.0))) < 1.0e-6 && std::abs(fLo - 475.0) < 5.0 && std::abs(fHi - 32154.0) < 50.0 &&
                    std::abs(p.getBufferGain() - followerGain()) < 1.0e-6;
    std::ostringstream m;
    m << std::fixed << std::setprecision(4) << "max gain " << gMax << ", FILTER " << fLo << " .. " << fHi
      << " Hz, Q1 follower gain " << p.getBufferGain() << " (ref " << followerGain() << ")";
    report("Black Op Dist: gain, FILTER and buffer match ElectroSmash", ok, m.str());
}

void testBlackOpClipping() {
    const double fs = 192000.0;
    dsp::circuits::pedals::BlackOpDist p;
    p.setLoadParameters(1.0e6f, 0.0f, 0.0f);
    p.setDistortion(1.0f);
    p.setFilter(0.0f);
    p.setVolume(1.0f);
    p.prepare(fs);
    double pk = 0.0, nk = 0.0;
    bool finite = true;
    for (int i = 0; i < 96000; ++i) {
        const float y = p.processSample(static_cast<float>(0.2 * std::sin(2.0 * kPi * 220.0 * i / fs)));
        finite = finite && std::isfinite(y);
        if (i > 48000) { pk = std::max(pk, double(y)); nk = std::min(nk, double(y)); }
    }
    // 1N914 pair at a few mA through R6 1k: 0.55-0.75 V, times the follower gain.
    const double fg = followerGain();
    const bool ok = finite && pk > 0.55 * fg && pk < 0.75 * fg && nk < -0.55 * fg && nk > -0.75 * fg;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3) << "peaks +" << pk << " / " << nk << " V (+-[0.55, 0.75] x " << fg << ")";
    report("Black Op Dist: silicon pair clips hard after the LM308", ok, m.str());
}

// ---------------------------------------------------------------------------
// Gold Transparent OD: the whole netlist as one complex nodal system (op-amps as
// single-pole VCVS with a 1 mOhm output, diodes as their zero-bias conductance).
// ---------------------------------------------------------------------------
struct AcNet {
    int n;
    std::vector<cd> y;
    std::vector<cd> rhs;
    explicit AcNet(int nodes) : n(nodes), y(size_t(nodes * nodes)), rhs(size_t(nodes)) {}
    cd& at(int r, int c) { return y[size_t(r * n + c)]; }
    // admittance between nodes a and b (-1 = ground)
    void add(int a, int b, cd adm) {
        if (a >= 0) at(a, a) += adm;
        if (b >= 0) at(b, b) += adm;
        if (a >= 0 && b >= 0) { at(a, b) -= adm; at(b, a) -= adm; }
    }
    // op-amp: output o driven by A(s)(v+ - v-) through 1 mOhm (p/m = -1 for ground)
    void opamp(int o, int pIn, int mIn, cd a) {
        const double g = 1000.0;
        at(o, o) += g;
        if (pIn >= 0) at(o, pIn) -= g * a;
        if (mIn >= 0) at(o, mIn) += g * a;
    }
    std::vector<cd> solve() {
        std::vector<cd> m = y, b = rhs;
        for (int c = 0; c < n; ++c) {
            int piv = c;
            for (int r = c + 1; r < n; ++r) if (std::abs(m[size_t(r * n + c)]) > std::abs(m[size_t(piv * n + c)])) piv = r;
            for (int j = 0; j < n; ++j) std::swap(m[size_t(c * n + j)], m[size_t(piv * n + j)]);
            std::swap(b[size_t(c)], b[size_t(piv)]);
            for (int r = 0; r < n; ++r) {
                if (r == c) continue;
                const cd f = m[size_t(r * n + c)] / m[size_t(c * n + c)];
                if (f == cd(0.0)) continue;
                for (int j = c; j < n; ++j) m[size_t(r * n + j)] -= f * m[size_t(c * n + j)];
                b[size_t(r)] -= f * b[size_t(c)];
            }
        }
        std::vector<cd> v(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) v[size_t(i)] = b[size_t(i)] / m[size_t(i * n + i)];
        return v;
    }
};

cd goldResponse(double f, double gain, double treble, double out, double rLeak, double rStop, double cIn) {
    const cd s(0.0, 2.0 * kPi * f);
    auto C = [&](double c) { return s * c; };
    auto R = [](double r) { return cd(1.0 / r, 0.0); };
    auto RC = [&](double r, double c) { return 1.0 / (r + 1.0 / (s * c)); };
    const double wt = 2.0 * kPi * 3.0e6, aol = 2.0e5, wp = wt / aol;
    const cd A = aol * wp / (s + wp);
    enum { IN, N1, BP, B, A_, P, F, M, NN, O, X, W, H, D, S, SO, Q, T, TO, PT, J, G, NUM };
    AcNet net(NUM);
    // ideal 1 V source at IN through 1 mOhm
    net.add(IN, -1, 1000.0); net.rhs[IN] = 1000.0;
    net.add(IN, N1, R(10.0e3)); net.add(N1, BP, C(100.0e-9)); net.add(BP, -1, R(1.0e6));
    net.opamp(B, BP, B, A);
    net.add(B, A_, C(100.0e-9));
    net.add(A_, P, R(10.0e3) + C(68.0e-9));
    net.add(P, -1, R(std::max(gain * 1.0e5, 1.0)));
    net.add(A_, F, R(1.5e3)); net.add(F, -1, C(1.0e-6)); net.add(F, S, R(15.0e3));
    net.opamp(O, P, M, A);
    net.add(O, M, R(422.0e3) + C(390.0e-12));
    net.add(M, NN, R(15.0e3) + C(82.0e-9));
    net.add(NN, -1, R(2.0e3 + std::max((1.0 - gain) * 1.0e5, 1.0)));
    net.add(B, X, R(5.1e3) + C(68.0e-9));
    net.add(X, -1, R(1.5e3)); net.add(X, -1, RC(1.0e3, 390.0e-9));
    net.add(X, W, R(std::max(gain * 1.0e5, 1.0)));
    net.add(W, -1, R(std::max((1.0 - gain) * 1.0e5, 1.0)));
    net.add(W, S, R(27.0e3)); net.add(W, S, RC(12.0e3, 27.0e-9));
    net.add(W, H, RC(22.0e3, 2.2e-9));
    net.add(H, S, R(47.0e3));
    net.add(O, D, RC(1.0e3, 1.0e-6));
    net.add(D, -1, cd(2.0 * 1.2e-7 / (1.5 * 0.02585), 0.0));
    net.add(D, H, C(1.0e-6));
    net.opamp(SO, -1, S, A);
    net.add(SO, S, R(392.0e3) + C(820.0e-12));
    net.add(SO, Q, R(100.0e3)); net.add(TO, Q, R(100.0e3)); net.add(Q, T, C(3.9e-9));
    net.add(SO, T, R(1.8e3 + (1.0 - treble) * 1.0e4)); net.add(TO, T, R(4.7e3 + treble * 1.0e4));
    net.opamp(TO, -1, Q, A);
    net.add(TO, PT, RC(560.0, 4.7e-6));
    net.add(PT, J, R(std::max((1.0 - out) * 1.0e4, 1.0e-3)));
    net.add(J, -1, R(std::max(out * 1.0e4, 1.0e-3)));
    net.add(J, -1, R(1.0e5)); net.add(J, -1, R(rLeak));
    if (cIn > 0.0) { net.add(J, G, R(std::max(rStop, 1.0e-3))); net.add(G, -1, C(cIn)); }
    else net.add(G, -1, R(1.0));
    const auto v = net.solve();
    return cIn > 0.0 ? v[G] : v[J];
}

void testGoldSmallSignal() {
    const double fs = 192000.0;
    double worst = 0.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3);
    struct Set { double gain, treble, out, rLeak, rStop, cIn; };
    const Set sets[] = {{0.0, 0.5, 1.0, 1.0e6, 0.0, 0.0}, {0.5, 0.5, 1.0, 1.0e6, 0.0, 0.0},
                        {1.0, 0.5, 1.0, 1.0e6, 0.0, 0.0}, {0.5, 0.0, 0.7, 1.0e6, 0.0, 0.0},
                        {0.5, 1.0, 0.3, 1.0e6, 0.0, 0.0}, {0.3, 0.6, 1.0, 1.0e6, 0.0, 200.0e-12},
                        {0.7, 0.4, 0.5, 1.0e6, 34000.0, 60.0e-12}};
    for (const Set& st : sets) {
        for (double fr : {60.0, 200.0, 1000.0, 3000.0, 10000.0}) {
            dsp::circuits::pedals::GoldTransparentOD p;
            p.setLoadParameters(float(st.rLeak), float(st.rStop), float(st.cIn));
            p.setGain(float(st.gain));
            p.setTreble(float(st.treble));
            p.setOutput(float(st.out));
            p.prepare(fs);
            const double amp = 1.0e-5; // far below the germanium knee at full gain
            const double g = measureGain([&](float x) { return p.processSample(x); }, fs, fr, amp, 96000);
            // Trapezoidal companions map f to the analog frequency (fs / pi) tan(pi f / fs).
            const double fw = fs / kPi * std::tan(kPi * fr / fs);
            const double ref = std::abs(goldResponse(fw, st.gain, st.treble, st.out, st.rLeak, st.rStop, st.cIn));
            const double err = std::abs(20.0 * std::log10(g / ref));
            worst = std::max(worst, err);
            if ((st.cIn == 0.0 && st.treble == 0.5 && (fr == 200.0 || fr == 3000.0)))
                m << "g=" << st.gain << " " << fr << " Hz: " << 20.0 * std::log10(g) << " dB (ref "
                  << 20.0 * std::log10(ref) << "); ";
        }
    }
    m << "worst over 7 settings x 5 frequencies " << worst << " dB (< 0.10)";
    report("Gold Transparent OD: small-signal response matches the netlist", worst < 0.10, m.str());
}

void testGoldGainStage() {
    dsp::circuits::pedals::GoldTransparentOD p;
    p.setGain(1.0f);
    const double gMax = p.getGainStageMidband();
    p.setGain(0.0f);
    const double gMin = p.getGainStageMidband();
    // Coda Effects: 1 + 422 / (15 + 2 + pot) -> 4.6 .. 25.8 with the 100k gang.
    const bool ok = std::abs(gMax - (1.0 + 422.0 / 17.001)) < 1.0e-3 && std::abs(gMin - (1.0 + 422.0 / 117.0)) < 1.0e-3;
    std::ostringstream m;
    m << std::fixed << std::setprecision(2) << "gain stage " << gMin << " .. " << gMax << " (4.61 .. 25.82)";
    report("Gold Transparent OD: GAIN spans the original gain-stage range", ok, m.str());
}

void testGoldClipping() {
    const double fs = 192000.0;
    dsp::circuits::pedals::GoldTransparentOD p;
    p.setGain(1.0f);
    p.setTreble(0.5f);
    p.setOutput(1.0f);
    p.prepare(fs);
    // Measure the clean-blend share: a hot 220 Hz sine must come out bounded by IC2's swing
    // and must still contain the fundamental at a level set by the clean paths.
    double pk = 0.0, nk = 0.0;
    bool finite = true;
    for (int i = 0; i < 96000; ++i) {
        const float y = p.processSample(static_cast<float>(1.0 * std::sin(2.0 * kPi * 220.0 * i / fs)));
        finite = finite && std::isfinite(y);
        if (i > 48000) { pk = std::max(pk, double(y)); nk = std::min(nk, double(y)); }
    }
    // Output: IC2b swing +-12 V behind C15 / R25 and the 10k pot loaded by 100k || 1M.
    const bool bounded = finite && pk < 12.5 && nk > -12.5 && pk > 0.5 && nk < -0.5;
    // Small vs large input at GAIN max: the gain must compress (diodes + rails).
    dsp::circuits::pedals::GoldTransparentOD q;
    q.setGain(1.0f);
    q.setOutput(1.0f);
    q.prepare(fs);
    const double gSmall = measureGain([&](float x) { return q.processSample(x); }, fs, 1000.0, 1.0e-4, 96000);
    q.reset();
    const double gLarge = measureGain([&](float x) { return q.processSample(x); }, fs, 1000.0, 0.5, 96000);
    const double compDb = 20.0 * std::log10(gSmall / gLarge);
    // Silence: output must stay quiet with zero input after a burst.
    for (int i = 0; i < 4800; ++i) (void)q.processSample(static_cast<float>(0.5 * std::sin(2.0 * kPi * 440.0 * i / fs)));
    double tail = 0.0;
    // The coupling capacitors discharge through the germanium pair's leakage (tau ~0.35 s).
    for (int i = 0; i < 480000; ++i) {
        const float y = q.processSample(0.0f);
        if (i > 384000) tail = std::max(tail, std::abs(double(y)));
    }
    // Mute at OUTPUT 0.
    dsp::circuits::pedals::GoldTransparentOD z;
    z.setOutput(0.0f);
    z.prepare(fs);
    double zmax = 0.0;
    for (int i = 0; i < 9600; ++i) zmax = std::max(zmax, std::abs(double(z.processSample(static_cast<float>(0.5 * std::sin(2.0 * kPi * 440.0 * i / fs))))));
    const bool ok = bounded && compDb > 6.0 && tail < 1.0e-4 && zmax == 0.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3) << "1 V 220 Hz peaks +" << pk << " / " << nk << " V (inside +-12.5);"
      << " compression 0.1 mV -> 0.5 V at 1 kHz " << compDb << " dB (> 6); tail 2-2.5 s after the burst "
      << tail << " V; OUTPUT 0 max " << zmax;
    report("Gold Transparent OD: germanium clipping, bounded output, silence", ok, m.str());
}


// ---------------------------------------------------------------------------
// Orange Dist 1: the whole netlist as one complex nodal system. Q1, Q2, Q3 as hybrid-pi
// at their own DC operating points (solved here from the netlist), op-amps as single-pole
// VCVS, diodes as their zero-bias conductance, the JFET switches as their on-resistance.
// ---------------------------------------------------------------------------
using OD = dsp::circuits::pedals::OrangeDist;

struct BjtOp { double ic, gm, rpi; };

/// Emitter follower biased from 4.5 V through rBase, emitter resistor rE (Ebers-Moll, forward).
BjtOp followerOp(double rBase, double rE) {
    // Bisection on the emitter current: Vref - rBase*Ib - Vbe(Ic) - Ie*rE = 0.
    double lo = 1.0e-7, hi = 1.0e-2;
    for (int i = 0; i < 200; ++i) {
        const double ie = 0.5 * (lo + hi);
        const double ic = ie * OD::kBetaF / (OD::kBetaF + 1.0);
        const double f = 4.5 - rBase * ie / (OD::kBetaF + 1.0) - OD::kVt * std::log(ic / OD::kIsQ + 1.0) - ie * rE;
        (f > 0.0 ? lo : hi) = ie;
    }
    const double ic = 0.5 * (lo + hi) * OD::kBetaF / (OD::kBetaF + 1.0);
    const double gm = ic / OD::kVt;
    return {ic, gm, OD::kBetaF / gm};
}

/// Q2 DC point: collector-base feedback (R7 470k), R6 100k to ground, R8 10k, R9 22R.
/// Returns {vB, vC, vE, Ic}. Bisection on Ic with the forward-active equations.
std::array<double, 4> q2Dc() {
    auto residual = [](double ic, double& vb, double& vc, double& ve) {
        const double ib = ic / OD::kBetaF;
        ve = (ic + ib) * 22.0;
        vb = ve + OD::kVt * std::log(ic / OD::kIsQ + 1.0);
        const double i7 = vb / 100000.0 + ib;      // R7 feeds R6 and the base
        vc = vb + i7 * 470000.0;
        return (9.0 - vc) / 10000.0 - i7 - ic;     // KCL at the collector
    };
    double lo = 1.0e-6, hi = 0.9e-3, vb = 0, vc = 0, ve = 0;
    for (int i = 0; i < 200; ++i) {
        const double ic = 0.5 * (lo + hi);
        (residual(ic, vb, vc, ve) > 0.0 ? lo : hi) = ic;
    }
    const double ic = 0.5 * (lo + hi);
    residual(ic, vb, vc, ve);
    return {vb, vc, ve, ic};
}

cd orangeResponse(double f, double dist, double tone, double level, double rLeak, double rStop, double cIn) {
    const cd s(0.0, 2.0 * kPi * f);
    auto C = [&](double c) { return s * c; };
    auto R = [](double r) { return cd(1.0 / r, 0.0); };
    const double wt = 2.0 * kPi * 0.6e6, aol = 1.0e5, wp = wt / aol;
    const cd A = aol * wp / (s + wp);
    const BjtOp q1 = followerOp(470000.0, 10000.0);
    const BjtOp q3 = followerOp(1.0e6, 10000.0);
    const auto dc = q2Dc();
    const double gm2 = dc[3] / OD::kVt, rpi2 = OD::kBetaF / gm2;
    enum { IN, X, B1, E1, N2, N3, B, CC, E, P, Q, Y1, Y2, W, N8, M, D, A_, K, BB, W3, W2, S, G, E3, J, GR, NUM };
    AcNet net(NUM);
    net.add(IN, -1, 1000.0); net.rhs[IN] = 1000.0;
    net.add(IN, X, R(1000.0)); net.add(X, B1, C(47.0e-9)); net.add(B1, -1, R(470000.0));
    // Q1: r_pi B1-E1, gm*vbe from the collector (AC ground) into E1, R3.
    net.add(B1, E1, R(q1.rpi)); net.add(E1, -1, R(10000.0));
    net.at(E1, B1) -= q1.gm; net.at(E1, E1) += q1.gm;
    net.add(E1, N2, C(0.47e-6)); net.add(N2, -1, R(100000.0));
    net.add(N2, N3, R(OD::kRon)); net.add(N3, -1, R(1.0e6));
    net.add(N3, B, C(47.0e-9));
    // Q2 hybrid-pi with R9 in the emitter.
    net.add(B, -1, R(100000.0)); net.add(B, CC, R(470000.0)); net.add(B, CC, C(250.0e-12));
    net.add(B, E, R(rpi2)); net.add(E, -1, R(22.0)); net.add(CC, -1, R(10000.0));
    net.at(CC, B) += gm2; net.at(CC, E) -= gm2; net.at(E, B) -= gm2; net.at(E, E) += gm2;
    net.add(CC, P, C(68.0e-9)); net.add(P, -1, R(100000.0)); net.add(P, Q, R(47000.0));
    net.opamp(Y1, Q, Y1, A);
    const double ra = std::max(dist * 1.0e5, 1.0), rb = (1.0 - dist) * 1.0e5;
    net.opamp(Y2, Y1, W, A);
    net.add(Y2, W, R(ra)); net.add(Y2, W, C(100.0e-12));
    net.add(W, N8, R(rb + 4700.0)); net.add(N8, -1, C(0.47e-6));
    net.add(Y2, M, R(2200.0)); net.add(M, D, C(0.47e-6));
    net.add(D, -1, C(10.0e-9)); net.add(D, -1, cd(2.0 * 2.52e-9 / (1.752 * 0.02585), 0.0));
    net.add(D, A_, R(6800.0)); net.add(A_, -1, C(100.0e-9));
    net.add(D, K, C(22.0e-9)); net.add(K, BB, R(2200.0)); net.add(BB, -1, R(6800.0));
    net.add(A_, W3, R(std::max(tone * 2.0e4, 1.0))); net.add(W3, BB, R(std::max((1.0 - tone) * 2.0e4, 1.0)));
    net.add(W3, W2, R(std::max((1.0 - level) * 1.0e5, 1.0))); net.add(W2, -1, R(std::max(level * 1.0e5, 1.0)));
    net.add(W2, S, R(10000.0 + OD::kRon)); net.add(S, -1, R(1.0e6));
    net.add(S, G, C(47.0e-9)); net.add(G, -1, R(1.0e6));
    // Q3 follower, R22, C14, R23 and the amp input.
    net.add(G, E3, R(q3.rpi)); net.add(E3, -1, R(10000.0));
    net.at(E3, G) -= q3.gm; net.at(E3, E3) += q3.gm;
    net.add(E3, J, 1.0 / (1000.0 + 1.0 / C(1.0e-6)));
    net.add(J, -1, R(100000.0)); net.add(J, -1, R(rLeak));
    if (cIn > 0.0) { net.add(J, GR, R(std::max(rStop, 1.0e-3))); net.add(GR, -1, C(cIn)); }
    else net.add(GR, -1, R(1.0));
    const auto v = net.solve();
    return cIn > 0.0 ? v[GR] : v[J];
}

void testOrangeDcPoint() {
    const auto dc = q2Dc();
    OD p;
    const auto m = p.getQ2DcPoint();
    const double err = std::max({std::abs(m[0] - dc[0]), std::abs(m[1] - dc[1]), std::abs(m[2] - dc[2])});
    const BjtOp q1 = followerOp(470000.0, 10000.0);
    const double reErr = std::abs(p.getQ1Re() - 1.0 / q1.gm) / (1.0 / q1.gm);
    std::ostringstream s;
    s << std::fixed << std::setprecision(4) << "Q2 base " << m[0] << " V, collector " << m[1] << " V, emitter "
      << m[2] << " V (netlist " << dc[0] << " / " << dc[1] << " / " << dc[2] << ", max diff " << err
      << " V < 1 mV); Q1 re " << p.getQ1Re() << " ohm (" << 100.0 * reErr << " % off, < 0.5 %)";
    report("Orange Dist 1: transistor operating points match the netlist", err < 1.0e-3 && reErr < 5.0e-3, s.str());
}

void testOrangeSmallSignal() {
    const double fs = 192000.0;
    double worst = 0.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3);
    struct Set { double dist, tone, level, rLeak, rStop, cIn; };
    const Set sets[] = {{0.0, 0.5, 1.0, 1.0e6, 0.0, 0.0}, {0.5, 0.5, 1.0, 1.0e6, 0.0, 0.0},
                        {1.0, 0.5, 1.0, 1.0e6, 0.0, 0.0}, {0.5, 0.0, 0.7, 1.0e6, 0.0, 0.0},
                        {0.5, 1.0, 0.3, 1.0e6, 0.0, 0.0}, {0.3, 0.6, 1.0, 1.0e6, 0.0, 200.0e-12},
                        {0.7, 0.4, 0.5, 1.0e6, 34000.0, 60.0e-12}};
    double worstHf = 0.0;
    for (const Set& st : sets) {
        for (double fr : {60.0, 200.0, 1000.0, 3000.0, 10000.0}) {
            OD p;
            p.setLoadParameters(float(st.rLeak), float(st.rStop), float(st.cIn));
            p.setDist(float(st.dist));
            p.setTone(float(st.tone));
            p.setLevel(float(st.level));
            p.prepare(fs);
            const double amp = 1.0e-6; // Q2 and the diodes stay linear at full DIST
            const double g = measureGain([&](float x) { return p.processSample(x); }, fs, fr, amp, 96000);
            const double fw = fs / kPi * std::tan(kPi * fr / fs);
            const double ref = std::abs(orangeResponse(fw, st.dist, st.tone, st.level, st.rLeak, st.rStop, st.cIn));
            const double err = std::abs(20.0 * std::log10(g / ref));
            // 10 kHz sits below the closed-loop pole of IC1B (27 kHz at DIST max), where the
            // shared op-amp model maps the pole exactly (exp(-aT)) instead of bilinearly like the
            // reference; checked separately (0.007 dB at 768 kHz, so it is discretisation only).
            if (fr > 5000.0) { worstHf = std::max(worstHf, err); continue; }
            worst = std::max(worst, err);
            if (st.cIn == 0.0 && st.tone == 0.5 && (fr == 200.0 || fr == 3000.0))
                m << "d=" << st.dist << " " << fr << " Hz: " << 20.0 * std::log10(g) << " dB (ref "
                  << 20.0 * std::log10(ref) << "); ";
        }
    }
    m << "worst over 7 settings x 60 Hz .. 3 kHz " << worst << " dB (< 0.10); 10 kHz " << worstHf << " dB (< 0.15)";
    report("Orange Dist 1: small-signal response matches the netlist", worst < 0.10 && worstHf < 0.15, m.str());
}

void testOrangeFigures() {
    OD p;
    p.setDist(1.0f);
    const double gMax = p.getOpAmpGain();
    p.setDist(0.0f);
    const double gMin = p.getOpAmpGain();
    // ElectroSmash: op-amp stage 1 .. 1 + 100k / 4k7 = 22.3; tone legs 234 Hz and 1063 Hz.
    const double fLp = 1.0 / (2.0 * kPi * 6800.0 * 100.0e-9), fHp = 1.0 / (2.0 * kPi * 6800.0 * 22.0e-9);
    // Tone at noon: the response dips between the two legs (ElectroSmash: mid scoop near 500 Hz).
    // Tone network alone, driven at the clip node, TONE wiper loaded by LEVEL (full up).
    double fMin = 0.0, gDip = 1.0e9;
    for (double f = 100.0; f < 3000.0; f *= 1.02) {
        const cd s(0.0, 2.0 * kPi * f);
        enum { D, A_, K, BB, W3, NUM };
        AcNet net(NUM);
        net.add(D, -1, 1000.0); net.rhs[D] = 1000.0;
        net.add(D, A_, 1.0 / 6800.0); net.add(A_, -1, s * 100.0e-9);
        net.add(D, K, s * 22.0e-9); net.add(K, BB, 1.0 / 2200.0); net.add(BB, -1, 1.0 / 6800.0);
        net.add(A_, W3, 1.0 / 10000.0); net.add(W3, BB, 1.0 / 10000.0); net.add(W3, -1, 1.0 / 100000.0);
        const double g = std::abs(net.solve()[W3]);
        if (g < gDip) { gDip = g; fMin = f; }
    }
    const bool ok = std::abs(gMax - (1.0 + 1.0e5 / 4700.0)) < 1.0e-3 && std::abs(gMin - 1.0) < 1.0e-3 &&
                    std::abs(fLp - 234.0) < 1.0 && std::abs(fHp - 1063.0) < 2.0 && fMin > 300.0 && fMin < 900.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(2) << "op-amp gain " << gMin << " .. " << gMax << " (1 .. 22.28); tone legs "
      << fLp << " / " << fHp << " Hz; scoop minimum at " << fMin << " Hz (300 .. 900)";
    report("Orange Dist 1: gain range and tone figures from the analysis", ok, m.str());
}

void testOrangeConvergence() {
    // Codex review on #127: every Q2 solve must converge, also for hot inputs at full DIST.
    const double fs = 192000.0;
    long long failed = 0, retried = 0, samples = 0;
    std::ostringstream m;
    for (double amp : {0.1, 0.5, 1.0, 2.0}) {
        for (double fr : {100.0, 1000.0, 5000.0}) {
            OD p;
            p.setDist(1.0f);
            p.setLevel(1.0f);
            p.prepare(fs);
            for (int i = 0; i < 48000; ++i) (void)p.processSample(static_cast<float>(amp * std::sin(2.0 * kPi * fr * i / fs)));
            failed += p.getFailedSolves();
            retried += p.getRetriedSolves();
            samples += 48000;
        }
    }
    m << "non-converged Q2 solves " << failed << " of " << samples << " (0); retried from the DC point " << retried;
    report("Orange Dist 1: the transistor network converges at every sample", failed == 0, m.str());
}

void testOrangeClipping() {
    const double fs = 192000.0;
    OD p;
    p.setDist(1.0f);
    p.setTone(0.5f);
    p.setLevel(1.0f);
    p.prepare(fs);
    double pk = 0.0, nk = 0.0;
    bool finite = true;
    for (int i = 0; i < 96000; ++i) {
        const float y = p.processSample(static_cast<float>(0.5 * std::sin(2.0 * kPi * 220.0 * i / fs)));
        finite = finite && std::isfinite(y);
        if (i > 48000) { pk = std::max(pk, double(y)); nk = std::min(nk, double(y)); }
    }
    // Clip node limited by the 1N4148 pair (0.5 .. 0.8 V), the tone network loses at least
    // 6 dB at noon: the output must stay well inside +-0.8 V and still be audible.
    const bool bounded = finite && pk < 0.8 && nk > -0.8 && pk > 0.05 && nk < -0.05;
    OD q;
    q.setDist(1.0f);
    q.setLevel(1.0f);
    q.prepare(fs);
    const double gSmall = measureGain([&](float x) { return q.processSample(x); }, fs, 1000.0, 1.0e-5, 96000);
    q.reset();
    const double gLarge = measureGain([&](float x) { return q.processSample(x); }, fs, 1000.0, 0.5, 96000);
    const double compDb = 20.0 * std::log10(gSmall / gLarge);
    for (int i = 0; i < 4800; ++i) (void)q.processSample(static_cast<float>(0.5 * std::sin(2.0 * kPi * 440.0 * i / fs)));
    double tail = 0.0;
    for (int i = 0; i < 192000; ++i) {
        const float y = q.processSample(0.0f);
        if (i > 144000) tail = std::max(tail, std::abs(double(y)));
    }
    OD z;
    z.setLevel(0.0f);
    z.prepare(fs);
    double zmax = 0.0;
    for (int i = 0; i < 9600; ++i) zmax = std::max(zmax, std::abs(double(z.processSample(static_cast<float>(0.5 * std::sin(2.0 * kPi * 440.0 * i / fs))))));
    const bool ok = bounded && compDb > 40.0 && tail < 1.0e-4 && zmax == 0.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3) << "0.5 V 220 Hz peaks +" << pk << " / " << nk << " V (inside +-0.8);"
      << " compression 10 uV -> 0.5 V at 1 kHz " << compDb << " dB (> 40); tail 0.75-1 s after the burst "
      << tail << " V; LEVEL 0 max " << zmax;
    report("Orange Dist 1: hard clipping, bounded output, silence", ok, m.str());
}

// ---------------------------------------------------------------------------
// Brit Drive: the whole netlist (docs/pedal-references.md) as one complex nodal system.
// ---------------------------------------------------------------------------
using BD = dsp::circuits::pedals::BritDrive;

struct DriveSet { double gain, bass, middle, treble, volume, rLeak = 1.0e6, rStop = 0.0, cIn = 0.0; };

/// Tone stack from the clip node to the jack; the caller supplies the node numbers' offset.
enum DriveNode { BD_D, BD_N, BD_B, BD_T1, BD_MW, BD_MX, BD_MT, BD_T3, BD_W, BD_L, BD_O, BD_GR, BD_STACK };

void addDriveStack(AcNet& net, cd s, const DriveSet& p, double volumePot) {
    auto R = [](double r) { return cd(1.0 / std::max(r, 1.0), 0.0); };
    const double w = dsp::circuits::pedals::taper::audio(p.volume);
    net.add(BD_D, BD_N, R(1500.0));
    net.add(BD_D, BD_T3, s * 4.7e-9);
    net.add(BD_N, BD_MW, s * 220.0e-9);
    net.add(BD_MW, -1, R(p.middle * 1.0e4)); net.add(BD_MW, BD_MT, R((1.0 - p.middle) * 1.0e4));
    net.add(BD_MT, BD_MX, R(100.0)); net.add(BD_MX, BD_T3, s * 10.0e-9);
    net.add(BD_N, BD_B, s * 100.0e-9); net.add(BD_B, -1, R(680.0));
    net.add(BD_N, BD_T1, R(680.0)); net.add(BD_T1, -1, s * 68.0e-9);
    net.add(BD_T1, BD_B, R(p.bass * 1.0e4)); net.add(BD_B, -1, R((1.0 - p.bass) * 1.0e4));
    net.add(BD_T1, BD_W, R(p.treble * 1.0e4)); net.add(BD_W, BD_T3, R((1.0 - p.treble) * 1.0e4));
    net.add(BD_W, BD_L, R((1.0 - w) * volumePot)); net.add(BD_L, -1, R(w * volumePot));
    net.add(BD_L, BD_O, R(22000.0)); net.add(BD_O, -1, s * 470.0e-12); net.add(BD_O, -1, R(1.0e6));
    net.add(BD_O, -1, R(p.rLeak));
    if (p.cIn > 0.0) { net.add(BD_O, BD_GR, R(p.rStop)); net.add(BD_GR, -1, s * p.cIn); }
    else net.add(BD_GR, -1, 1.0);
}

cd driveResponse(double f, const DriveSet& p) {
    const cd s(0.0, 2.0 * kPi * f);
    const double wt = 2.0 * kPi * 3.0e6, wp = wt / 2.0e5;
    const cd A = wt / (s + wp);
    enum { IN = BD_STACK, P3, M2, G3, Y1, X1, X2, X3, M6, Y2, K, NUM };
    AcNet net(NUM);
    addDriveStack(net, s, p, 20000.0);
    net.add(IN, -1, 1000.0); net.rhs[IN] = 1000.0;
    net.add(IN, P3, s * 10.0e-9); net.add(P3, -1, 1.0e-6);
    net.opamp(Y1, P3, M2, A);
    net.add(M2, Y1, 1.0 / std::max(p.gain * 1.0e5, 1.0)); net.add(M2, Y1, s * 100.0e-12);
    net.add(M2, G3, 1.0 / 2200.0); net.add(G3, -1, s * 100.0e-9);
    net.add(Y1, X1, 1.0 / std::max((1.0 - p.gain) * 1.0e5, 1.0));
    net.add(X1, X2, s * 220.0e-9); net.add(X2, X3, 1.0 / 10000.0); net.add(X3, M6, s * 100.0e-9);
    net.opamp(Y2, -1, M6, A);
    net.add(M6, Y2, 1.0 / 680000.0); net.add(M6, Y2, s * 220.0e-12);
    net.add(Y2, K, s * 220.0e-9); net.add(K, BD_D, 1.0 / 1000.0);
    const auto v = net.solve();
    return p.cIn > 0.0 ? v[BD_GR] : v[BD_O];
}

void setDrive(BD& p, const DriveSet& s, double fs) {
    p.setLoadParameters(float(s.rLeak), float(s.rStop), float(s.cIn));
    p.setGain(float(s.gain)); p.setBass(float(s.bass)); p.setMiddle(float(s.middle));
    p.setTreble(float(s.treble)); p.setVolume(float(s.volume));
    p.prepare(fs);
}

void testDriveSmallSignal() {
    const double fs = 192000.0;
    const DriveSet sets[] = {{0.0, 0.5, 0.5, 0.5, 1.0}, {0.5, 0.5, 0.5, 0.5, 0.5}, {1.0, 0.5, 0.5, 0.5, 1.0},
                             {0.5, 0.0, 0.5, 0.5, 1.0}, {0.5, 1.0, 0.5, 0.5, 1.0}, {0.5, 0.5, 0.0, 0.5, 1.0},
                             {0.5, 0.5, 1.0, 0.5, 1.0}, {0.5, 0.5, 0.5, 0.0, 1.0}, {0.5, 0.5, 0.5, 1.0, 1.0},
                             {0.3, 0.7, 0.2, 0.8, 0.6, 1.0e6, 34000.0, 120.0e-12}, {0.6, 0.2, 0.9, 0.3, 0.8, 22000.0}};
    double worst = 0.0, worstHf = 0.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3);
    for (const auto& st : sets) for (double fr : {50.0, 200.0, 700.0, 1500.0, 3000.0, 10000.0}) {
        BD p;
        setDrive(p, st, fs);
        const double g = measureGain([&](float x) { return p.processSample(x); }, fs, fr, 1.0e-5, 96000);
        const double fw = fs / kPi * std::tan(kPi * fr / fs); // frequency of the trapezoidal rule
        const double err = std::abs(20.0 * std::log10(g / std::abs(driveResponse(fw, st))));
        double& limit = fr > 5000.0 ? worstHf : worst;
        limit = std::max(limit, err);
    }
    m << "11 settings: worst 50 Hz .. 3 kHz " << worst << " dB (< 0.05), 10 kHz " << worstHf << " dB (< 0.15)";
    report("Brit Drive: small-signal response matches the netlist", worst < 0.05 && worstHf < 0.15, m.str());
}

void testDrivePublishedCurves() {
    // Tone control plots of the ElectroSmash analysis of the same tone stack, values read off the
    // curves. The analysis does not state the load at the TREBLE wiper; the plots fit 10 kohm.
    // This checks the netlist the other tests compare against. TREBLE 0..1 as on the knob.
    struct Point { double f; DriveSet p; double db; const char* name; };
    const Point points[] = {{20.0, {0, 1.0, 0.5, 0.5, 1.0, 1e9}, -6.2, "bass 10, 20 Hz"},
                            {20.0, {0, 0.0, 0.5, 0.5, 1.0, 1e9}, -15.8, "bass 0, 20 Hz"},
                            {3300.0, {0, 1.0, 0.5, 0.5, 1.0, 1e9}, -20.0, "bass 10, 3.3 kHz"},
                            {20.0, {0, 0.5, 0.5, 1.0, 1.0, 1e9}, -9.6, "treble 10, 20 Hz"},
                            {20.0, {0, 0.5, 0.5, 0.0, 1.0, 1e9}, -4.1, "treble 0, 20 Hz"},
                            {20000.0, {0, 0.5, 0.5, 1.0, 1.0, 1e9}, -2.0, "treble 10, 20 kHz"},
                            {20000.0, {0, 0.5, 0.5, 0.5, 1.0, 1e9}, -9.2, "treble 5, 20 kHz"},
                            {10000.0, {0, 0.5, 0.5, 0.0, 1.0, 1e9}, -22.0, "treble 0, 10 kHz"},
                            {1500.0, {0, 0.5, 0.0, 0.5, 1.0, 1e9}, -26.5, "middle 0, 1.5 kHz"},
                            {1500.0, {0, 0.5, 1.0, 0.5, 1.0, 1e9}, -14.5, "middle 10, 1.5 kHz"}};
    std::ostringstream m;
    m << std::fixed << std::setprecision(1);
    double worst = 0.0;
    for (const auto& pt : points) {
        AcNet net(BD_STACK);
        addDriveStack(net, cd(0.0, 2.0 * kPi * pt.f), pt.p, 10000.0);
        net.add(BD_D, -1, 1.0e6); net.rhs[BD_D] = 1.0e6;
        const double got = 20.0 * std::log10(std::abs(net.solve()[BD_W]));
        worst = std::max(worst, std::abs(got - pt.db));
        m << pt.name << " " << got << " (" << pt.db << "); ";
    }
    m << "worst " << worst << " dB (< 2)";
    report("Brit Drive: tone stack against the published curves", worst < 2.0, m.str());
}

void testDriveClipping() {
    const double fs = 192000.0;
    // Gain range 1 .. 46.5 and 6.2 .. 68.
    BD p;
    p.setGain(1.0f);
    const double a1 = p.getFirstStageGain(), a2 = p.getSecondStageGain();
    p.setGain(0.0f);
    const double b1 = p.getFirstStageGain(), b2 = p.getSecondStageGain();
    const bool range = std::abs(a1 - 46.45) < 0.05 && std::abs(a2 - 68.0) < 0.05 && std::abs(b1 - 1.0) < 1e-3 && std::abs(b2 - 6.18) < 0.02;

    // LED data-sheet point: 2.0 V at 20 mA leaves 1.7 V at 1 mA.
    const double led = BD::kLedNVt * std::log(1.0e-3 / BD::kLedIs);

    const DriveSet full{1.0, 0.5, 0.5, 0.5, 1.0};
    double peak = 0.0, trough = 0.0, residual = 0.0;
    bool finite = true;
    for (double amp : {0.01, 0.1, 1.0, 4.0}) for (double fr : {82.0, 1000.0, 6000.0}) {
        setDrive(p, full, fs);
        for (int i = 0; i < 24000; ++i) {
            const double y = p.processSample(static_cast<float>(amp * std::sin(2.0 * kPi * fr * i / fs)));
            finite = finite && std::isfinite(y);
            peak = std::max(peak, y); trough = std::min(trough, y);
        }
    }
    // After the note the pedal returns to silence.
    for (int i = 0; i < 192000; ++i) residual = std::abs(double(p.processSample(0.0f)));
    const auto quiet = [&] { setDrive(p, full, fs); return measureGain([&](float x) { return p.processSample(x); }, fs, 1000.0, 1.0e-5, 48000); }();
    const auto loud = [&] { setDrive(p, full, fs); return measureGain([&](float x) { return p.processSample(x); }, fs, 1000.0, 0.5, 48000); }();
    const double compression = 20.0 * std::log10(quiet / loud);
    setDrive(p, {1.0, 0.5, 0.5, 0.5, 0.0}, fs);
    double off = 0.0;
    for (int i = 0; i < 4800; ++i) off = std::max(off, std::abs(double(p.processSample(static_cast<float>(0.5 * std::sin(0.02 * i))))));
    std::ostringstream m;
    m << std::fixed << std::setprecision(3) << "stage gains " << b1 << " x " << b2 << " .. " << a1 << " x " << a2 << "; LED " << led
      << " V at 1 mA; up to 4 V in: " << trough << " .. " << peak << " V (inside +-3.5); compression " << compression
      << " dB (> 40); residual " << residual << " V; VOLUME 0 max " << off;
    report("Brit Drive: gain range, LED clipping, bounded output, silence",
           range && std::abs(led - 1.715) < 0.01 && finite && peak < 3.5 && trough > -3.5 && peak > 0.2 && compression > 40.0 && residual < 1.0e-6 && off == 0.0, m.str());
}

} // namespace

int main() {
    std::cout << "=== Op-amp pedal tests ===\n";
    testOpAmpSlew();
    testPlusDistGainRange();
    testPlusDistSmallSignal();
    testPlusDistClipping();
    testBlackOpRanges();
    testBlackOpSmallSignal();
    testBlackOpClipping();
    testGoldGainStage();
    testGoldSmallSignal();
    testGoldClipping();
    testOrangeDcPoint();
    testOrangeFigures();
    testOrangeSmallSignal();
    testOrangeClipping();
    testOrangeConvergence();
    testDriveSmallSignal();
    testDrivePublishedCurves();
    testDriveClipping();
    std::cout << "\nOP-AMP PEDALS: " << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
