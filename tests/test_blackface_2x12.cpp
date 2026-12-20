// Blackface '65 2x12 (AB763 2x12 drawing), issue #106.
//
// References, all independent of the processing path:
//  1. Idle DC voltages printed on the drawing (annotated by R. Robinette): node A / 6L6GC
//     anodes +460, B / screens +458, C +450, D +410, bias -52; V1A +260 / V2A +250 (cathodes
//     +2.0), V1B +270 / V2B +240 (shared cathode +2.0), V4A +275 / V4B +280 (cathode +2.0),
//     phase inverter anodes +245 / +235, cathode +100, tail +98; reverb driver cathode
//     +8.6; tremolo oscillator anode +300, cathode +2.0, driver anode +380 (means with the
//     oscillator running; the driver cathode +17 is printed for information only).
//     Nothing is fitted to them: supply, valves and transformers come from data sheets
//     (docs/blackface-2x12-reference.md). Fender prints all voltages +/- 20 %.
//  2. Supply: with no load the reservoir charges to the transformer peak.
//  3. Tone stack and volume, both channels, against a separate passive solve (complex nodal
//     analysis of the AB763 stack with the 10k MIDDLE pot, V1A/V2A plate as a Thevenin
//     source, V1B/V2B grid as a 100 pF load): TREBLE, BASS and MIDDLE sweeps agree within
//     1.5 dB. The BRIGHT switch adds the 120 pF to the passive solve and must agree too.
//  4. Jacks: Input 2 is 6 dB below Input 1; a Normal jack does not reach the Vibrato channel.
//  5. Reverb: with the REVERB pot up, a tone burst leaves a tail after the input stops;
//     a closed REVERB pedal or the pot at zero removes it.
//     Full drive leaves the driver cathode above ground and the next tail unchanged.
//  6. Tremolo: the oscillator runs between 2 and 12 Hz over the SPEED range; at full
//     INTENSITY the LDR swing at node X must show up in the level (more than 6 dB, the
//     opto vibrato of the period is deep); INTENSITY zero and a closed VIBRATO pedal stop it.
//  7. Output power into a 4-ohm resistor, 440 Hz: the largest fundamental power before the
//     THD passes 10 % between 60 and 110 W (Fender catalog 85 W RMS; Hammond 1750W rating
//     100 W). Every Newton solve converges at full drive.
//  8. Negative feedback: a pentode output stage without feedback is close to a current
//     source (doubling the load gives almost 6 dB). The 820 R loop into the phase-inverter
//     tail must bring the 4 -> 8 ohm rise below 4 dB; it must stay above 0 dB.
//  9. Rate independence: idle node A and 6L6GC current at 96 and 192 kHz agree. The step
//     control must not trade away quiet treble: the gain of a 20 mV tone at 5 and 7 kHz agrees
//     with the amplifier run at 8 times the rate within 0.3 dB.
// 10. The 6L6GC pair behind its screen resistors satisfies both valve equations, and its
//     slopes agree with finite differences.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/Blackface2x12Amplifier.h"
#include "dsp/circuits/pedals/PotTaper.h"

