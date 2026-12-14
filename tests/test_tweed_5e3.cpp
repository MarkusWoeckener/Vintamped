// Tweed '57 1x12 (5E3 drawing), issue #105.
//
// References, all independent of the processing path:
//  1. Idle DC voltages: typical 5E3 voltages chart (Weber layout as annotated by
//     R. Robinette): B+1 370, B+2 318, B+3 247 V; 6V6 anodes 362 V, cathode 20 V;
//     V1 cathode 1.9 V; V2A cathode 1.2 V; V2B anode 200 V, cathode 45 V. B+3 gets a
//     wider band: the chart's own stage currents (V1 2x 1.1 mA, V2A 0.83 mA, V2B
//     0.84 mA = 3.9 mA) drop 85 V across the 22k, i.e. 233 V, not 247 V.
//  2. Supply: with no load the reservoir charges to the transformer peak at 110 V
//     mains (Hammond 290BBX no-load 759.9 V CT at 120 V).
//  3. Controls and the coupled volume network (small signal, 5 mV at the jack):
//     each volume raises the level; Tone raises 3 kHz against 300 Hz; the unused
//     Normal volume at full lowers the Bright channel's gain (the other channel's
//     100k anode load sits on the V2A grid); the Bright channel is brighter than the
//     Normal channel at the same setting (bright cap); a low jack is 6 dB below the
//     high jack. Bright-cap reference: a separate passive nodal solve of the volume/
//     tone network (V1 plates as 20k sources, 0.1 uF, two 1M audio pots, 500 pF,
//     1M tone pot, .005 uF, 120 pF V2A Miller load) gives a 3 kHz/300 Hz tilt 2.5 dB
//     higher on the Bright channel at volume 0.3 / tone 0.5 (2.4 dB at volume 0.5,
//     1.9 dB at 0.8), so the gate is 2.5 +/- 0.7 dB.
//  4. Output power into an 8-ohm resistor, 440 Hz, Bright volume full: fundamental
//     power at 5 % THD within 10..18 W (Hammond 1750E rating 15 W); every Newton
//     solve converges at full drive.
//  5. Rate independence: idle B+1 and 6V6 cathode at 96 and 192 kHz agree.
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/Tweed5E3Amplifier.h"

using dsp::circuits::Tweed5E3Amplifier;

