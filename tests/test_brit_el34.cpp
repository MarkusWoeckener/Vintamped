// Brit EL34 '69 (1959 100 W / 1987 50 W), issue #104.
//
// References, independent of the processing path:
//  1. Tone stack as drawn on Unicord 70-6-11 / 70-19-11: an independent complex nodal
//     analysis (500 pF, 250k TREBLE, 33k slope, 2x .022 uF, BASS 1M rheostat, MIDDLE 25k
//     with the .022 uF on its wiper, .022 uF + 1M phase inverter load), driven by an ideal
//     source at the cathode follower, against the transfer V(TREBLE wiper) / V(V2b cathode)
//     measured in the time-domain preamp network, at several frequencies and settings.
//  2. Preamp DC point: Ohm's law across the printed resistors (plate 100k, cathodes 2.7k /
//     820 / 820, cathode follower 100k, 10k supply sections) must give one consistent set of
//     currents (no grid current at idle).
//  3. Feedback / PRESENCE network against its analytic H(jw) (47k from the 16 Ohm tap,
//     5k pot with .1 uF on the wiper), evaluated at the bilinear-warped frequency.
//  4. HT supply: 1968-70 Super Lead plate voltages are reported at 460..490 V
//     (folk.ntnu.no/roef/JTM100.html); the 100 W idle B+ must lie in that band.
//  5. Bias: idle anode dissipation 17.5 W per EL34 (70 % of 25 W).
//  6. Output power at full drive (440 Hz, 8 Ohm): 100..130 W for the 100 W model,
//     50..65 W for the 50 W model; every preamp Newton solve converges at full drive.
//  7. Controls: TREBLE, BASS and PRESENCE move the response in the expected direction;
//     LOUDNESS I at a low setting has more treble than at full (0.005 uF bright capacitor).
//  8. Rate independence: preamp gain at 1 kHz at 96 and 192 kHz agrees within 0.1 dB.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/poweramps/PowerampBritEL34.h"
#include "dsp/circuits/preamps/BritEL34Preamp.h"
#include "dsp/circuits/pedals/PotTaper.h"

using dsp::circuits::poweramps::NFBNetworkBritEL34;
using dsp::circuits::poweramps::PowerampBritEL34;
using dsp::circuits::preamps::BritEL34Preamp;

