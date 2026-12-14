// Op-amp pedals: the dominant-pole op-amp macro-model and the pedals built on it.
// Every gate compares against an independent derivation (closed-form frequency
// response of the same netlist, data-sheet slew rate), never against the model itself.
#include "dsp/circuits/pedals/OpAmpStage.h"
#include "dsp/circuits/pedals/PlusDist.h"
#include "dsp/circuits/pedals/BlackOpDist.h"
#include "dsp/circuits/pedals/PotTaper.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>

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
    std::cout << "\nOP-AMP PEDALS: " << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
