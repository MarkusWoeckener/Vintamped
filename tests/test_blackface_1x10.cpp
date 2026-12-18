// Blackface '65 1x10 (AA1164 drawing), issue #106.
//
// References, all independent of the processing path:
//  1. Idle DC voltages printed on the AA1164 drawing (annotated by R. Robinette):
//     node A +420, 6V6 anodes +410, screens +400, +320 node, C/D +240, bias line -34;
//     V1A/V1B/V3A/V3B anodes +160 (cathodes 1.3 / 1.3 / 1.2 / 1.2), phase inverter anode
//     +200, cathode +50, junction +49; tremolo oscillator anode +260, cathode +2.4; reverb
//     driver cathode +8.0. Two of them are fitted (A via the transformer winding resistance,
//     the bias line via the no-load EMF; docs/blackface-1x10-reference.md); the others are
//     predictions. Fender prints all voltages +/- 20 %.
//  2. Supply: with no load the reservoir charges to the transformer peak.
//  3. Tone stack and volume against a separate passive solve (complex nodal analysis
//     of the same AB763 stack with the V1A plate as a Thevenin source and the V1B grid
//     as a 100 pF load): TREBLE and BASS sweeps of the 3 kHz / 100 Hz and 100 Hz / 1 kHz
//     ratios agree within 1.5 dB; the volume pot raises the level; Input 2 is 6 dB down.
//  4. Reverb: with the REVERB pot up, a tone burst leaves a tail after the input stops;
//     a closed REVERB pedal or the pot at zero removes it.
//     Full drive leaves the driver cathode above ground and the next tail unchanged.
//  5. Tremolo: the oscillator runs between 2 and 12 Hz over the SPEED range (Fender
//     tremolo circuits of the period, 3-10 Hz class). INTENSITY varies the 6V6 bias, so the
//     small-signal level follows the transconductance of the pair: for the 3/2-power law
//     gm ~ Ia^(1/3), so the level swing must match 20 log10((Ia,max / Ia,min)^(1/3)) of the
//     plate current swing within 2.5 dB, and be at least 4 dB at full INTENSITY. A closed
//     VIBRATO pedal stops the modulation.
//  6. Output power into an 8-ohm resistor, 440 Hz, VOLUME full: fundamental power at
//     5 % THD between 15 W (Hammond 1750E rating) and 25 W; the same 6V6 model gives the
//     Deluxe AB763 25 W at a 6.6k load. Every Newton solve converges at full drive.
//  7. Negative feedback: a pentode output stage without feedback is close to a current
//     source, so doubling the load from 8 to 16 ohm raises the level by almost 6 dB (5.4 dB
//     with the model's open-loop output impedance of about 100 ohm). The 2.7k loop into the
//     V3B cathode must bring that rise below 4 dB; it must stay above 0 dB.
//  8. Rate independence: idle node A and 6V6 current at 96 and 192 kHz agree.
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/Blackface1x10Amplifier.h"
#include "dsp/circuits/pedals/PotTaper.h"

using dsp::circuits::Blackface1x10Amplifier;
using Amp = Blackface1x10Amplifier;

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

std::unique_ptr<Amp> makeAmp(double rate = kRate) {
    auto a = std::make_unique<Amp>();
    a->setSpeakerLoad(8.0, 0.0);
    a->prepare(rate);
    return a;
}

