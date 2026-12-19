// Verification of the AB763 Deluxe Reverb Normal channel (#30), V5 tremolo (#31) and the
// original 4AB3C1B spring reverb (#32). Sources and model boundaries:
// docs/ab763-component-map.md.
#include "dsp/circuits/AB763Amplifier.h"
#include "dsp/circuits/RigManager.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace dsp::circuits;

namespace {
int failures = 0;
void check(bool ok, const std::string& label, const std::string& detail = "") {
    std::cout << (ok ? "PASS " : "FAIL ") << label;
    if (!detail.empty()) std::cout << "  [" << detail << "]";
    std::cout << "\n";
    failures += ok ? 0 : 1;
}
std::string fmt(double v, int prec = 3) {
    char b[64];
    std::snprintf(b, sizeof b, "%.*f", prec, v);
    return b;
}
constexpr double kRate = 192000.0;
constexpr double kPi = std::numbers::pi;
double db(double x) { return 20.0 * std::log10(std::max(x, 1e-30)); }

// Amplitude of frequency f at the PI grid (modular preamp, 1M PI grid leak), after settling.
double toneAtPI(preamps::BlackfacePreamp& pre, double f, double amp, double settle = 0.3, double meas = 0.2) {
    const int n0 = static_cast<int>(kRate * settle), n1 = static_cast<int>(kRate * meas);
    for (int k = 0; k < n0; ++k) (void)pre.processSample(static_cast<float>(amp * std::sin(2 * kPi * f * k / kRate)));
    double re = 0, im = 0;
    for (int k = n0; k < n0 + n1; ++k) {
        const double y = pre.processSample(static_cast<float>(amp * std::sin(2 * kPi * f * k / kRate)));
        re += y * std::cos(2 * kPi * f * k / kRate);
        im += y * std::sin(2 * kPi * f * k / kRate);
    }
    return 2.0 * std::hypot(re, im) / n1;
}

std::unique_ptr<preamps::BlackfacePreamp> makePre(int channel, float vibVol, float normVol) {
    auto p = std::make_unique<preamps::BlackfacePreamp>();
    p->prepare(kRate);
    p->setInputChannel(channel);
    p->setVolume(vibVol);
    p->setNormalVolume(normVol);
    p->setReverb(0.0f);
    p->reset();
    return p;
}

// ---------------------------------------------------------------------------
void testNormalChannel() {
    std::cout << "--- Normal channel (#30) ---\n";
    const double vin = 0.01;
    const double vib = toneAtPI(*makePre(0, 0.5f, 0.5f), 440.0, vin);
    const double nor = toneAtPI(*makePre(1, 0.5f, 0.5f), 440.0, vin);
    check(nor > 10 * vin && std::abs(db(nor / vib)) < 12.0,
          "Normal Input 1 reaches the PI grid with gain of the same order as Vibrato",
          "440 Hz, 10 mV in: Normal " + fmt(nor, 4) + " V, Vibrato " + fmt(vib, 4) + " V (" + fmt(db(nor / vib), 1) + " dB)");
    const double nor2 = toneAtPI(*makePre(4, 0.5f, 0.5f), 440.0, vin);
    check(std::abs(db(nor2 / nor) + 6.02) < 0.2, "Normal Input 2 is the 68k/68k divider (-6 dB)", fmt(db(nor2 / nor), 2) + " dB");
    const double off = toneAtPI(*makePre(1, 0.5f, 0.0f), 440.0, vin);
    check(db(off / nor) < -60.0, "Normal VOLUME 0 mutes the Normal channel", fmt(db(off / nor), 1) + " dB");
    const double vibOnlyNorm = toneAtPI(*makePre(0, 0.0f, 0.5f), 440.0, vin);
    check(db(vibOnlyNorm / vib) < -60.0, "Vibrato input does not reach the PI through the Normal channel",
          fmt(db(vibOnlyNorm / vib), 1) + " dB");
    const double both = toneAtPI(*makePre(2, 0.5f, 0.5f), 440.0, vin);
    // Normal (V1a, V1b) and Vibrato (V2a, V2b, V4b) reach the mixing resistors with opposite
    // polarity: a Y cable into both channels partly cancels (known blackface reverb-amp trait).
    check(both > 0.0 && both < std::max(nor, vib), "Y cable feeds both channels, in opposite polarity (partial cancellation)",
          fmt(both, 4) + " V vs Normal " + fmt(nor, 4) + " / Vibrato " + fmt(vib, 4) + " V");
    auto bright = makePre(1, 0.5f, 0.5f); bright->setNormalTreble(1.0f);
    auto dark = makePre(1, 0.5f, 0.5f); dark->setNormalTreble(0.0f);
    const double tb = toneAtPI(*bright, 3000.0, vin), td = toneAtPI(*dark, 3000.0, vin);
    check(db(tb / td) > 6.0, "Normal TREBLE acts on the Normal channel (3 kHz)", fmt(db(tb / td), 1) + " dB");
    auto vibT = makePre(1, 0.5f, 0.5f);
    const double before = toneAtPI(*vibT, 3000.0, vin);
    vibT->setTreble(0.0f);
    const double after = toneAtPI(*vibT, 3000.0, vin);
    check(std::abs(db(after / before)) < 0.1, "Vibrato TREBLE does not act on the Normal channel", fmt(db(after / before), 3) + " dB");
    auto idle = makePre(0, 0.5f, 0.5f);
    check(std::abs(idle->getInputStage().getDCAnodeCurrent() * 2 + idle->getCoupledSystem().getSupplyCurrent() - idle->getSupplyCurrent()) < 2e-6,
          "Node D current counts V1a and V2a from their solved stages", fmt(idle->getSupplyCurrent() * 1e3, 3) + " mA");
}

// ---------------------------------------------------------------------------
struct TremResult { double freq = 0, depthDb = 0; };
TremResult measureTremolo(float speed, float intensity, bool on, double seconds = 4.0) {
    auto pre = makePre(0, 0.5f, 0.0f);
    pre->setTremolo(speed, intensity, on);
    const double f = 1000.0, vin = 0.01;
    const int win = static_cast<int>(kRate / f) * 8;   // 8 periods
    std::vector<double> env;
    double acc = 0; int cnt = 0;
    const int n = static_cast<int>(kRate * seconds);
    for (int k = 0; k < n; ++k) {
        const double y = pre->processSample(static_cast<float>(vin * std::sin(2 * kPi * f * k / kRate)));
        acc += y * y; ++cnt;
        if (cnt == win) { env.push_back(std::sqrt(acc / cnt)); acc = 0; cnt = 0; }
    }
    // Analyse the last 2.5 s (startup of the oscillator excluded).
    const size_t start = env.size() - static_cast<size_t>(2.5 * kRate / win);
    double lo = 1e9, hi = 0, mean = 0;
    for (size_t i = start; i < env.size(); ++i) { lo = std::min(lo, env[i]); hi = std::max(hi, env[i]); mean += env[i]; }
    mean /= static_cast<double>(env.size() - start);
    int crossings = 0; size_t first = 0, last = 0;
    for (size_t i = start + 1; i < env.size(); ++i)
        if (env[i - 1] < mean && env[i] >= mean) { if (crossings == 0) first = i; last = i; ++crossings; }
    TremResult r;
    r.depthDb = db(hi / lo);
    if (crossings > 1) r.freq = (crossings - 1) / ((last - first) * win / kRate);
    return r;
}

void testTremolo() {
    std::cout << "--- Tremolo V5 (#31) ---\n";
    const auto off = measureTremolo(0.5f, 1.0f, false);
    check(off.depthDb < 0.2, "Footswitch open (-55 V on the oscillator grid): no modulation", fmt(off.depthDb, 3) + " dB");
    const auto mid = measureTremolo(0.5f, 1.0f, true);
    check(mid.depthDb > 6.0 && mid.freq > 2.0 && mid.freq < 15.0,
          "Footswitch closed: the circuit oscillates and the LDR modulates node X",
          fmt(mid.freq, 2) + " Hz, depth " + fmt(mid.depthDb, 1) + " dB");
    const auto slow = measureTremolo(0.0f, 1.0f, true), fast = measureTremolo(1.0f, 1.0f, true);
    check(slow.freq < mid.freq && mid.freq < fast.freq, "SPEED raises the frequency monotonically",
          fmt(slow.freq, 2) + " / " + fmt(mid.freq, 2) + " / " + fmt(fast.freq, 2) + " Hz");
    const auto none = measureTremolo(0.5f, 0.0f, true);
    check(none.depthDb < 0.5, "INTENSITY 0: LDR shorted by the pot, no modulation", fmt(none.depthDb, 3) + " dB");
    const auto half = measureTremolo(0.5f, 0.5f, true);
    check(half.depthDb > 1.0 && half.depthDb < mid.depthDb, "INTENSITY 5 lies between 0 and 10", fmt(half.depthDb, 2) + " dB");

    preamps::AB763Tremolo t;
    t.prepare(kRate);
    t.reset();
    check(std::abs(t.getOscillatorGrid() - preamps::AB763Tremolo::kBiasTap) < 0.5 && t.getOscillatorCathode() < 0.01,
          "Open footswitch: oscillator grid at the -55 V tap, V5a cut off",
          "grid " + fmt(t.getOscillatorGrid(), 2) + " V, cathode " + fmt(t.getOscillatorCathode(), 4) + " V");
}

// ---------------------------------------------------------------------------
void testTank() {
    std::cout << "--- Spring tank 4AB3C1B (#32) ---\n";
    reverb::SpringTank4AB3C1B tank;
    const double fs = 48000.0;
    tank.prepare(fs);
    // 28 mA RMS band noise around 1 kHz -> 6.5 mV typical (Accutronics output B).
    std::mt19937 rng(7);
    std::normal_distribution<double> nd;
    const int n = static_cast<int>(fs * 10);
    std::vector<double> x(n);
    double b1 = 0, b2 = 0, y1 = 0, y2 = 0;
    const double w0 = 2 * kPi * 1000.0 / fs, al = std::sin(w0) / (2 * 1.4), a0 = 1 + al;
    for (int i = 0; i < n; ++i) {
        const double in = nd(rng);
        const double y = (al * in - al * b2) / a0 - (-2 * std::cos(w0) / a0) * y1 - ((1 - al) / a0) * y2;
        b2 = b1; b1 = in; y2 = y1; y1 = y; x[i] = y;
    }
    double xs = 0; for (double v : x) xs += v * v;
    const double k = 0.028 / std::sqrt(xs / n);
    double s = 0; int c = 0;
    for (int i = 0; i < n; ++i) { const float y = tank.process(static_cast<float>(x[i] * k)); if (i > n / 2) { s += y * y; ++c; } }
    const double out = std::sqrt(s / c);
    check(std::abs(db(out / 0.0065)) < 1.5, "Tank output at rated 28 mA drive matches Accutronics typical 6.5 mV",
          fmt(out * 1e3, 2) + " mV (" + fmt(db(out / 0.0065), 2) + " dB)");

    tank.reset();
    std::vector<double> e(60, 0.0);
    for (int i = 0; i < static_cast<int>(fs * 6); ++i) { const float y = tank.process(i == 0 ? 1.0f : 0.0f); e[i / 4800] += y * y; }
    const double slope = (10 * std::log10(e[25] / e[5])) / 2.0;   // dB per second, 0.5 s .. 2.5 s
    const double t60 = -60.0 / slope;
    check(t60 > 2.75 && t60 < 4.0, "Broadband decay within Accutronics 'long' (2.75-4.0 s)", "T60 " + fmt(t60, 2) + " s");
    double firstArrival = 0; {
        tank.reset();
        for (int i = 0; i < static_cast<int>(fs * 0.05); ++i) {
            const float y = tank.process(i == 0 ? 1.0f : 0.0f);
            if (firstArrival == 0 && std::abs(y) > 1e-4 * tank.getScale()) firstArrival = i / fs;
        }
    }
    {   // reset() must remove every trace of earlier audio (incl. the cached line outputs).
        for (int i = 0; i < static_cast<int>(fs * 0.5); ++i) (void)tank.process(static_cast<float>(0.1 * std::sin(2 * kPi * 500.0 * i / fs)));
        tank.reset();
        double peak = 0;
        for (int i = 0; i < static_cast<int>(fs * 0.5); ++i) peak = std::max(peak, static_cast<double>(std::abs(tank.process(0.0f))));
        check(peak == 0.0, "reset() clears the tank completely", fmt(peak * 1e6, 3) + " uV after reset");
    }
    check(firstArrival > 0.025 && firstArrival < 0.034, "First arrival after the shorter spring's delay (33 ms)",
          fmt(firstArrival * 1e3, 1) + " ms");
}

// Wet tail at the PI grid after a burst, with the REVERB pot and pedal set as given.
double tailEnergy(float reverb, bool pedalOn) {
    auto pre = makePre(0, 0.5f, 0.0f);
    pre->setReverb(reverb);
    pre->setReverbFootswitch(pedalOn);
    const int burst = static_cast<int>(kRate * 0.2), tail = static_cast<int>(kRate * 0.8);
    for (int k = 0; k < burst; ++k) (void)pre->processSample(static_cast<float>(0.05 * std::sin(2 * kPi * 440.0 * k / kRate)));
    for (int k = 0; k < static_cast<int>(kRate * 0.05); ++k) (void)pre->processSample(0.0f);   // dry decays first
    double e = 0;
    for (int k = 0; k < tail; ++k) { const double y = pre->processSample(0.0f); e += y * y; }
    return e / tail;
}

void testReverbInAmp() {
    std::cout << "--- Reverb in the coupled network (#32) ---\n";
    const double full = tailEnergy(1.0f, true), half = tailEnergy(0.5f, true), zero = tailEnergy(0.0f, true), pedal = tailEnergy(1.0f, false);
    check(10 * std::log10(full / zero) > 20.0, "REVERB 10 vs 0: wet tail at the PI grid", fmt(10 * std::log10(full / zero), 1) + " dB");
    check(half > zero && half < full, "REVERB 5 lies between 0 and 10", fmt(10 * std::log10(half / zero), 1) + " dB over REVERB 0");
    check(10 * std::log10(full / pedal) > 20.0, "Reverb pedal closed grounds the recovery grid", fmt(10 * std::log10(full / pedal), 1) + " dB");

    // Wet/dry at REVERB 10 for a 440 Hz guitar-level tone (plausibility, Deluxe is very wet at 10).
    auto pre = makePre(0, 0.5f, 0.0f);
    pre->setReverb(1.0f);
    double tankPeak = 0, coilRms = 0; int c = 0;
    for (int k = 0; k < static_cast<int>(kRate * 0.5); ++k) {
        (void)pre->processSample(static_cast<float>(0.07 * std::sin(2 * kPi * 440.0 * k / kRate)));
        if (k > kRate * 0.25) { tankPeak = std::max(tankPeak, std::abs(pre->getTankOutputVoltage()));
            const double i = pre->getCoupledSystem().getTankDriveCurrent(); coilRms += i * i; ++c; }
    }
    coilRms = std::sqrt(coilRms / c);
    check(std::isfinite(tankPeak) && tankPeak < 0.5, "Tank output stays at transducer level (driver into the 8 Ohm coil)",
          "coil " + fmt(coilRms * 1e3, 1) + " mA RMS, tank out " + fmt(tankPeak * 1e3, 2) + " mV peak");
}

// ---------------------------------------------------------------------------
// Hard picked notes through a pedal drive the 12AT7 from cut-off into saturation within a sample.
// Node B (6V6 screens) feeds it through 1.5k: it can never draw amperes, its cathode (2.2k || 25u
// to ground) never goes below ground, and the output stage keeps its screen voltage.
void testReverbDriverFullDrive() {
    std::cout << "--- Reverb driver at full drive ---\n";
    preamps::BlackfacePreamp pre;
    pre.prepare(kRate);
    pre.setVolume(1.0f);
    pre.setTreble(0.6f);
    pre.setReverb(0.0f);
    AB763Amplifier amp;
    amp.prepare(kRate);
    amp.reset(pre);
    const unsigned f0 = amp.getFailures();
    const unsigned p0 = pre.getCoupledSystem().getFailures();
    double peak = 0, driver = 0, vkMin = 1e9, screenMin = 1e9, low = 0;
    unsigned seed = 1;
    for (int k = 0; k < static_cast<int>(kRate * 2.0); ++k) {
        const double t = k / kRate, tn = std::fmod(t, 0.25);
        seed = seed * 1664525u + 1013904223u;
        low += 0.2 * ((seed >> 8) / 8388608.0 - 1.0 - low);             // pick noise up to about 6 kHz
        const double x = std::exp(-6.0 * tn) * std::sin(2 * kPi * 220.0 * (1.0 + std::floor(std::fmod(t, 1.0) / 0.25)) * t) + 2.0 * std::exp(-40.0 * tn) * low;
        const double y = amp.processSample(static_cast<float>(4.0 * std::tanh(8.0 * x)), 0.0f, pre);
        peak = std::max(peak, std::abs(y));
        driver = std::max(driver, pre.getDriverSupplyCurrent());
        vkMin = std::min(vkMin, static_cast<double>(pre.getCoupledSystem().getDefaultDriverStage().getCathodeVoltage()));
        screenMin = std::min(screenMin, amp.getSupply().getRails().screen);
    }
    check(driver < 0.28, "Reverb driver stays below the short-circuit current of its 1.5k", "peak " + fmt(driver * 1e3, 1) + " mA");
    check(vkMin > 0.0, "Reverb driver cathode stays above ground", "min " + fmt(vkMin, 2) + " V");
    check(screenMin > 300.0, "6V6 screens keep their supply", "min " + fmt(screenMin, 1) + " V");
    const unsigned pf = pre.getCoupledSystem().getFailures() - p0;
    check(pf == 0, "Preamp converges on every sample", std::to_string(pf) + " failures");
    check(amp.getFailures() == f0 && peak < 60.0, "Output stage converges on every sample", std::to_string(amp.getFailures() - f0) + " failures, peak " + fmt(peak, 1) + " V");
}

// ---------------------------------------------------------------------------
// The same notes after a different idle time (both a whole number of mains periods) must give the
// same output: the amp has no other memory. V2b is driven from cut-off until its plate meets its
// cathode, where an unfinished preamp solve makes every run come out differently.
void testFullDriveIsReproducible() {
    std::cout << "--- Full drive is reproducible ---\n";
    auto run = [](double idleSeconds) {
        preamps::BlackfacePreamp pre;
        pre.prepare(kRate);
        pre.setVolume(1.0f);
        pre.setTreble(1.0f);
        pre.setReverb(0.0f);
        AB763Amplifier amp;
        amp.prepare(kRate);
        amp.reset(pre);
        for (int k = 0; k < static_cast<int>(kRate * idleSeconds); ++k) (void)amp.processSample(0.0f, 0.0f, pre);
        std::vector<double> y(static_cast<std::size_t>(kRate));
        for (std::size_t k = 0; k < y.size(); ++k) {
            const double t = k / kRate, tn = std::fmod(t, 0.25);
            const double x = std::exp(-6.0 * tn) * (std::sin(2 * kPi * 196.0 * t) + 0.6 * std::sin(2 * kPi * 1244.5 * t));
            y[k] = amp.processSample(static_cast<float>(4.0 * std::tanh(8.0 * x)), 0.0f, pre);
        }
        return y;
    };
    const auto a = run(2.0), b = run(3.0);
    double d = 0, s = 0;
    for (std::size_t k = 0; k < a.size(); ++k) { d += (a[k] - b[k]) * (a[k] - b[k]); s += a[k] * a[k]; }
    const double db = 10.0 * std::log10(d / s + 1e-30);
    check(db < -60.0, "Same notes, same output", "difference " + fmt(db, 1) + " dB");
}

// ---------------------------------------------------------------------------
void testCompleteAmpWithTank() {
    std::cout << "--- Complete amp with tank and tremolo running ---\n";
    preamps::BlackfacePreamp pre;
    pre.prepare(kRate);
    pre.setVolume(0.6f);
    pre.setReverb(0.5f);
    pre.setTremolo(0.5f, 0.7f, true);
    AB763Amplifier amp;
    amp.prepare(kRate);
    amp.reset(pre);
    const unsigned f0 = amp.getFailures();
    double peak = 0;
    for (int k = 0; k < static_cast<int>(kRate * 0.5); ++k)
        peak = std::max(peak, static_cast<double>(std::abs(amp.processSample(static_cast<float>(1.0 * std::sin(2 * kPi * 110.0 * k / kRate)), 0.0f, pre))));
    check(amp.getFailures() == f0 && std::isfinite(peak), "Full drive with tank and tremolo: every sample converged",
          std::to_string(amp.getFailures() - f0) + " failures, peak " + fmt(peak, 2) + " V");
    for (int k = 0; k < static_cast<int>(kRate * 1.5); ++k) (void)amp.processSample(0.0f, 0.0f, pre);
    // Period-2 residue: fourth difference / 16 (gain 1 at Nyquist, 7e-4 at 5 kHz, ~1e-12 at
    // 200 Hz), so the spring tail below 5 kHz does not mask or fake a Nyquist limit cycle.
    double nyq = 0, h[5] = {0, 0, 0, 0, 0};
    for (int k = 0; k < 2048; ++k) {
        for (int j = 4; j > 0; --j) h[j] = h[j - 1];
        h[0] = amp.processSample(0.0f, 0.0f, pre);
        if (k >= 4) nyq = std::max(nyq, std::abs(h[0] - 4 * h[1] + 6 * h[2] - 4 * h[3] + h[4]) / 16.0);
    }
    check(nyq < 1e-5, "No period-2 (Nyquist) residue with tank and tremolo running", fmt(nyq * 1e6, 3) + " uV (gate 10 uV as in ab763_tests)");
}

void testRigManager() {
    std::cout << "--- RigManager / plugin routing ---\n";
    auto rig = std::make_unique<RigManager>();
    rig->setOversamplingEnabled(true);
    rig->prepare(48000.0, 128);
    rig->setRigPreset(RigPreset::Blackface65);
    rig->setReverbMix(0.7f);
    rig->setTremolo(0.6f, 0.8f, true);
    rig->setInputChannel(1);
    rig->setNormalVolume(0.6f);
    check(std::abs(rig->getBlackfacePreamp().getReverb() - 0.7f) < 1e-6, "REVERB knob drives the AB763 reverb pot");
    check(rig->getBlackfacePreamp().getInputChannel() == 1, "Input jack choice reaches the AB763 preamp");
    std::vector<float> in(128), l(128), r(128);
    bool finite = true; double peak = 0; long n = 0;
    for (int b = 0; b < static_cast<int>(48000 * 2 / 128); ++b) {
        for (auto& v : in) { v = static_cast<float>(0.4 * std::sin(2 * kPi * 196.0 * n / 48000.0) * std::exp(-3.0 * std::fmod(n / 48000.0, 0.5))); ++n; }
        rig->processBlockStereo(in.data(), l.data(), r.data(), 128);
        for (int i = 0; i < 128; ++i) { finite = finite && std::isfinite(l[i]); peak = std::max(peak, static_cast<double>(std::abs(l[i]))); }
    }
    check(finite && peak > 1e-3, "Normal channel + tremolo + reverb render finite audio at 48k/128 with 4x OS", "peak " + fmt(peak, 4));
    check(rig->getAB763Amplifier().getFailures() == 0, "No unconverged samples", std::to_string(rig->getAB763Amplifier().getFailures()));

    // The spring tail is part of the amp: the input-driven output gate must let it ring out.
    auto tail = [&](float reverb) {
        auto fresh = std::make_unique<RigManager>();
        fresh->setOversamplingEnabled(true);
        fresh->prepare(48000.0, 128);
        fresh->setRigPreset(RigPreset::Blackface65);
        fresh->setReverbMix(reverb);
        std::vector<float> x(128), a(128), b(128);
        long m = 0;
        double e = 0;
        for (int blk = 0; blk < 375 * 2; ++blk) {   // 0.5 s note, then 1.5 s silence
            for (auto& v : x) { v = m < 24000 ? static_cast<float>(0.3 * std::sin(2 * kPi * 330.0 * m / 48000.0)) : 0.0f; ++m; }
            fresh->processBlockStereo(x.data(), a.data(), b.data(), 128);
            if (m > 48000 && m <= 72000) for (float v : a) e += static_cast<double>(v) * v;   // 0.5-1.0 s after the note
        }
        return e;
    };
    const double wet = tail(0.8f), dry = tail(0.0f);
    check(10 * std::log10(wet / std::max(dry, 1e-30)) > 20.0, "Spring tail rings through the output gate after the note stops",
          "0.5-1.0 s after note: REVERB 8 vs 0 " + fmt(10 * std::log10(wet / std::max(dry, 1e-30)), 1) + " dB");

    // Rough CPU cost of the added parts (bench_cpu_models is the gate).
    auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < 375; ++b) rig->processBlockStereo(in.data(), l.data(), r.data(), 128);
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 375;
    std::cout << "INFO  AB763 complete path, all features on: " << fmt(us, 1) << " us per 128-sample block (deadline 2667 us)\n";
}