using Amp = dsp::circuits::Blackface2x12Amplifier;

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
    a->setSpeakerLoad(4.0, 0.0);
    a->setIntensity(0.0);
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
    band("node A", r.plate, 460.0, 0.05);
    band("node B (screens)", r.screen, 458.0, 0.05);
    band("node C (phase inverter)", r.phaseInverter, 450.0, 0.05);
    band("node D (preamp)", r.preamp, 410.0, 0.05);
    band("6L6GC anode", a->getPlateVoltage(0), 460.0, 0.05);
    band("6L6GC screen", a->getScreenVoltage(0), 458.0, 0.05);
    band("6L6GC grid = bias", a->node(Amp::U1), -52.0, 0.01);
    band("V1A anode", a->node(Amp::P1n), 260.0, 0.10);
    band("V2A anode", a->node(Amp::P1v), 250.0, 0.10);
    band("V1A cathode", a->node(Amp::K1n), 2.0, 0.15);
    band("V1B anode", a->node(Amp::PBn), 270.0, 0.10);
    band("V2B anode (Fender +/- 20 %)", a->node(Amp::PBv), 240.0, 0.20);
    band("V1B/V2B cathode", a->node(Amp::KA), 2.0, 0.15);
    band("V4A anode", a->node(Amp::P4A), 275.0, 0.10);
    band("V4B anode", a->node(Amp::P4B), 280.0, 0.10);
    band("V4A/V4B cathode", a->node(Amp::KE), 2.0, 0.15);
    band("PI anode (82k)", a->node(Amp::PA1), 245.0, 0.10);
    band("PI anode (100k)", a->node(Amp::PA2), 235.0, 0.10);
    band("PI cathode", a->node(Amp::KP), 100.0, 0.10);
    band("PI tail", a->node(Amp::J), 98.0, 0.10);
    band("reverb driver cathode", a->getReverbPath().cathodeVoltage(), 8.6, 0.20);
    report("6L6GC sides balanced", std::abs(a->getPlateCurrent(0) - a->getPlateCurrent(1)) < 1.0e-6,
           fmt("%.3f / %.3f mA per valve", a->getPlateCurrent(0) * 1e3, a->getPlateCurrent(1) * 1e3));
    // The tremolo voltages as a meter reads them with the oscillator running (no pedal
    // plugged in): averages over two seconds.
    a->setVibratoPedal(true);
    a->reset();
    double sum[4] = {};
    const int n = static_cast<int>(2.0 * kRate);
    for (int i = 0; i < static_cast<int>(kRate) + n; ++i) {
        (void)a->processSample(0.0f, 0.0f);
        if (i < static_cast<int>(kRate)) continue;
        const auto& t = a->getTremolo();
        sum[0] += t.getOscillatorPlate(); sum[1] += t.getOscillatorCathode();
        sum[2] += t.getDriverPlate(); sum[3] += t.getDriverCathode();
    }
    band("tremolo oscillator anode (mean)", sum[0] / n, 300.0, 0.15);
    band("tremolo oscillator cathode (mean)", sum[1] / n, 2.0, 0.20);
    band("tremolo driver anode (mean)", sum[2] / n, 380.0, 0.15);
    // Not a gate: the driver cathode follows the neon/LDR estimates of the shared AB763
    // tremolo model (no data sheet exists for the opto coupler); see the reference doc.
    std::printf("[INFO] tremolo driver cathode (mean): %.2f V (drawing 17.0)\n", sum[3] / n);
}

// --- 2. supply ----------------------------------------------------------------
void testSupplyNoLoad() {
    Amp::Supply s;
    s.prepare(48000.0);
    s.reset({300.0, 300.0, 300.0, 300.0}, 0.0);
    Amp::Supply::Rails r{};
    for (int n = 0; n < 48000 * 30; ++n) r = s.processSample({0.0, 0.0, 0.0, 0.0});
    const double peak = s.hvPeak() - 0.8;
    report("no-load node A = transformer peak", r.plate > 0.97 * peak && r.plate < 1.001 * s.hvPeak(),
           fmt("%.1f V (peak %.1f)", r.plate, peak));
}

// --- 3. tone stack and volume ------------------------------------------------------
enum class Ch { Normal, Vibrato };

void setTone(Amp& a, Ch ch, double vol, double t, double m, double b, bool bright) {
    if (ch == Ch::Normal) {
        a.setNormalVolume(vol); a.setNormalTreble(t); a.setNormalMiddle(m); a.setNormalBass(b); a.setNormalBright(bright);
        a.setInputChannel(1);
    } else {
        a.setVibratoVolume(vol); a.setVibratoTreble(t); a.setVibratoMiddle(m); a.setVibratoBass(b); a.setVibratoBright(bright);
        a.setInputChannel(0);
    }
}