// --- 1. idle voltages ---------------------------------------------------------
void testIdleVoltages() {
    auto a = makeAmp();
    const auto r = a->getIdleRails();
    auto band = [](const char* name, double got, double want, double tol) {
        report(name, relErr(got, want) < tol, fmt("%.2f V (drawing %.1f)", got, want));
    };
    band("node A (fitted)", r.plate, 420.0, 0.02);
    band("bias line (fitted)", a->getIdleBias(), -34.0, 0.03);
    band("6V6 anode", a->getPlateVoltage(0), 410.0, 0.05);
    band("6V6 screen (node B)", r.screen, 400.0, 0.05);
    band("+320 node", r.mid, 320.0, 0.05);
    band("node C/D", r.preamp, 240.0, 0.05);
    band("V1A anode", a->node(Amp::P1), 160.0, 0.10);
    band("V1A cathode", a->node(Amp::K1), 1.3, 0.10);
    band("V1B cathode", a->node(Amp::K2), 1.3, 0.10);
    band("V3A anode", a->node(Amp::PA), 160.0, 0.10);
    band("V3B anode", a->node(Amp::P3), 160.0, 0.10);
    band("V3B cathode", a->node(Amp::K3) , 1.2, 0.15);
    band("PI anode", a->node(Amp::PP), 200.0, 0.10);
    band("PI cathode", a->node(Amp::KP), 50.0, 0.15);
    band("PI junction", a->node(Amp::J), 49.0, 0.15);
    band("6V6 grid = bias line", a->node(Amp::U1), -34.0, 0.03);
    band("tremolo anode", a->getTremolo().anodeVoltage(), 260.0, 0.10);
    band("tremolo cathode", a->getTremolo().cathodeVoltage(), 2.4, 0.10);
    band("reverb driver cathode", a->getReverbPath().cathodeVoltage(), 8.0, 0.20);
    report("6V6 pair balanced", std::abs(a->getPlateCurrent(0) - a->getPlateCurrent(1)) < 1.0e-6,
           fmt("%.3f / %.3f mA", a->getPlateCurrent(0) * 1e3, a->getPlateCurrent(1) * 1e3));
}

// --- 2. supply ----------------------------------------------------------------
void testSupplyNoLoad() {
    Amp::Supply s;
    s.prepare(48000.0);
    s.reset({300.0, 300.0, 300.0, 300.0});
    Amp::Supply::Rails r{};
    for (int n = 0; n < 48000 * 8; ++n) r = s.processSample({0.0, 0.0, 0.0});
    const double peak = s.hvPeak();
    report("no-load node A = transformer peak", r.plate > 0.97 * peak && r.plate < 1.001 * peak,
           fmt("%.1f V (peak %.1f)", r.plate, peak));
}