namespace {
int failures = 0;

void report(const std::string& name, bool ok, const std::string& detail) {
    std::printf("[%s] %s: %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (!ok) ++failures;
}

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

double relErr(double got, double want) { return std::abs(got / want - 1.0); }

constexpr double kRate = 192000.0;

std::unique_ptr<Tweed5E3Amplifier> makeAmp(double rate = kRate) {
    auto a = std::make_unique<Tweed5E3Amplifier>();
    a->setSpeakerLoad(8.0, 0.0);
    a->prepare(rate);
    return a;
}

// --- 1. idle voltages ---------------------------------------------------------
void testIdleVoltages() {
    auto a = makeAmp();
    const auto r = a->getIdleRails();
    const auto& o = a->getNetwork().last();
    auto band = [](const char* name, double got, double want, double tol) {
        report(name, relErr(got, want) < tol, fmt("%.1f V (chart %.1f)", got, want));
    };
    band("B+1", r.plate, 370.0, 0.05);
    band("B+2", r.screen, 318.0, 0.05);
    band("B+3", r.preamp, 247.0, 0.10);
    band("6V6 anode", a->getPlateVoltage(0), 362.0, 0.05);
    band("6V6 cathode", a->getCathodeVoltage(), 20.0, 0.10);
    band("V1 cathode", o.v1Cathode, 1.9, 0.10);
    band("V2A cathode", o.v2aCathode, 1.2, 0.10);
    band("V2B anode", o.piPlate, 200.0, 0.10);
    band("V2B cathode", o.piCathode, 45.0, 0.10);
    report("6V6 pair balanced", std::abs(a->getPlateCurrent(0) - a->getPlateCurrent(1)) < 1.0e-6,
           fmt("%.3f / %.3f mA", a->getPlateCurrent(0) * 1e3, a->getPlateCurrent(1) * 1e3));
}

// --- 2. supply ----------------------------------------------------------------
void testSupplyNoLoad() {
    Tweed5E3Amplifier::Supply s;
    s.setParameters(Tweed5E3Amplifier::supplyParameters());
    s.prepare(48000.0);
    s.reset({300.0, 300.0, 300.0});
    Tweed5E3Amplifier::Supply::Rails r{};
    for (int n = 0; n < 48000 * 6; ++n) r = s.processSample({0.0, 0.0, 0.0});
    const double peak = 0.5 * 759.9 * std::sqrt(2.0) * 110.0 / 120.0;
    report("no-load B+1 = transformer peak", r.plate > 0.97 * peak && r.plate < 1.001 * peak,
           fmt("%.1f V (peak %.1f)", r.plate, peak));
}

// --- 3. controls -----------------------------------------------------------------
double levelDb(Tweed5E3Amplifier& a, double f, double amp = 0.005) {
    a.reset();
    const int n = static_cast<int>(kRate * 0.25), start = static_cast<int>(kRate * 0.15);
    double s = 0.0, c = 0.0;
    for (int i = 0; i < n; ++i) {
        const double ph = 2.0 * std::numbers::pi * f * i / kRate;
        const double y = a.processSample(static_cast<float>(amp * std::sin(ph)), 0.0f);
        if (i >= start) { s += y * std::sin(ph); c += y * std::cos(ph); }
    }
    return 20.0 * std::log10(2.0 * std::sqrt(s * s + c * c) / (n - start) / amp);
}

void testControls() {
    auto a = makeAmp();
    a->setInputJack(0);           // Bright high
    a->setNormalVolume(0.0f);
    a->setTone(0.5f);
    double prev = -1e9;
    bool mono = true;
    for (float v : {0.25f, 0.5f, 0.75f, 1.0f}) {
        a->setBrightVolume(v);
        const double l = levelDb(*a, 400.0);
        if (!(l > prev + 1.0)) mono = false;
        prev = l;
    }
    report("Bright volume raises the level", mono, fmt("last %.1f dB", prev));

    a->setBrightVolume(0.5f);
    double tiltPrev = -1e9;
    bool toneMono = true;
    for (float t : {0.0f, 0.5f, 1.0f}) {
        a->setTone(t);
        const double tilt = levelDb(*a, 3000.0) - levelDb(*a, 300.0);
        if (!(tilt > tiltPrev + 3.0)) toneMono = false;
        tiltPrev = tilt;
    }
    report("Tone raises 3 kHz against 300 Hz", toneMono, fmt("tilt at full %.1f dB", tiltPrev));

    a->setTone(0.5f);
    a->setBrightVolume(1.0f);
    a->setNormalVolume(0.0f);
    const double unusedLow = levelDb(*a, 400.0);
    a->setNormalVolume(1.0f);
    const double unusedHigh = levelDb(*a, 400.0);
    report("unused Normal volume loads the Bright channel", unusedLow - unusedHigh > 3.0,
           fmt("%.1f dB lower with Normal at full", unusedLow - unusedHigh));

    a->setNormalVolume(0.0f);
    a->setBrightVolume(0.3f);
    a->setInputJack(0);
    const double brightTilt = levelDb(*a, 3000.0) - levelDb(*a, 300.0);
    a->setBrightVolume(0.0f);
    a->setNormalVolume(0.3f);
    a->setInputJack(1);
    const double normalTilt = levelDb(*a, 3000.0) - levelDb(*a, 300.0);
    report("Bright channel brighter than Normal (bright cap)", std::abs(brightTilt - normalTilt - 2.5) < 0.7,
           fmt("tilt Bright %.1f dB, Normal %.1f dB", brightTilt, normalTilt));

    a->setBrightVolume(0.5f);
    a->setNormalVolume(0.0f);
    a->setInputJack(0);
    const double high = levelDb(*a, 400.0, 0.002);
    a->setInputJack(3);
    const double low = levelDb(*a, 400.0, 0.002);
    report("low jack 6 dB below high jack", std::abs(high - low - 6.02) < 0.5, fmt("%.2f dB", high - low));
}

// --- 4. output power ------------------------------------------------------------
void testOutputPower() {
    auto a = makeAmp();
    a->setInputJack(0);
    a->setBrightVolume(1.0f);
    a->setNormalVolume(0.0f);
    a->setTone(0.5f);
    const double f = 440.0;
    auto measure = [&](double amp, double& p1, double& thd) {
        a->reset();
        const int n = static_cast<int>(kRate * 0.5), start = static_cast<int>(kRate * 0.3);
        std::vector<double> y(static_cast<std::size_t>(n - start));
        for (int i = 0; i < n; ++i) {
            const double v = a->processSample(static_cast<float>(amp * std::sin(2.0 * std::numbers::pi * f * i / kRate)), 0.0f);
            if (i >= start) y[static_cast<std::size_t>(i - start)] = v;
        }
        double h[11] = {};
        for (int k = 1; k <= 10; ++k) {
            double s = 0.0, c = 0.0;
            for (std::size_t i = 0; i < y.size(); ++i) {
                const double ph = 2.0 * std::numbers::pi * f * k * (static_cast<double>(i) + start) / kRate;
                s += y[i] * std::sin(ph); c += y[i] * std::cos(ph);
            }
            h[k] = 2.0 * std::sqrt(s * s + c * c) / static_cast<double>(y.size());
        }
        double hs = 0.0;
        for (int k = 2; k <= 10; ++k) hs += h[k] * h[k];
        thd = std::sqrt(hs) / h[1];
        p1 = h[1] * h[1] / 2.0 / 8.0;
    };
    double p5 = 0.0;
    for (double amp = 0.002; amp < 0.1; amp *= 1.1) {
        double p, t;
        measure(amp, p, t);
        if (t > 0.05) { p5 = p; break; }
    }
    report("power at 5 % THD", p5 > 10.0 && p5 < 18.0, fmt("%.1f W (1750E rating 15 W)", p5));
    // Full drive: the guitar at 0.5 V with both volumes up.
    a->setNormalVolume(1.0f);
    a->setInputJack(2);
    a->reset();
    for (int i = 0; i < static_cast<int>(kRate); ++i)
        (void)a->processSample(static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 82.4 * i / kRate)
                                                  + 0.3 * std::sin(2.0 * std::numbers::pi * 123.5 * i / kRate)), 0.0f);
    report("full drive converges", a->getFailures() == 0, fmt("%.0f failures", a->getFailures()));
}

// --- 5. rate independence -------------------------------------------------------
void testRateIndependence() {
    auto a = makeAmp(96000.0);
    auto b = makeAmp(192000.0);
    report("idle B+1 rate independent", std::abs(a->getIdleRails().plate - b->getIdleRails().plate) < 0.5,
           fmt("%.2f / %.2f V", a->getIdleRails().plate, b->getIdleRails().plate));
    report("idle 6V6 cathode rate independent", std::abs(a->getCathodeVoltage() - b->getCathodeVoltage()) < 0.05,
           fmt("%.3f / %.3f V", a->getCathodeVoltage(), b->getCathodeVoltage()));
}
} // namespace

int main() {
    testIdleVoltages();
    testSupplyNoLoad();
    testControls();
    testOutputPower();
    testRateIndependence();
    std::printf("%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