namespace {
int failures = 0;
void report(const std::string& name, bool ok, const std::string& detail) {
    std::printf("  [%s] %s (%s)\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (!ok) ++failures;
}
constexpr double kPi = std::numbers::pi;
using cd = std::complex<double>;

// --- 1. independent tone stack ---------------------------------------------------
cd toneStackReference(double f, double treble, double bass, double middle) {
    using dsp::circuits::pedals::taper::audio;
    // nodes: 0 A (treble top), 1 W, 2 B, 3 S, 4 M (bass bottom), 5 MW, 6 PIG; source at K
    constexpr int N = 7;
    cd Y[N][N] = {};
    cd I[N] = {};
    const cd s(0.0, 2.0 * kPi * f);
    auto adm = [&](int a, int b, cd y) {
        if (a >= 0) Y[a][a] += y;
        if (b >= 0) Y[b][b] += y;
        if (a >= 0 && b >= 0) { Y[a][b] -= y; Y[b][a] -= y; }
    };
    auto fromSource = [&](int a, cd y) { Y[a][a] += y; I[a] += y; }; // source = 1 V
    auto R = [](double r) { return cd(1.0 / std::max(r, 1.0), 0.0); };
    const double t = audio(treble), b = audio(bass), m = audio(middle);
    fromSource(0, s * 500e-12);
    fromSource(3, R(33e3));
    adm(0, 1, R((1 - t) * 250e3));
    adm(1, 2, R(t * 250e3));
    adm(3, 2, s * 0.022e-6);
    adm(3, 5, s * 0.022e-6);
    adm(2, 4, R(b * 1e6));
    adm(4, 5, R((1 - m) * 25e3));
    adm(5, -1, R(m * 25e3));
    adm(1, 6, s * 0.022e-6);
    adm(6, -1, R(1e6));
    // Gaussian elimination
    for (int c = 0; c < N; ++c) {
        int p = c;
        for (int r = c + 1; r < N; ++r) if (std::abs(Y[r][c]) > std::abs(Y[p][c])) p = r;
        for (int k = 0; k < N; ++k) std::swap(Y[c][k], Y[p][k]);
        std::swap(I[c], I[p]);
        for (int r = c + 1; r < N; ++r) {
            const cd f2 = Y[r][c] / Y[c][c];
            for (int k = c; k < N; ++k) Y[r][k] -= f2 * Y[c][k];
            I[r] -= f2 * I[c];
        }
    }
    cd v[N];
    for (int r = N - 1; r >= 0; --r) {
        cd acc = I[r];
        for (int k = r + 1; k < N; ++k) acc -= Y[r][k] * v[k];
        v[r] = acc / Y[r][r];
    }
    return v[1];
}

// Amplitude of the fundamental of x (one integer number of periods).
double fundamental(const std::vector<double>& x, double f, double rate) {
    double re = 0, im = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double ph = 2.0 * kPi * f * double(i) / rate;
        re += x[i] * std::cos(ph);
        im += x[i] * std::sin(ph);
    }
    return 2.0 * std::hypot(re, im) / double(x.size());
}

void testToneStack() {
    std::printf("\n--- 1. Tone stack against an independent nodal analysis ---\n");
    constexpr double rate = 192000.0;
    struct Setting { double t, b, m; };
    for (const Setting st : {Setting{0.5, 0.5, 0.5}, Setting{1.0, 0.0, 0.2}, Setting{0.1, 1.0, 1.0}}) {
        double worst = 0.0;
        for (double f : {100.0, 400.0, 1000.0, 3000.0}) {
            BritEL34Preamp p;
            p.prepare(rate);
            p.setLoudness1(0.15);
            p.setTreble(st.t); p.setBass(st.b); p.setMiddle(st.m);
            p.reset(BritEL34Preamp::kNominalRail);
            const double kdc = p.nodeVoltage(BritEL34Preamp::K2B);
            const int settle = int(rate * 0.3);
            const int n = int(std::round(rate / f * std::max(1.0, std::floor(f / 10.0))));
            std::vector<double> in, out;
            for (int i = 0; i < settle + n; ++i) {
                (void)p.processSample(2.0e-3 * std::sin(2.0 * kPi * f * i / rate));
                if (i >= settle) {
                    in.push_back(p.nodeVoltage(BritEL34Preamp::K2B) - kdc);
                    out.push_back(p.nodeVoltage(BritEL34Preamp::TW));
                }
            }
            const double h = fundamental(out, f, rate) / fundamental(in, f, rate);
            const double ref = std::abs(toneStackReference(f, st.t, st.b, st.m));
            worst = std::max(worst, std::abs(20.0 * std::log10(h / ref)));
        }
        char d[96];
        std::snprintf(d, sizeof d, "T %.1f B %.1f M %.1f: worst %.3f dB", st.t, st.b, st.m, worst);
        report("Tone stack transfer matches the drawn network within 0.1 dB", worst < 0.1, d);
    }
}

void testPreampDC() {
    std::printf("\n--- 2. Preamp DC point ---\n");
    BritEL34Preamp p;
    p.prepare(192000.0);
    p.reset(330.0);
    using P = BritEL34Preamp;
    const double iB = (p.nodeVoltage(P::V1S) - p.nodeVoltage(P::PB)) / 100e3, kB = p.nodeVoltage(P::KB) / 2.7e3;
    const double iN = (p.nodeVoltage(P::V1S) - p.nodeVoltage(P::PN)) / 100e3, kN = p.nodeVoltage(P::KN) / 820.0;
    const double i2 = (p.nodeVoltage(P::V2S) - p.nodeVoltage(P::P2A)) / 100e3, k2 = p.nodeVoltage(P::K2A) / 820.0;
    const double iSec1 = (p.nodeVoltage(P::V2S) - p.nodeVoltage(P::V1S)) / 10e3;
    const double iCF = p.nodeVoltage(P::K2B) / 100e3;
    const double iSec2 = (330.0 - p.nodeVoltage(P::V2S)) / 10e3;
    auto rel = [](double a, double b) { return std::abs(a - b) / std::max(std::abs(b), 1e-12); };
    char d[200];
    std::snprintf(d, sizeof d, "V1 plates %.1f / %.1f V, V2a plate %.1f V, CF cathode %.1f V, supply %.2f mA",
                  p.nodeVoltage(P::PB), p.nodeVoltage(P::PN), p.nodeVoltage(P::P2A), p.nodeVoltage(P::K2B), iSec2 * 1e3);
    report("Plate current equals cathode current in every stage",
           rel(iB, kB) < 1e-4 && rel(iN, kN) < 1e-4 && rel(i2, k2) < 1e-4, d);
    report("Supply sections carry the stage currents",
           rel(iSec1, iB + iN) < 1e-4 && rel(iSec2, iB + iN + i2 + iCF) < 1e-4, d);
    report("Valves conduct in their linear region",
           p.nodeVoltage(P::PB) > 120 && p.nodeVoltage(P::PB) < 300 && p.nodeVoltage(P::PN) > 120 &&
           p.nodeVoltage(P::P2A) > 120 && p.nodeVoltage(P::K2B) > p.nodeVoltage(P::P2A) - 5.0, d);
}

void testFeedbackNetwork() {
    std::printf("\n--- 3. Feedback / PRESENCE network ---\n");
    constexpr double rate = 192000.0;
    double worst = 0.0;
    for (double pres : {0.0, 0.5, 1.0}) {
        for (double f : {100.0, 2000.0, 8000.0}) {
            NFBNetworkBritEL34 n;
            n.prepare(rate);
            n.setPresence(float(pres));
            const int settle = int(rate * 0.05), len = int(rate * 0.1);
            std::vector<double> y;
            for (int i = 0; i < settle + len; ++i) {
                const float o = n.processSample(float(std::sin(2.0 * kPi * f * i / rate)));
                if (i >= settle) y.push_back(o);
            }
            const double h = fundamental(y, f, rate);
            const double G = 1.0 / 47e3, Ru = std::max(1e-3, (1 - pres) * 5e3), Rl = std::max(1e-3, pres * 5e3);
            // the network is discretised with the bilinear transform: compare at the warped frequency
            const cd s(0.0, 2.0 * rate * std::tan(kPi * f / rate));
            const cd Z = Ru + Rl / (1.0 + s * Rl * 0.1e-6);
            const double ref = std::abs(std::sqrt(2.0) * G / (G + 1.0 / Z));
            worst = std::max(worst, std::abs(20.0 * std::log10(h / ref)));
        }
    }
    report("H(jw) of the drawn network (bilinear) within 0.01 dB", worst < 0.01, std::to_string(worst) + " dB");
    NFBNetworkBritEL34 n;
    report("DC return of node F = 5k || 47k", std::abs(NFBNetworkBritEL34::dcResistance() - 4519.23) < 0.1,
           std::to_string(NFBNetworkBritEL34::dcResistance()) + " Ohm");
}

struct PowerResult { double watts; bool converged; };
PowerResult fullDrive(PowerampBritEL34::Variant v) {
    constexpr double rate = 192000.0;
    PowerampBritEL34 pa(v);
    pa.prepare(rate);
    BritEL34Preamp pre;
    pre.prepare(rate);
    pre.setNormalCathodeCapacitance(PowerampBritEL34::spec(v).normalCathodeC);
    pre.setLoudness1(1.0);
    pre.reset(pa.getIdlePIRail());
    const int n = int(rate * 1.0);
    double sq = 0.0;
    bool conv = true;
    for (int i = 0; i < n; ++i) {
        pre.setRailVoltage(pa.getPIRail());
        const double x = pre.processSample(0.5 * std::sin(2.0 * kPi * 440.0 * i / rate));
        conv = conv && pre.lastConverged();
        pa.setPreampLoad(pre.supplyCurrent());
        const float y = pa.processSample(float(x));
        if (i >= n / 2) sq += double(y) * y;
    }
    return {sq / (n - n / 2) / 8.0, conv};
}

void testSupplyBiasPower() {
    std::printf("\n--- 4.-6. Supply, bias, output power ---\n");
    const auto& h = PowerampBritEL34::idleOperatingPoint(PowerampBritEL34::Variant::Hundred);
    const auto& f = PowerampBritEL34::idleOperatingPoint(PowerampBritEL34::Variant::Fifty);
    char d[160];
    std::snprintf(d, sizeof d, "100 W: B+ %.1f V, screens %.1f V, PI node %.1f V; 50 W: B+ %.1f V",
                  h.rawAverage, h.screenAverage, h.piAverage, f.rawAverage);
    report("100 W idle B+ inside the reported 460..490 V", h.rawAverage > 460.0 && h.rawAverage < 490.0, d);
    const double p100 = double(h.branch.iAnodeSingle) * h.branch.vAk, p50 = double(f.branch.iAnodeSingle) * f.branch.vAk;
    std::snprintf(d, sizeof d, "100 W: %.2f W at %.1f V bias; 50 W: %.2f W at %.1f V bias", p100, h.vBias, p50, f.vBias);
    report("Idle anode dissipation 17.5 W per EL34", std::abs(p100 - 17.5) < 0.05 && std::abs(p50 - 17.5) < 0.05, d);
    const auto r100 = fullDrive(PowerampBritEL34::Variant::Hundred);
    const auto r50 = fullDrive(PowerampBritEL34::Variant::Fifty);
    std::snprintf(d, sizeof d, "1959: %.1f W, 1987: %.1f W", r100.watts, r50.watts);
    report("Full-drive power in the rated range", r100.watts > 100 && r100.watts < 130 && r50.watts > 50 && r50.watts < 65, d);
    report("Preamp solves converge at full drive", r100.converged && r50.converged, d);
}

// Small-signal level of the full chain at frequency f with the given setup.
template <class Setup>
double chainLevel(double f, Setup setup, double rate = 192000.0) {
    PowerampBritEL34 pa;
    pa.prepare(rate);
    BritEL34Preamp pre;
    pre.prepare(rate);
    setup(pre, pa);
    pre.reset(pa.getIdlePIRail());
    const int settle = int(rate * 0.4), n = int(std::round(rate / f * std::floor(f / 10.0)));
    std::vector<double> y;
    for (int i = 0; i < settle + n; ++i) {
        pre.setRailVoltage(pa.getPIRail());
        const double x = pre.processSample(1.0e-3 * std::sin(2.0 * kPi * f * i / rate));
        pa.setPreampLoad(pre.supplyCurrent());
        const float o = pa.processSample(float(x));
        if (i >= settle) y.push_back(o);
    }
    return 20.0 * std::log10(fundamental(y, f, rate));
}

void testControls() {
    std::printf("\n--- 7. Controls ---\n");
    auto tilt = [](auto setup) {
        return chainLevel(3000.0, setup) - chainLevel(300.0, setup);
    };
    auto lowT = [](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(0.3); p.setTreble(0.1); };
    auto highT = [](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(0.3); p.setTreble(0.9); };
    const double tLow = tilt(lowT), tHigh = tilt(highT);
    report("TREBLE raises 3 kHz against 300 Hz", tHigh > tLow + 3.0, std::to_string(tHigh - tLow) + " dB");
    auto lowB = [](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(0.3); p.setBass(0.1); };
    auto highB = [](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(0.3); p.setBass(0.9); };
    const double b1 = chainLevel(100.0, highB) - chainLevel(100.0, lowB);
    report("BASS raises 100 Hz", b1 > 3.0, std::to_string(b1) + " dB");
    auto lowP = [](BritEL34Preamp& p, PowerampBritEL34& a) { p.setLoudness1(0.3); a.setPresence(0.0f); };
    auto highP = [](BritEL34Preamp& p, PowerampBritEL34& a) { p.setLoudness1(0.3); a.setPresence(1.0f); };
    const double p1 = chainLevel(5000.0, highP) - chainLevel(5000.0, lowP);
    report("PRESENCE raises 5 kHz", p1 > 1.0, std::to_string(p1) + " dB");
    auto vLow = [](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(0.2); };
    auto vFull = [](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(1.0); };
    const double bright = tilt(vLow) - tilt(vFull);
    report("LOUDNESS I low has more treble (bright capacitor)", bright > 3.0, std::to_string(bright) + " dB");
    auto normal = [](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(0.0); p.setLoudness2(0.3); p.setInput(1); };
    const double tn = tilt(normal), tb = tilt([](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(0.3); });
    report("High Treble channel brighter than Normal", tb > tn + 3.0, std::to_string(tb - tn) + " dB");
}

void testRate() {
    std::printf("\n--- 8. Rate independence ---\n");
    auto setup = [](BritEL34Preamp& p, PowerampBritEL34&) { p.setLoudness1(0.4); };
    const double a = chainLevel(1000.0, setup, 96000.0), b = chainLevel(1000.0, setup, 192000.0);
    report("1 kHz level at 96 and 192 kHz within 0.1 dB", std::abs(a - b) < 0.1, std::to_string(a - b) + " dB");
}
} // namespace

int main() {
    std::printf("=== Brit EL34 '69 tests (issue #104) ===\n");
    testToneStack();
    testPreampDC();
    testFeedbackNetwork();
    testSupplyBiasPower();
    testControls();
    testRate();
    std::printf("\nBRIT EL34 SUMMARY: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