// --- 3. tone stack and volume ------------------------------------------------------
double levelDb(Amp& a, double f, double amp = 0.002) {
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

/// Passive AB763 stack + volume: V1A plate as a source behind rs, V1B grid loaded by cl.
double passiveDb(double f, double treble, double bass, double volume) {
    using C = std::complex<double>;
    const double rs = 38.0e3, cl = 100.0e-12;   // 100k || rp (62k) of the 12AX7 at 1.2 mA
    const C jw(0.0, 2.0 * std::numbers::pi * f);
    const double t = std::clamp(dsp::circuits::pedals::taper::audio(treble), 1.0e-4, 1.0 - 1.0e-4);
    const double b = std::clamp(dsp::circuits::pedals::taper::audio(bass), 1.0e-4, 1.0 - 1.0e-4);
    const double v = std::clamp(dsp::circuits::pedals::taper::audio(volume), 1.0e-4, 1.0 - 1.0e-4);
    enum { Pn, TT, TW, BT, A, MD, VW, NN };
    C G[NN][NN] = {};
    auto st = [&](int x, int y, C g) {
        G[x][x] += g;
        if (y >= 0) { G[y][y] += g; G[x][y] -= g; G[y][x] -= g; }
    };
    st(Pn, -1, 1.0 / rs);
    st(Pn, TT, jw * 250.0e-12);
    st(TT, TW, 1.0 / ((1.0 - t) * 250.0e3));
    st(TW, BT, 1.0 / (t * 250.0e3));
    st(Pn, A, 1.0 / 100.0e3);
    st(A, BT, jw * 0.1e-6);
    st(A, MD, jw * 0.047e-6);
    st(BT, MD, 1.0 / (b * 250.0e3));
    st(MD, -1, 1.0 / 6800.0);
    st(TW, VW, 1.0 / ((1.0 - v) * 1.0e6));
    st(VW, -1, 1.0 / (v * 1.0e6));
    st(VW, -1, jw * cl);
    C rhs[NN] = {};
    rhs[Pn] = 1.0 / rs;
    for (int c = 0; c < NN; ++c) {
        int p = c;
        for (int r = c + 1; r < NN; ++r) if (std::abs(G[r][c]) > std::abs(G[p][c])) p = r;
        for (int k = 0; k < NN; ++k) std::swap(G[c][k], G[p][k]);
        std::swap(rhs[c], rhs[p]);
        for (int r = c + 1; r < NN; ++r) {
            const C m = G[r][c] / G[c][c];
            for (int k = c; k < NN; ++k) G[r][k] -= m * G[c][k];
            rhs[r] -= m * rhs[c];
        }
    }
    C x[NN];
    for (int r = NN - 1; r >= 0; --r) {
        C s = rhs[r];
        for (int k = r + 1; k < NN; ++k) s -= G[r][k] * x[k];
        x[r] = s / G[r][r];
    }
    return 20.0 * std::log10(std::abs(x[VW]));
}

void testToneStack() {
    auto a = makeAmp();
    a->setVolume(0.3);
    a->setReverb(0.0);
    double worst = 0.0;
    for (double t : {0.0, 0.5, 1.0}) {
        a->setTreble(t); a->setBass(0.5);
        const double got = levelDb(*a, 3000.0) - levelDb(*a, 1000.0);
        const double want = passiveDb(3000.0, t, 0.5, 0.3) - passiveDb(1000.0, t, 0.5, 0.3);
        worst = std::max(worst, std::abs(got - want));
        report(fmt("TREBLE %.1f: 3 kHz / 1 kHz", t).c_str(), std::abs(got - want) < 1.5,
               fmt("amp %.2f dB, passive solve %.2f dB", got, want));
    }
    for (double b : {0.0, 0.5, 1.0}) {
        a->setTreble(0.5); a->setBass(b);
        const double got = levelDb(*a, 100.0) - levelDb(*a, 1000.0);
        const double want = passiveDb(100.0, 0.5, b, 0.3) - passiveDb(1000.0, 0.5, b, 0.3);
        report(fmt("BASS %.1f: 100 Hz / 1 kHz", b).c_str(), std::abs(got - want) < 1.5,
               fmt("amp %.2f dB, passive solve %.2f dB", got, want));
    }
    a->setTreble(0.5); a->setBass(0.5);
    double prev = -1e9;
    bool mono = true;
    for (double v : {0.2, 0.4, 0.6, 0.8}) {
        a->setVolume(v);
        const double l = levelDb(*a, 400.0, 0.001);
        if (!(l > prev + 1.0)) mono = false;
        prev = l;
    }
    report("VOLUME raises the level", mono, fmt("last %.1f dB", prev));
    a->setVolume(0.3);
    a->setInputJack(0);
    const double hi = levelDb(*a, 400.0, 0.001);
    a->setInputJack(1);
    const double lo = levelDb(*a, 400.0, 0.001);
    report("Input 2 6 dB below Input 1", std::abs(hi - lo - 6.02) < 0.5, fmt("%.2f dB", hi - lo));
}

// --- 4. reverb ------------------------------------------------------------------
double tailRms(Amp& a) {
    a.reset();
    const int burst = static_cast<int>(kRate * 0.3), tail = static_cast<int>(kRate * 0.3);
    for (int i = 0; i < burst; ++i)
        (void)a.processSample(static_cast<float>(0.05 * std::sin(2.0 * std::numbers::pi * 500.0 * i / kRate)), 0.0f);
    const int skip = static_cast<int>(kRate * 0.02);
    double s = 0.0;
    for (int i = 0; i < skip + tail; ++i) {
        const double y = a.processSample(0.0f, 0.0f);
        if (i >= skip) s += y * y;
    }
    return std::sqrt(s / tail);
}

void testReverb() {
    auto a = makeAmp();
    a->setVolume(0.4);
    a->setReverb(0.6);
    const double wet = tailRms(*a);
    a->setReverbPedal(false);
    const double pedal = tailRms(*a);
    a->setReverbPedal(true);
    a->setReverb(0.0);
    const double dry = tailRms(*a);
    report("REVERB leaves a tail", wet > 0.05, fmt("tail %.3f V rms", wet));
    report("closed REVERB pedal removes the tail", pedal < 0.05 * wet, fmt("%.4f V (%.1f dB)", pedal, 20.0 * std::log10(pedal / wet)));
    report("REVERB at zero removes the tail", dry < 0.05 * wet, fmt("%.4f V (%.1f dB)", dry, 20.0 * std::log10(dry / wet)));
}

// A fuzz in front of the fully opened amp drives the 12AT7 from cut-off into saturation within
// one sample. Its cathode (2.2k || 25u to ground) is only ever charged positive, and the tail
// of a quiet burst afterwards must be the one of a freshly started amp.
void testReverbDriverFullDrive() {
    auto a = makeAmp();
    a->setReverb(0.6);
    a->setVolume(0.3);
    const auto burstTail = [&] {
        double s = 0.0;
        const int burst = static_cast<int>(kRate * 0.3), skip = static_cast<int>(kRate * 0.32), end = static_cast<int>(kRate * 0.62);
        for (int i = 0; i < end; ++i) {
            const double x = i < burst ? 0.05 * std::sin(2.0 * std::numbers::pi * 500.0 * i / kRate) : 0.0;
            const double y = a->processSample(static_cast<float>(x), 0.0f);
            if (i >= skip) s += y * y;
        }
        return std::sqrt(s / (end - skip));
    };
    const double fresh = burstTail();
    a->setVolume(1.0);
    double vkMin = 1.0e9;
    for (int i = 0; i < static_cast<int>(kRate * 1.0); ++i) {
        const double t = i / kRate;
        const double x = 4.0 * std::exp(-4.0 * std::fmod(t, 0.25)) * std::tanh(20.0 * std::sin(2.0 * std::numbers::pi * 196.0 * t));
        (void)a->processSample(static_cast<float>(x), 0.0f);
        vkMin = std::min(vkMin, a->getReverbPath().cathodeVoltage());
    }
    a->setVolume(0.3);
    for (int i = 0; i < static_cast<int>(kRate * 6.0); ++i) (void)a->processSample(0.0f, 0.0f);
    const double after = burstTail();
    report("reverb driver cathode stays above ground at full drive", vkMin > 0.0, fmt("min %.2f V", vkMin));
    const double dB = 20.0 * std::log10(after / fresh);
    report("reverb tail is back after full drive", std::abs(dB) < 1.0, fmt("%.4f V rms (%.2f dB)", after, dB));
}

// --- 5. tremolo -------------------------------------------------------------------
double oscillatorHz(Amp& a) {
    a.reset();
    std::vector<double> v;
    for (int i = 0; i < static_cast<int>(kRate * 4.0); ++i) {
        (void)a.processSample(0.0f, 0.0f);
        if (i % 16 == 0) v.push_back(a.getTremolo().anodeVoltage());
    }
    const std::size_t from = v.size() / 2;
    double mean = 0.0;
    for (std::size_t i = from; i < v.size(); ++i) mean += v[i];
    mean /= static_cast<double>(v.size() - from);
    long first = -1, last = 0; int n = 0;
    for (std::size_t i = from + 1; i < v.size(); ++i)
        if (v[i - 1] < mean && v[i] >= mean) { if (first < 0) first = static_cast<long>(i); last = static_cast<long>(i); ++n; }
    return n > 1 ? (n - 1) / ((last - first) * 16.0 / kRate) : 0.0;
}

double modulationDb(Amp& a, double* gmDb = nullptr) {
    a.reset();
    const int n = static_cast<int>(kRate * 3.0), block = static_cast<int>(kRate * 0.01);
    double lo = 1e9, hi = 0.0, s = 0.0, iLo = 1e9, iHi = 0.0;
    for (int i = 0; i < n; ++i) {
        const double y = a.processSample(static_cast<float>(0.01 * std::sin(2.0 * std::numbers::pi * 1000.0 * i / kRate)), 0.0f);
        s += y * y;
        if (i > kRate) {
            const double ia = 0.5 * (a.getPlateCurrent(0) + a.getPlateCurrent(1));
            iLo = std::min(iLo, ia); iHi = std::max(iHi, ia);
        }
        if ((i + 1) % block == 0) {
            if (i > kRate) { lo = std::min(lo, s); hi = std::max(hi, s); }
            s = 0.0;
        }
    }
    if (gmDb) *gmDb = 20.0 / 3.0 * std::log10(iHi / iLo);
    return 10.0 * std::log10(hi / lo);
}

void testTremolo() {
    auto a = makeAmp();
    a->setVolume(0.4);
    a->setVibratoPedal(true);
    a->setSpeed(0.0);
    const double slow = oscillatorHz(*a);
    a->setSpeed(1.0);
    const double fast = oscillatorHz(*a);
    report("SPEED range", slow > 2.0 && slow < fast && fast < 12.0, fmt("%.2f .. %.2f Hz", slow, fast));
    a->setSpeed(0.5);
    a->setIntensity(1.0);
    double gm = 0.0;
    const double depth = modulationDb(*a, &gm);
    report("INTENSITY full: level swing follows 6V6 gm", depth > 4.0 && std::abs(depth - gm) < 2.5,
           fmt("%.1f dB, gm swing from plate current %.1f dB", depth, gm));
    a->setIntensity(0.0);
    const double none = modulationDb(*a);
    report("INTENSITY zero: no modulation", none < 0.5, fmt("%.2f dB", none));
    a->setIntensity(1.0);
    a->setVibratoPedal(false);
    const double stopped = modulationDb(*a);
    report("closed VIBRATO pedal stops it", stopped < 0.5, fmt("%.2f dB", stopped));
}

// --- 6. output power ------------------------------------------------------------
void measure(Amp& a, double amp, double f, double& p1, double& thd) {
    a.reset();
    const int n = static_cast<int>(kRate * 0.5), start = static_cast<int>(kRate * 0.3);
    std::vector<double> y(static_cast<std::size_t>(n - start));
    for (int i = 0; i < n; ++i) {
        const double v = a.processSample(static_cast<float>(amp * std::sin(2.0 * std::numbers::pi * f * i / kRate)), 0.0f);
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
}

void testOutputPower() {
    auto a = makeAmp();
    a->setVolume(1.0);
    double p5 = 0.0;
    for (double amp = 0.005; amp < 0.3; amp *= 1.05) {
        double p, t;
        measure(*a, amp, 440.0, p, t);
        if (t > 0.05) { p5 = p; break; }
    }
    report("power at 5 % THD", p5 > 15.0 && p5 < 25.0, fmt("%.1f W", p5));
    a->setVolume(1.0);
    a->setReverb(0.5);
    a->setIntensity(0.5);
    a->setVibratoPedal(true);
    a->reset();
    for (int i = 0; i < static_cast<int>(kRate); ++i)
        (void)a->processSample(static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 82.4 * i / kRate)
                                                  + 0.3 * std::sin(2.0 * std::numbers::pi * 123.5 * i / kRate)), 0.0f);
    report("full drive converges", a->getFailures() == 0, fmt("%.0f failures", a->getFailures()));
}