double levelDb(Amp& a, double f, double amp = 0.002, int node = -1) {
    a.reset();
    const int n = static_cast<int>(kRate * 0.25), start = static_cast<int>(kRate * 0.15);
    double s = 0.0, c = 0.0;
    for (int i = 0; i < n; ++i) {
        const double ph = 2.0 * std::numbers::pi * f * i / kRate;
        double y = a.processSample(static_cast<float>(amp * std::sin(ph)), 0.0f);
        if (node >= 0) y = a.node(node);
        if (i >= start) { s += y * std::sin(ph); c += y * std::cos(ph); }
    }
    return 20.0 * std::log10(2.0 * std::sqrt(s * s + c * c) / (n - start) / amp);
}

/// Passive AB763 stack with MIDDLE pot + volume (+ BRIGHT): plate as a source behind rs,
/// next grid loaded by cl.
double passiveDb(double f, double treble, double middle, double bass, double volume, bool bright) {
    using C = std::complex<double>;
    const double rs = 38.0e3, cl = 100.0e-12;   // 100k || rp (62k) of the 12AX7 near 1 mA
    const C jw(0.0, 2.0 * std::numbers::pi * f);
    auto pot = [](double x) { return std::clamp(dsp::circuits::pedals::taper::audio(x), 1.0e-4, 1.0 - 1.0e-4); };
    const double t = pot(treble), m = pot(middle), b = pot(bass), v = pot(volume);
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
    st(MD, -1, 1.0 / (m * 10.0e3));
    st(TW, VW, 1.0 / ((1.0 - v) * 1.0e6));
    if (bright) st(TW, VW, jw * 120.0e-12);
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
            const C mm = G[r][c] / G[c][c];
            for (int k = c; k < NN; ++k) G[r][k] -= mm * G[c][k];
            rhs[r] -= mm * rhs[c];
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

void checkRatio(Amp& a, Ch ch, const char* what, double fHi, double fLo, double vol, double t, double m, double b, bool bright) {
    setTone(a, ch, vol, t, m, b, bright);
    // At the V1B/V2B grid: after it the Vibrato channel has its own 10 pF / 500 pF network.
    const int node = ch == Ch::Normal ? Amp::VWn : Amp::VWv;
    const double got = levelDb(a, fHi, 0.002, node) - levelDb(a, fLo, 0.002, node);
    const double want = passiveDb(fHi, t, m, b, vol, bright) - passiveDb(fLo, t, m, b, vol, bright);
    report(std::string(ch == Ch::Normal ? "Normal " : "Vibrato ") + what,
           std::abs(got - want) < 1.5, fmt("amp %.2f dB, passive solve %.2f dB", got, want));
}

void testToneStack() {
    auto a = makeAmp();
    a->setReverb(0.0);
    for (Ch ch : {Ch::Normal, Ch::Vibrato}) {
        for (double t : {0.0, 1.0}) checkRatio(*a, ch, t == 0.0 ? "TREBLE 0: 3 kHz / 1 kHz" : "TREBLE 1: 3 kHz / 1 kHz", 3000.0, 1000.0, 0.2, t, 0.5, 0.5, false);
        for (double b : {0.0, 1.0}) checkRatio(*a, ch, b == 0.0 ? "BASS 0: 100 Hz / 1 kHz" : "BASS 1: 100 Hz / 1 kHz", 100.0, 1000.0, 0.2, 0.5, 0.5, b, false);
        for (double m : {0.0, 1.0}) checkRatio(*a, ch, m == 0.0 ? "MIDDLE 0: 500 Hz / 3 kHz" : "MIDDLE 1: 500 Hz / 3 kHz", 500.0, 3000.0, 0.2, 0.5, m, 0.5, false);
        checkRatio(*a, ch, "BRIGHT on, VOLUME 0.2: 5 kHz / 500 Hz", 5000.0, 500.0, 0.2, 0.5, 0.5, 0.5, true);
    }
    // The BRIGHT cap must lift the treble at a low VOLUME setting.
    setTone(*a, Ch::Vibrato, 0.2, 0.5, 0.5, 0.5, false);
    const double off = levelDb(*a, 5000.0) - levelDb(*a, 500.0);
    setTone(*a, Ch::Vibrato, 0.2, 0.5, 0.5, 0.5, true);
    const double on = levelDb(*a, 5000.0) - levelDb(*a, 500.0);
    report("BRIGHT lifts 5 kHz at VOLUME 0.2", on - off > 3.0, fmt("%.2f dB", on - off));
}

// --- 4. jacks -------------------------------------------------------------------
void testJacks() {
    auto a = makeAmp();
    a->setReverb(0.0);
    a->setNormalVolume(0.3); a->setVibratoVolume(0.3);
    a->setInputChannel(0);
    const double hi = levelDb(*a, 400.0, 0.001);
    a->setInputChannel(3);
    const double lo = levelDb(*a, 400.0, 0.001);
    report("Input 2 6 dB below Input 1", std::abs(hi - lo - 6.02) < 0.5, fmt("%.2f dB", hi - lo));
    a->setInputChannel(1);
    a->setNormalVolume(0.0);
    const double leak = levelDb(*a, 400.0, 0.001);
    report("Normal jack does not reach the Vibrato channel", leak < hi - 40.0, fmt("%.1f dB below", hi - leak));
}

// --- 5. reverb ------------------------------------------------------------------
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
    a->setInputChannel(0);
    a->setVibratoVolume(0.3);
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
    a->setInputChannel(0);
    a->setReverb(0.6);
    a->setVibratoVolume(0.3);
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
    a->setVibratoTreble(0.5);
    const double fresh = burstTail();
    a->setVibratoVolume(1.0);
    a->setVibratoTreble(1.0);
    a->setVibratoBright(true);
    double vkMin = 1.0e9;
    for (int i = 0; i < static_cast<int>(kRate * 3.0); ++i) {
        const double t = i / kRate;
        const double f = 110.0 * (1.0 + std::floor(std::fmod(t, 2.0) / 0.25));   // 110 .. 880 Hz
        const double x = 4.0 * std::exp(-4.0 * std::fmod(t, 0.25)) * std::tanh(20.0 * std::sin(2.0 * std::numbers::pi * f * t));
        (void)a->processSample(static_cast<float>(x), 0.0f);
        vkMin = std::min(vkMin, a->getReverbPath().cathodeVoltage());
    }
    a->setVibratoVolume(0.3);
    a->setVibratoTreble(0.5);
    a->setVibratoBright(false);
    for (int i = 0; i < static_cast<int>(kRate * 6.0); ++i) (void)a->processSample(0.0f, 0.0f);
    const double after = burstTail();
    report("reverb driver cathode stays above ground at full drive", vkMin > 0.0, fmt("min %.2f V", vkMin));
    const double dB = 20.0 * std::log10(after / fresh);
    report("reverb tail is back after full drive", std::abs(dB) < 1.0, fmt("%.4f V rms (%.2f dB)", after, dB));
}

