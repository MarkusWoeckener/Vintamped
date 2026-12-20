// Brit KT66 '65 Head (two channels, no tremolo), issue #159.
//
// References, independent of the processing path:
//  1. Tone stack as drawn on the drtube JTM 45 drawing (jtm45tr.gif): an independent complex
//     nodal analysis (270 pF, 250k TREBLE, 56k slope, 2x .02 uF, BASS 1M rheostat, MIDDLE 25k
//     with the .02 uF on its wiper, .02 uF + 1M phase inverter load), driven by an ideal
//     source at the cathode follower, against V(TREBLE wiper) / V(V2b cathode) measured in
//     the time-domain preamp network.
//  2. Preamp DC point: the voltage chart printed on the drawing (V1 plate 220 V, cathode
//     1.6 V; V2a plate 190 V, cathode 1.1 V; cathode follower 190 V; preamp node 310 V),
//     within 10 % (the chart is a typical reading); plus Ohm's law across the printed
//     resistors (one consistent set of currents, no grid current at idle).
//  3. Feedback / PRESENCE network against its analytic H(jw) (27k from the 16 Ohm tap,
//     5k pot with .1 uF on the wiper), evaluated at the bilinear-warped frequency.
//  4. HT supply and phase inverter at idle against the chart: GZ34 cathode 450 V, KT66
//     plate 430 V / screen 440 V, phase inverter node 380 V, PI plates 250 V, PI cathode
//     40 V, within 10 %.
//  5. Bias: idle anode dissipation 17.5 W per KT66 (70 % of 25 W; bias network unreadable).
//  6. KT66 law against the GEC table values (tetrode gm, AB1 push-pull zero-signal currents
//     and 30 W into 8k), and the space-current table against the exact law (< 1e-7).
//  7. Output power at full drive (440 Hz into the 8 Ohm secondary): above the GEC rated
//     30 W and below 55 W (square-wave limit of the pair at the printed B+); every preamp
//     Newton solve converges at full drive.
//  8. Controls: TREBLE, BASS and PRESENCE move the response in the expected direction;
//     LOUDNESS I at a low setting has more treble than at full (100 pF bright capacitor);
//     the High Treble channel is brighter than the Normal channel.
//  9. Rate independence: chain gain at 1 kHz at the plugin's internal rates (176.4 kHz for
//     44.1 / 88.2 kHz hosts, 192 kHz for 48 / 96 kHz) and at 384 kHz agrees within 0.1 dB.
//     The feedback loop is closed with a one-sample delay; with the 27k feedback resistor the
//     loop needs at least 176.4 kHz (at 96 kHz it oscillates at half the sample rate); with
//     oversampling off (48 / 96 kHz) the stage substeps: same level, no oscillation.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/poweramps/PowerampBritKT66Head.h"
#include "dsp/circuits/preamps/BritKT66HeadPreamp.h"
#include "dsp/circuits/pedals/PotTaper.h"

using dsp::circuits::poweramps::NFBNetworkBritKT66Head;
using dsp::circuits::poweramps::PowerampBritKT66Head;
using dsp::circuits::poweramps::TubeKT66;
using dsp::circuits::preamps::BritKT66HeadPreamp;