// --- 7. negative feedback: output impedance -----------------------------------------
void testFeedback() {
    auto a = makeAmp();
    a->setVolume(0.3);
    const double at8 = levelDb(*a, 1000.0, 0.002);
    a->setSpeakerLoad(16.0, 0.0);
    const double at16 = levelDb(*a, 1000.0, 0.002);
    const double rise = at16 - at8, g = std::pow(10.0, rise / 20.0);
    report("2.7k feedback: 8 -> 16 ohm rise below 4 dB", rise > 0.0 && rise < 4.0,
           fmt("%.2f dB (output impedance %.1f ohm)", rise, 16.0 * (g - 1.0) / (2.0 - g)));
}

// --- 8. rate independence -------------------------------------------------------
void testRateIndependence() {
    auto a = makeAmp(96000.0);
    auto b = makeAmp(192000.0);
    report("idle node A rate independent", std::abs(a->getIdleRails().plate - b->getIdleRails().plate) < 0.5,
           fmt("%.2f / %.2f V", a->getIdleRails().plate, b->getIdleRails().plate));
    report("idle 6V6 current rate independent", std::abs(a->getPlateCurrent(0) - b->getPlateCurrent(0)) < 2.0e-4,
           fmt("%.3f / %.3f mA", a->getPlateCurrent(0) * 1e3, b->getPlateCurrent(0) * 1e3));
}
} // namespace

int main() {
    testIdleVoltages();
    testSupplyNoLoad();
    testToneStack();
    testReverb();
    testReverbDriverFullDrive();
    testTremolo();
    testOutputPower();
    testFeedback();
    testRateIndependence();
    std::printf("%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