// The coupled V1b/V2b/V4/V3 network on its own (48 kHz): the 3.3M || 10pF dry branch and the
// V3 reverb driver grid on the send node.
void testCoupledNetwork() {
    constexpr double sr = 48000.0;
    preamps::AB763CoupledSystem net;
    net.prepare(sr);

    // Dry branch: 3.3M || 10pF lifts the highs at the PI grid (+2..+9 dB at 10 kHz vs 1 kHz).
    auto peakAt = [&](double f) {
        net.reset();
        float peak = 0.0f;
        for (int i = 0; i < 7200; ++i) {
            const float in = static_cast<float>(0.05 * std::sin(2.0 * kPi * f * i / sr));
            const float out = net.processSample(0.0f, in, 0.0f).vPI;
            if (i >= 2400) peak = std::max(peak, std::abs(out));
        }
        return peak;
    };
    const double boost = db(peakAt(10000.0) / peakAt(1000.0));
    check(boost >= 2.0 && boost <= 9.0, "Dry branch 3.3M || 10pF lifts 10 kHz", fmt(boost, 2) + " dB");

    // Small signal: V3 grid follows the send node 1:1 (no grid stopper).
    net.reset();
    double maxRatioError = 0.0, peakSend = 0.0;
    for (int i = 0; i < 4800; ++i) {
        const float in = static_cast<float>(0.10 * std::sin(2.0 * kPi * 1000.0 * i / sr));
        const float vSend = net.processSample(0.0f, in, 0.0f).vSend;
        const float vGrid = net.getDefaultDriverStage().getGridVoltage();
        peakSend = std::max(peakSend, static_cast<double>(std::abs(vSend)));
        if (std::abs(vSend) > 1.0e-4f) maxRatioError = std::max(maxRatioError, static_cast<double>(std::abs(vGrid / vSend - 1.0f)));
    }
    check(maxRatioError < 1.0e-5 && peakSend > 0.01, "V3 grid follows the send node",
          "ratio error " + fmt(maxRatioError, 7) + ", peak send " + fmt(peakSend) + " V");

    // Large signal: V3 grid conducts into the send node, solved together with it (KCL).
    net.reset();
    double maxKcl = 0.0, maxGridError = 0.0, peakIg = 0.0, peakSendLarge = 0.0;
    for (int i = 0; i < 4800; ++i) {
        const float in = static_cast<float>(2.0 * std::sin(2.0 * kPi * 250.0 * i / sr));
        const double hs = net.getIhistCsend(), h20 = net.getIhistC20n(), hd = net.getIhistCdry();
        const float vSend = net.processSample(0.0f, in, 0.0f).vSend;
        const auto& v3 = net.getDefaultDriverStage();
        const double ig = v3.getGridCurrent();
        const double s = net.getVs();
        const double d = net.getAD2P2() * (net.getVp2() - net.getDCPlateVoltage()) + net.getAD2S() * s
                       + net.getAD2G() * net.getVg() + (-h20 + hs + hd) / net.getGD2();
        const double capCurrent = net.getGCsend() * (d - s) - hs;
        maxKcl = std::max(maxKcl, std::abs(-capCurrent + s / 1e6 + ig));
        maxGridError = std::max(maxGridError, std::abs(s - v3.getCathodeVoltage() - v3.getVgk()));
        peakIg = std::max(peakIg, ig);
        peakSendLarge = std::max(peakSendLarge, static_cast<double>(vSend));
    }
    check(peakIg > 1.0e-5 && peakSendLarge > 5.9 && maxKcl < 1e-7 && maxGridError < 1e-5,
          "V3 grid conduction solved with the send node",
          "peak send " + fmt(peakSendLarge) + " V, peak Ig " + fmt(peakIg * 1e3) + " mA, KCL " + fmt(maxKcl * 1e9, 3) + " nA, grid " + fmt(maxGridError * 1e6, 3) + " uV");
}
} // namespace

int main() {
    std::cout << "=== AB763 Normal channel, tremolo and spring reverb (#30-#32) ===\n";
    testNormalChannel();
    testTremolo();
    testTank();
    testReverbInAmp();
    testReverbDriverFullDrive();
    testFullDriveIsReproducible();
    testCompleteAmpWithTank();
    testRigManager();
    testCoupledNetwork();
    std::cout << (failures == 0 ? "ALL PASS\n" : "FAILURES: " + std::to_string(failures) + "\n");
    return failures == 0 ? 0 : 1;
}