// --- 6. tremolo -------------------------------------------------------------------
double oscillatorHz(Amp& a) {
    a.reset();
    std::vector<double> v;
    for (int i = 0; i < static_cast<int>(kRate * 4.0); ++i) {
        (void)a.processSample(0.0f, 0.0f);
        if (i % 16 == 0) v.push_back(a.getTremolo().getOscillatorPlate());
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

double modulationDb(Amp& a) {
    a.reset();
    const int n = static_cast<int>(kRate * 3.0), block = static_cast<int>(kRate * 0.01);
    // Level of the 1 kHz tone per 10 ms block (10 periods, synchronous demodulation): the
    // oscillator's own supply ripple at the speed frequency is not counted as level.
    double lo = 1e9, hi = 0.0, s = 0.0, c = 0.0;
    for (int i = 0; i < n; ++i) {
        const double ph = 2.0 * std::numbers::pi * 1000.0 * i / kRate;
        const double y = a.processSample(static_cast<float>(0.002 * std::sin(ph)), 0.0f);
        s += y * std::sin(ph); c += y * std::cos(ph);
        if ((i + 1) % block == 0) {
            const double e = s * s + c * c;
            if (i > kRate) { lo = std::min(lo, e); hi = std::max(hi, e); }
            s = c = 0.0;
        }
    }
    return 10.0 * std::log10(hi / lo);
}

void testTremolo() {
    auto a = makeAmp();
    a->setInputChannel(0);
    a->setVibratoVolume(0.3);
    a->setReverb(0.0);
    a->setVibratoPedal(true);
    a->setSpeed(0.0);
    const double slow = oscillatorHz(*a);
    a->setSpeed(1.0);
    const double fast = oscillatorHz(*a);
    report("SPEED range", slow > 2.0 && slow < fast && fast < 12.0, fmt("%.2f .. %.2f Hz", slow, fast));
    a->setSpeed(0.5);
    a->setIntensity(1.0);
    const double depth = modulationDb(*a);
    report("INTENSITY full: deep level swing", depth > 6.0, fmt("%.1f dB", depth));
    a->setIntensity(0.0);
    const double none = modulationDb(*a);
    report("INTENSITY zero: no modulation", none < 0.5, fmt("%.2f dB", none));
    a->setIntensity(1.0);
    a->setVibratoPedal(false);
    const double stopped = modulationDb(*a);
    report("closed VIBRATO pedal stops it", stopped < 0.5, fmt("%.2f dB", stopped));
}

// --- 7. output power ------------------------------------------------------------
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
    p1 = h[1] * h[1] / 2.0 / 4.0;
}

void testOutputPower() {
    auto a = makeAmp();
    a->setInputChannel(0);
    a->setReverb(0.0);
    a->setVibratoVolume(0.6);
    double p10 = 0.0;
    for (double amp = 0.05; amp < 2.0; amp *= 1.06) {
        double p, t;
        measure(*a, amp, 440.0, p, t);
        if (t > 0.10) break;
        p10 = p;
    }
    report("power below 10 % THD", p10 > 60.0 && p10 < 110.0, fmt("%.1f W", p10));
    a->setVibratoVolume(1.0);
    a->setNormalVolume(1.0);
    a->setInputChannel(2);
    a->setReverb(0.5);
    a->setIntensity(0.5);
    a->setVibratoPedal(true);
    a->reset();
    for (int i = 0; i < static_cast<int>(kRate); ++i)
        (void)a->processSample(static_cast<float>(0.5 * std::sin(2.0 * std::numbers::pi * 82.4 * i / kRate)
                                                  + 0.3 * std::sin(2.0 * std::numbers::pi * 123.5 * i / kRate)), 0.0f);
    report("full drive converges", a->getFailures() == 0, fmt("%.0f failures", a->getFailures()));
}

// --- 8. negative feedback: output impedance -----------------------------------------
void testFeedback() {
    auto a = makeAmp();
    a->setInputChannel(0);
    a->setReverb(0.0);
    a->setVibratoVolume(0.3);
    const double at4 = levelDb(*a, 1000.0, 0.002);
    a->setSpeakerLoad(8.0, 0.0);
    const double at8 = levelDb(*a, 1000.0, 0.002);
    const double rise = at8 - at4, g = std::pow(10.0, rise / 20.0);
    report("820R feedback: 4 -> 8 ohm rise below 4 dB", rise > 0.0 && rise < 4.0,
           fmt("%.2f dB (output impedance %.1f ohm)", rise, 8.0 * (g - 1.0) / (2.0 - g)));
}

// --- 9. rate independence -------------------------------------------------------
void testRateIndependence() {
    auto a = makeAmp(96000.0);
    auto b = makeAmp(192000.0);
    report("idle node A rate independent", std::abs(a->getIdleRails().plate - b->getIdleRails().plate) < 0.5,
           fmt("%.2f / %.2f V", a->getIdleRails().plate, b->getIdleRails().plate));
    report("idle 6L6GC current rate independent", std::abs(a->getPlateCurrent(0) - b->getPlateCurrent(0)) < 2.0e-4,
           fmt("%.3f / %.3f mA", a->getPlateCurrent(0) * 1e3, b->getPlateCurrent(0) * 1e3));
}

double quietTrebleDb(double rate, double hz) {
    auto a = makeAmp(rate);
    a->setSpeakerLoad(3.25, 0.25e-3);
    a->setInputChannel(0);
    a->setVibratoVolume(0.3);
    a->setVibratoTreble(0.7);
    a->setVibratoBright(true);
    a->setReverbPedal(false);
    const long from = std::lround(rate * 0.1), to = std::lround(rate * 0.2);
    std::complex<double> sum = 0.0;
    for (long i = 0; i < to; ++i) {
        const double ph = 2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate;
        const double y = a->processSample(static_cast<float>(0.02 * std::sin(ph)), 0.0f);
        if (i >= from) sum += y * std::polar(1.0, -ph);
    }
    return 20.0 * std::log10(std::abs(sum) / static_cast<double>(to - from));
}

void testQuietTreble() {
    for (const double hz : {5000.0, 7000.0}) {
        const double dB = quietTrebleDb(kRate, hz) - quietTrebleDb(8.0 * kRate, hz);
        report("quiet treble rate independent", std::abs(dB) < 0.3, fmt("%.0f Hz: %.2f dB", hz, dB));
    }
}

// --- 10. output valves with screen resistors --------------------------------------
void testScreenLoadedPair() {
    namespace pa = dsp::circuits::poweramps;
    using T = pa::Tube6L6GC;
    constexpr double supply = 440.0, rc = 22.8, rs = 470.0, h = 1.0e-3;
    auto solve = [&](double vg, double base) {
        const pa::ValveDrive in[2] = {{vg, supply, base, 0.02}, {vg - 5.0, supply, 900.0 - base, 0.02}};
        const double guess[2] = {430.0, 430.0};
        pa::ScreenLoadedValve out[2];
        pa::solveScreenLoadedPair<T>(in, guess, rc, rs, out);
        return out[0];
    };
    double current = 0.0, screen = 0.0, slope = 0.0;
    for (double vg = -70.0; vg <= 20.0; vg += 3.7) {
        for (double base = 0.0; base <= 1200.0; base += 33.0) {
            const auto v = solve(vg, base);
            double ik, dik, a, da;
            T::SpaceTable::instance().eval(vg + v.vs / T::kMu, ik, dik);
            T::anodeFactor(v.va, v.vs, a, da);
            current = std::max(current, std::abs(v.ia - ik * a));
            // The returned screen current, and the one the valve law gives at the solution.
            const double law = ik * (1.0 - a / (1.0 + v.va / (T::kKl * v.vs)));
            screen = std::max({screen, std::abs(supply - rs * v.ig2 - v.vs), std::abs(supply - rs * law - v.vs)});
            slope = std::max({slope, std::abs((solve(vg + h, base).ia - v.ia) / h - v.dIaE),
                              std::abs((solve(vg, base + h).ia - v.ia) / h - v.dIaB)});
        }
    }
    report("6L6GC pair solves anode and screen", current < 1.0e-9 && screen < 1.0e-6, fmt("%.1e A, %.1e V", current, screen));
    report("6L6GC pair slopes", slope < 1.0e-5, fmt("largest error %.1e A/V", slope));
}

// --- 11. voice coil ---------------------------------------------------------------
// Published free-air impedance of the C12N (docs/reference-data/deluxe-cabinet), from 2 kHz up,
// where the motional part no longer matters.
void testVoiceCoilImpedance() {
    constexpr double curve[][2] = {{3000.0, 17.4}, {5000.0, 22.0}, {8000.0, 28.7}, {12000.0, 36.5}, {16000.0, 43.3}, {20000.0, 48.7}};
    double worst = 0.0;
    for (const auto& p : curve) worst = std::max(worst, relErr(Amp::VoiceCoil::impedance(6.05, 0.9e-3, p[0]), p[1]));
    report("voice coil follows the published C12N impedance", worst < 0.03, fmt("largest deviation %.1f %%", 100.0 * worst));
}

// The solved stage must show that impedance: speaker terminal voltage over current at a tone.
void testVoiceCoilInStage() {
    constexpr double re = 3.025, le = 0.45e-3;
    for (const double hz : {1000.0, 6000.0}) {
        auto a = makeAmp();
        a->setSpeakerLoad(re, le);
        a->setInputChannel(0);
        a->setVibratoVolume(0.3);
        a->setReverbPedal(false);
        const int from = static_cast<int>(kRate * 0.1), to = static_cast<int>(kRate * 0.2);
        std::complex<double> u = 0.0, i = 0.0;
        for (int k = 0; k < to; ++k) {
            const double ph = 2.0 * std::numbers::pi * hz * k / kRate;
            (void)a->processSample(static_cast<float>(0.02 * std::sin(ph)), 0.0f);
            if (k >= from) { u += a->getSecondary() * std::polar(1.0, -ph); i += a->getSpeakerCurrent() * std::polar(1.0, -ph); }
        }
        const double z = std::abs(u / i), want = Amp::VoiceCoil::impedance(re, le, hz);
        report("speaker load of the output stage", relErr(z, want) < 0.01, fmt("%.2f ohm (%.2f)", z, want) + fmt(" at %.0f Hz", hz));
    }
}

// --- 12. channel without a guitar ---------------------------------------------------
// Kept out of the joint solve it must give what both channels solved jointly give, from a
// quiet to an overdriving input, also after the guitar changes the channel.
void testIdleChannel() {
    for (const double level : {0.001, 0.05, 1.0}) {
        for (const int channel : {0, 1}) {
            auto a = makeAmp(), b = makeAmp();
            b->setJointSolveForTest(true);
            for (Amp* m : {a.get(), b.get()}) {
                m->setInputChannel(channel);
                m->setNormalVolume(0.6); m->setVibratoVolume(0.6);
            }
            double diff = 0.0, power = 0.0;
            bool idle = false;
            for (int i = 0; i < static_cast<int>(kRate * 0.6); ++i) {
                if (i == static_cast<int>(kRate * 0.3)) { a->setInputChannel(1 - channel); b->setInputChannel(1 - channel); }
                const float x = static_cast<float>(level * std::sin(2.0 * std::numbers::pi * 220.0 * i / kRate));
                const double ya = a->processSample(x, 0.0f), yb = b->processSample(x, 0.0f);
                diff += (ya - yb) * (ya - yb); power += yb * yb;
                idle = idle || a->channelIdle();
            }
            const double dB = 10.0 * std::log10(diff / power);
            report("idle channel as in the joint solve", idle && !b->channelIdle() && dB < (level < 0.5 ? -80.0 : -50.0),
                   fmt("input %.3f V: %.1f dB", level, dB));
        }
    }
    auto a = makeAmp();
    a->setInputChannel(2);
    bool idle = false;
    for (int i = 0; i < static_cast<int>(kRate * 0.6); ++i) { (void)a->processSample(0.0f, 0.0f); idle = idle || a->channelIdle(); }
    report("Y cable keeps both channels in the joint solve", !idle, "");
}
} // namespace

int main() {
    testIdleChannel();
    testIdleVoltages();
    testSupplyNoLoad();
    testToneStack();
    testJacks();
    testReverb();
    testReverbDriverFullDrive();
    testTremolo();
    testOutputPower();
    testFeedback();
    testRateIndependence();
    testQuietTreble();
    testScreenLoadedPair();
    testVoiceCoilImpedance();
    testVoiceCoilInStage();
    std::printf("%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures);
    return failures == 0 ? 0 : 1;
}