namespace {
int failures = 0;
void report(const std::string& name, bool ok, const std::string& detail) {
    std::printf("  [%s] %s (%s)\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (!ok) ++failures;
}
constexpr double kPi = std::numbers::pi;
using cd = std::complex<double>;
double rel(double a, double b) { return std::abs(a - b) / std::max(std::abs(b), 1e-12); }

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
    fromSource(0, s * 270e-12);
    fromSource(3, R(56e3));
    adm(0, 1, R((1 - t) * 250e3));
    adm(1, 2, R(t * 250e3));
    adm(3, 2, s * 0.02e-6);
    adm(3, 5, s * 0.02e-6);
    adm(2, 4, R(b * 1e6));
    adm(4, 5, R((1 - m) * 25e3));
    adm(5, -1, R(m * 25e3));
    adm(1, 6, s * 0.02e-6);
    adm(6, -1, R(1e6));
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
            BritKT66HeadPreamp p;
            p.prepare(rate);
            p.setLoudness1(0.15);
            p.setTreble(st.t); p.setBass(st.b); p.setMiddle(st.m);
            p.reset(BritKT66HeadPreamp::kNominalRail);
            const double kdc = p.nodeVoltage(BritKT66HeadPreamp::K2B);
            const int settle = int(rate * 0.3);
            const int n = int(std::round(rate / f * std::max(1.0, std::floor(f / 10.0))));
            std::vector<double> in, out;
            for (int i = 0; i < settle + n; ++i) {
                (void)p.processSample(2.0e-3 * std::sin(2.0 * kPi * f * i / rate));
                if (i >= settle) {
                    in.push_back(p.nodeVoltage(BritKT66HeadPreamp::K2B) - kdc);
                    out.push_back(p.nodeVoltage(BritKT66HeadPreamp::TW));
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
    std::printf("\n--- 2. Preamp DC point against the printed voltage chart ---\n");
    using P = BritKT66HeadPreamp;
    const double rail = PowerampBritKT66Head::idleOperatingPoint().piAverage;
    P p;
    p.prepare(192000.0);
    p.reset(rail);
    const double vs = p.nodeVoltage(P::VS);
    const double iB = (vs - p.nodeVoltage(P::PB)) / 100e3, iN = (vs - p.nodeVoltage(P::PN)) / 100e3;
    const double k1 = p.nodeVoltage(P::K1) / 820.0;
    const double i2 = (vs - p.nodeVoltage(P::P2A)) / 100e3, k2 = p.nodeVoltage(P::K2A) / 820.0;
    const double iCF = p.nodeVoltage(P::K2B) / 100e3;
    const double iSup = (rail - vs) / 10e3;
    char d[220];
    std::snprintf(d, sizeof d, "V1 plate %.1f V, cathode %.2f V; V2a plate %.1f V, cathode %.2f V; CF %.1f V; node %.1f V",
                  p.nodeVoltage(P::PB), p.nodeVoltage(P::K1), p.nodeVoltage(P::P2A), p.nodeVoltage(P::K2A),
                  p.nodeVoltage(P::K2B), vs);
    report("Plate currents equal cathode currents (shared V1 cathode)",
           rel(iB + iN, k1) < 1e-4 && rel(i2, k2) < 1e-4, d);
    report("Supply resistor carries the stage currents", rel(iSup, iB + iN + i2 + iCF) < 1e-4,
           std::to_string(iSup * 1e3) + " mA");
    const bool chart = rel(p.nodeVoltage(P::PB), 220.0) < 0.10 && rel(p.nodeVoltage(P::K1), 1.6) < 0.10 &&
                       rel(p.nodeVoltage(P::P2A), 190.0) < 0.10 && rel(p.nodeVoltage(P::K2A), 1.1) < 0.10 &&
                       rel(p.nodeVoltage(P::K2B), 190.0) < 0.10 && rel(vs, 310.0) < 0.10;
    report("Preamp voltages within 10 % of the chart", chart, d);
}

void testFeedbackNetwork() {
    std::printf("\n--- 3. Feedback / PRESENCE network ---\n");
    constexpr double rate = 192000.0;
    double worst = 0.0;
    for (double pres : {0.0, 0.5, 1.0}) {
        for (double f : {100.0, 2000.0, 8000.0}) {
            NFBNetworkBritKT66Head n;
            n.prepare(rate);
            n.setPresence(float(pres));
            const int settle = int(rate * 0.05), len = int(rate * 0.1);
            std::vector<double> y;
            for (int i = 0; i < settle + len; ++i) {
                const float o = n.processSample(float(std::sin(2.0 * kPi * f * i / rate)));
                if (i >= settle) y.push_back(o);
            }
            const double h = fundamental(y, f, rate);
            const double G = 1.0 / 27e3, Ru = std::max(1e-3, (1 - pres) * 5e3), Rl = std::max(1e-3, pres * 5e3);
            const cd s(0.0, 2.0 * rate * std::tan(kPi * f / rate));
            const cd Z = Ru + Rl / (1.0 + s * Rl * 0.1e-6);
            const double ref = std::abs(std::sqrt(2.0) * G / (G + 1.0 / Z));
            worst = std::max(worst, std::abs(20.0 * std::log10(h / ref)));
        }
    }
    report("H(jw) of the drawn network (bilinear) within 0.01 dB", worst < 0.01, std::to_string(worst) + " dB");
    report("DC return of node F = 5k || 27k", std::abs(NFBNetworkBritKT66Head::dcResistance() - 4218.75) < 0.1,
           std::to_string(NFBNetworkBritKT66Head::dcResistance()) + " Ohm");
}

void testIdle() {
    std::printf("\n--- 4.-5. Supply, phase inverter and bias at idle ---\n");
    const auto& h = PowerampBritKT66Head::idleOperatingPoint();
    PowerampBritKT66Head pa;
    pa.prepare(192000.0);
    const auto& pi = pa.getPhaseInverter();
    char d[220];
    std::snprintf(d, sizeof d, "GZ34 %.1f V, node %.1f V, screens %.1f V, PI node %.1f V, PI plates %.1f / %.1f V, PI cathode %.1f V",
                  h.rawAverage, h.screenAverage, h.vScreen, h.piAverage, pi.getVp1DC(), pi.getVp2DC(), pi.getVtDC());
    report("HT supply within 10 % of the chart (450 / 430 / 440 / 380 V)",
           rel(h.rawAverage, 450.0) < 0.10 && rel(h.screenAverage, 430.0) < 0.10 &&
           rel(h.vScreen, 440.0) < 0.10 && rel(h.piAverage, 380.0) < 0.10, d);
    report("Phase inverter within 10 % of the chart (plates 250 V, cathode 40 V)",
           rel(pi.getVp1DC(), 250.0) < 0.10 && rel(pi.getVp2DC(), 250.0) < 0.10 && rel(pi.getVtDC(), 40.0) < 0.10, d);
    const double pd = h.ia * h.screenAverage;
    std::snprintf(d, sizeof d, "%.2f W at %.2f V bias, Ia %.1f mA, Ig2 %.2f mA", pd, h.vBias, h.ia * 1e3, h.is * 1e3);
    report("Idle anode dissipation 17.5 W per KT66", std::abs(pd - 17.5) < 0.05, d);
}

void testValveLaw() {
    std::printf("\n--- 6. KT66 law against the GEC table values ---\n");
    // Tetrode characteristic: Va 250, Vg2 250, Vg1 -15: gm 7 mA/V.
    const auto t = TubeKT66::evaluate(-15.0, 250.0, 250.0);
    report("Tetrode gm 7 mA/V within 5 %", rel(t.gm, 7.0e-3) < 0.05, std::to_string(t.gm * 1e3) + " mA/V");
    // AB1 push-pull, zero signal: Va 415, Vg2 300, Vg1 -27: Ia 2x 52 mA, Ig2 2x 2.5 mA.
    const auto z = TubeKT66::evaluate(-27.0, 300.0, 415.0);
    char d[120];
    std::snprintf(d, sizeof d, "Ia %.1f mA, Ig2 %.2f mA", z.ia * 1e3, z.ig2 * 1e3);
    report("AB1 zero-signal currents within 5 %", rel(z.ia, 52e-3) < 0.05 && rel(z.ig2, 2.5e-3) < 0.05, d);
    double worst = 0.0;
    for (double e = TubeKT66::SpaceTable::kLo; e < TubeKT66::SpaceTable::kHi; e += 0.0137) {
        double a, da, b, db;
        TubeKT66::SpaceTable::instance().eval(e, a, da);
        TubeKT66::spaceCurrentExact(e, b, db);
        if (b > 1e-6) worst = std::max(worst, std::abs(a - b) / b);
    }
    report("Space-current table within 1e-7 of the exact law", worst < 1e-7, std::to_string(worst));
}

struct PowerResult { double watts; bool converged; int maxIter; };
PowerResult fullDrive() {
    constexpr double rate = 192000.0;
    PowerampBritKT66Head pa;
    pa.prepare(rate);
    BritKT66HeadPreamp pre;
    pre.prepare(rate);
    pre.setLoudness1(1.0);
    pre.reset(pa.getIdlePIRail());
    const int n = int(rate * 1.0);
    double sq = 0.0;
    bool conv = true;
    int it = 0;
    for (int i = 0; i < n; ++i) {
        pre.setRailVoltage(pa.getPIRail());
        const double x = pre.processSample(0.5 * std::sin(2.0 * kPi * 440.0 * i / rate));
        conv = conv && pre.lastConverged();
        pa.setPreampLoad(pre.supplyCurrent());
        const float y = pa.processSample(float(x));
        it = std::max(it, pa.lastIterations());
        if (i >= n / 2) sq += double(y) * y;
    }
    return {sq / (n - n / 2) / 8.0, conv, it};
}

void testPower() {
    std::printf("\n--- 7. Output power at full drive ---\n");
    const auto r = fullDrive();
    char d[120];
    std::snprintf(d, sizeof d, "%.1f W, output-stage Newton at most %d iterations", r.watts, r.maxIter);
    report("Full-drive power between 30 and 55 W", r.watts > 30.0 && r.watts < 55.0, d);
    report("Preamp solves converge at full drive", r.converged, d);
}

template <class Setup>
double chainLevel(double f, Setup setup, double rate = 192000.0) {
    PowerampBritKT66Head pa;
    pa.prepare(rate);
    BritKT66HeadPreamp pre;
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

using Pre = BritKT66HeadPreamp;
using Pa = PowerampBritKT66Head;

void testControls() {
    std::printf("\n--- 8. Controls ---\n");
    auto tilt = [](auto setup) { return chainLevel(3000.0, setup) - chainLevel(300.0, setup); };
    const double tLow = tilt([](Pre& p, Pa&) { p.setLoudness1(0.3); p.setTreble(0.1); });
    const double tHigh = tilt([](Pre& p, Pa&) { p.setLoudness1(0.3); p.setTreble(0.9); });
    report("TREBLE raises 3 kHz against 300 Hz", tHigh > tLow + 3.0, std::to_string(tHigh - tLow) + " dB");
    const double b1 = chainLevel(100.0, [](Pre& p, Pa&) { p.setLoudness1(0.3); p.setBass(0.9); })
                    - chainLevel(100.0, [](Pre& p, Pa&) { p.setLoudness1(0.3); p.setBass(0.1); });
    report("BASS raises 100 Hz", b1 > 3.0, std::to_string(b1) + " dB");
    const double p1 = chainLevel(5000.0, [](Pre& p, Pa& a) { p.setLoudness1(0.3); a.setPresence(1.0f); })
                    - chainLevel(5000.0, [](Pre& p, Pa& a) { p.setLoudness1(0.3); a.setPresence(0.0f); });
    report("PRESENCE raises 5 kHz", p1 > 1.0, std::to_string(p1) + " dB");
    const double bright = tilt([](Pre& p, Pa&) { p.setLoudness1(0.2); }) - tilt([](Pre& p, Pa&) { p.setLoudness1(1.0); });
    report("LOUDNESS I low has more treble (bright capacitor)", bright > 3.0, std::to_string(bright) + " dB");
    const double tn = tilt([](Pre& p, Pa&) { p.setLoudness1(0.0); p.setLoudness2(0.3); p.setInput(1); });
    const double tb = tilt([](Pre& p, Pa&) { p.setLoudness1(0.3); });
    report("High Treble channel brighter than Normal", tb > tn + 3.0, std::to_string(tb - tn) + " dB");
}

void testRate() {
    std::printf("\n--- 9. Rate independence ---\n");
    auto setup = [](Pre& p, Pa&) { p.setLoudness1(0.4); };
    const double a = chainLevel(1000.0, setup, 176400.0), b = chainLevel(1000.0, setup, 192000.0),
                 c = chainLevel(1000.0, setup, 384000.0);
    report("1 kHz level at 176.4, 192 and 384 kHz within 0.1 dB", std::abs(a - b) < 0.1 && std::abs(c - b) < 0.1,
           std::to_string(a - b) + " / " + std::to_string(c - b) + " dB");
    // Oversampling off: the stage runs substeps up to >= 176.4 kHz internally.
    const double d48 = chainLevel(1000.0, setup, 48000.0), d96 = chainLevel(1000.0, setup, 96000.0);
    report("Oversampling off: 1 kHz level at 48 / 96 kHz within 0.2 dB of 192 kHz",
           std::abs(d48 - b) < 0.2 && std::abs(d96 - b) < 0.2,
           std::to_string(d48 - b) + " / " + std::to_string(d96 - b) + " dB");
    // No oscillation at half the host rate: alternating-sample content stays far below the tone.
    for (double rate : {48000.0, 96000.0}) {
        PowerampBritKT66Head pa;
        pa.prepare(rate);
        double sq = 0.0, alt = 0.0;
        const int n = int(rate * 0.5);
        float prev = 0.0f;
        for (int i = 0; i < n; ++i) {
            const float y = pa.processSample(float(0.01 * std::sin(2.0 * kPi * 440.0 * i / rate)));
            if (i > n / 2) { sq += double(y) * y; alt += 0.25 * double(y - prev) * (y - prev); }
            prev = y;
        }
        const double ratio = std::sqrt(alt / sq);
        report("Oversampling off: no oscillation at half the rate, " + std::to_string(int(rate)) + " Hz",
               ratio < 0.1, "difference / signal " + std::to_string(ratio));
    }
}
} // namespace

int main() {
    std::printf("=== Brit KT66 '65 Head tests (issue #159) ===\n");
    testToneStack();
    testPreampDC();
    testFeedbackNetwork();
    testIdle();
    testValveLaw();
    testPower();
    testControls();
    testRate();
    std::printf("\nBRIT KT66 HEAD SUMMARY: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
