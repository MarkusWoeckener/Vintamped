// Verification of the complete AB763 Deluxe Reverb path (issues #13 and #14):
// AB763 supply, 12AT7 phase inverter with 6V6 output loop, coupled preamp
// network and the RigManager routing. Component sources and remaining model
// boundaries: docs/ab763-component-map.md.
#include "dsp/circuits/AB763Amplifier.h"
#include "dsp/circuits/RigManager.h"
#include "dsp/wdf/TriodeKorenSmooth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

using namespace dsp::circuits;
namespace pa = dsp::circuits::poweramps;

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
std::string sci(double v) {
    char b[64];
    std::snprintf(b, sizeof b, "%.2e", v);
    return b;
}
constexpr double kRate = 192000.0;   // 48 kHz host x 4 oversampling
constexpr double kPi = std::numbers::pi;

struct Averages { double a = 0, b = 0, c = 0, d = 0; };
Averages averageRails(AB763Amplifier& amp, preamps::BlackfacePreamp& pre, double seconds) {
    Averages s;
    const int n = static_cast<int>(kRate * seconds);
    for (int i = 0; i < n; ++i) {
        (void)amp.processSample(0.0f, 0.0f, pre);
        const auto r = amp.getSupply().getRails();
        s.a += r.plate; s.b += r.screen; s.c += r.phaseInverter; s.d += r.preamp;
    }
    s.a /= n; s.b /= n; s.c /= n; s.d /= n;
    return s;
}

// ---------------------------------------------------------------------------
// 1. Supply: independent dense reference (full nodes A, B, C, D and choke
//    current, finite-difference Newton, no ladder elimination).
// ---------------------------------------------------------------------------
struct SupplyReference {
    double fs, phase = 0;
    pa::AB763PowerSupply::Parameters p;
    std::array<double, 5> x{};       // A B C D iL
    std::array<double, 4> v{}, i{};  // capacitor voltage/current
    double il = 0, vl = 0;
    std::array<double, 5> residual(const std::array<double, 5>& y, const pa::AB763PowerSupply::Loads& L) const {
        const double cap[4] = {32e-6, 16e-6, 16e-6, 16e-6};
        std::array<double, 4> ic{};
        for (int k = 0; k < 4; ++k) ic[k] = 2 * fs * cap[k] * (y[k] - v[k]) - i[k];
        const double ac = p.highVoltageRms * std::sqrt(2.0) * p.mainsRms / 117.0 * std::sin(phase + 2 * kPi * p.mainsHz / fs);
        const double rect = pa::TweedPowerSupply::gz34Anode(ac - y[0], p.windingResistance).current +
                            pa::TweedPowerSupply::gz34Anode(-ac - y[0], p.windingResistance).current;
        return {ic[0] - rect + y[4] + L.plate,
                ic[1] - y[4] + (y[1] - y[2]) / 10e3 + L.screen,
                ic[2] + (y[2] - y[1]) / 10e3 + (y[2] - y[3]) / 10e3 + L.phaseInverter,
                ic[3] + (y[3] - y[2]) / 10e3 + L.preamp,
                // trapezoidal choke: (vL_n + vL_{n-1})/2 = L (i_n - i_{n-1}) fs + R (i_n + i_{n-1})/2
                0.5 * ((y[0] - y[1]) + vl) - p.chokeHenries * fs * (y[4] - il) - p.chokeResistance * 0.5 * (y[4] + il)};
    }
    void step(const pa::AB763PowerSupply::Loads& L) {
        for (int iter = 0; iter < 60; ++iter) {
            auto r = residual(x, L);
            double err = 0;
            for (int k = 0; k < 4; ++k) err = std::max(err, std::abs(r[k]));
            err = std::max(err, std::abs(r[4]) * 1e-3);
            if (err < 1e-12) break;
            std::array<std::array<double, 5>, 5> j{};
            for (int k = 0; k < 5; ++k) {
                auto hi = x, lo = x;
                const double h = k < 4 ? 1e-6 : 1e-9;
                hi[k] += h; lo[k] -= h;
                const auto a = residual(hi, L), b = residual(lo, L);
                for (int m = 0; m < 5; ++m) j[m][k] = (a[m] - b[m]) / (2 * h);
            }
            std::array<double, 5> d{};
            for (int k = 0; k < 5; ++k) d[k] = -r[k];
            for (int c = 0; c < 5; ++c) {
                int pv = c;
                for (int m = c + 1; m < 5; ++m) if (std::abs(j[m][c]) > std::abs(j[pv][c])) pv = m;
                std::swap(j[c], j[pv]); std::swap(d[c], d[pv]);
                for (int m = c + 1; m < 5; ++m) {
                    const double q = j[m][c] / j[c][c];
                    for (int k = c; k < 5; ++k) j[m][k] -= q * j[c][k];
                    d[m] -= q * d[c];
                }
            }
            for (int c = 4; c >= 0; --c) {
                double t = d[c];
                for (int k = c + 1; k < 5; ++k) t -= j[c][k] * d[k];
                d[c] = t / j[c][c];
            }
            for (int k = 0; k < 5; ++k) x[k] += d[k];
        }
        const double cap[4] = {32e-6, 16e-6, 16e-6, 16e-6};
        for (int k = 0; k < 4; ++k) { i[k] = 2 * fs * cap[k] * (x[k] - v[k]) - i[k]; v[k] = x[k]; }
        il = x[4]; vl = x[0] - x[1];
        phase += 2 * kPi * p.mainsHz / fs;
        if (phase >= 2 * kPi) phase -= 2 * kPi;
    }
};

void testSupplyAgainstDenseReference() {
    pa::AB763PowerSupply product;
    product.prepare(kRate);
    const pa::AB763PowerSupply::Rails start{419.0, 417.0, 332.0, 279.0, -35.0};
    const double il0 = 0.012;
    product.reset(start, il0, 0.0);
    SupplyReference ref{kRate};
    ref.p = product.getParameters();
    ref.x = {start.plate, start.screen, start.phaseInverter, start.preamp, il0};
    ref.v = {start.plate, start.screen, start.phaseInverter, start.preamp};
    ref.il = il0; ref.vl = start.plate - start.screen;
    double worst = 0, worstChoke = 0;
    bool converged = true;
    const int n = static_cast<int>(kRate * 0.25);
    for (int k = 0; k < n; ++k) {
        // Idle, then a full-drive load step (plates 44 -> 110 mA, screens x3).
        const bool heavy = k > n / 3 && k < 2 * n / 3;
        const pa::AB763PowerSupply::Loads L{heavy ? 0.110 : 0.044, heavy ? 0.016 : 0.0055, 0.0032, 0.0051};
        const auto r = product.processSample(L);
        converged = converged && product.converged();
        ref.step(L);
        worst = std::max({worst, std::abs(r.plate - ref.x[0]), std::abs(r.screen - ref.x[1]),
                          std::abs(r.phaseInverter - ref.x[2]), std::abs(r.preamp - ref.x[3])});
        worstChoke = std::max(worstChoke, std::abs(product.getChokeCurrent() - ref.x[4]));
    }
    check(converged, "AB763 supply: rectifier Newton converges every sample");
    check(worst < 1e-6 && worstChoke < 1e-9, "AB763 supply matches independent dense MNA reference (0.25 s, load step)",
          "max node error " + fmt(worst * 1e6, 4) + " uV, choke " + fmt(worstChoke * 1e9, 4) + " nA");
}

// The PI Newton uses the 6V6GT law with a tabulated space current; it must stay
// within 1e-7 (current) and 1e-5 (slope) of the exact law.
void testTabulated6V6Law() {
    double worst = 0, worstSlope = 0;
    const auto& t = pa::Tube6V6GT::SpaceTable::instance();
    for (double e = -45.0; e < 75.0; e += 0.0037) {
        double a, da, b, db;
        pa::Tube6V6GT::spaceCurrentExact(e, a, da);
        t.eval(e, b, db);
        worst = std::max(worst, std::abs(a - b) / std::max(a, 1e-6));
        worstSlope = std::max(worstSlope, std::abs(da - db) / std::max(std::abs(da), 1e-5));
    }
    check(worst < 1e-7 && worstSlope < 1e-5, "Tabulated 6V6GT space current matches the exact law",
          "current " + std::to_string(worst) + ", slope " + std::to_string(worstSlope) + " (relative)");
}

// Issue #48: the AB763 triodes use the C1 Koren evaluator; it must match the exact
// law (libm) within 1e-7 relative in current and 1e-6 in both slopes.
void testSmoothKorenLaw() {
    const dsp::wdf::TriodeKorenParameters sets[2] = {dsp::wdf::make12AX7Params(), pa::make12AT7SectionParams()};
    for (int s = 0; s < 2; ++s) {
        const dsp::wdf::TriodeKorenSmooth tube(sets[s]);
        double wI = 0, wG = 0, wP = 0;
        for (double vg = -40.0; vg <= 8.0; vg += 0.0371)
            for (double vp = 0.05; vp <= 700.0; vp += vp < 20 ? 0.0613 : 0.977) {
                double a, ga, pa_, b, gb, pb;
                tube.evalExact(vg, vp, a, ga, pa_);
                tube.eval(vg, vp, b, gb, pb);
                if (a < 1e-15) continue;
                wI = std::max(wI, std::abs(a - b) / a);
                wG = std::max(wG, std::abs(ga - gb) / std::max(std::abs(ga), 1e-12));
                // gp can cross zero (positive grid, low anode): scale by the 1/rp of the point
                wP = std::max(wP, std::abs(pa_ - pb) / std::max(std::abs(pa_), 1e-3 * std::abs(ga)));
            }
        check(wI < 1e-7 && wG < 1e-6 && wP < 1e-6,
              std::string("C1 Koren evaluator matches the exact law (") + (s ? "12AT7 PI" : "12AX7") + ")",
              "Ia " + sci(wI) + ", gm " + sci(wG) + ", gp " + sci(wP) + " (relative)");
    }
}

// Issue #48: small-signal distortion at the PI input must not depend on where the
// operating point sits in a table cell. Vibrato channel, VOLUME 0.3, 10 mV / 1 kHz,
// Thevenin voltage at the PI grid, node D swept 270 ... 285 V in 0.25 V steps.
struct Harmonics { double h1 = 0, k2 = 0, k3 = 0; };
Harmonics preampHarmonics(double vd) {
    preamps::BlackfacePreamp pre;
    pre.setVolume(0.3f);
    pre.setReverb(0.0f);
    pre.setTremolo(0.5f, 0.0f, false);
    pre.setInputChannel(0);
    pre.prepare(kRate);
    pre.setNominalSupplyVoltage(vd);
    pre.setSupplyVoltage(vd);
    const int period = static_cast<int>(kRate / 1000.0);
    const int settle = period * 300, measure = period * 50;
    double re[4]{}, im[4]{};
    for (int n = 0; n < settle + measure; ++n) {
        const double ph = 2.0 * kPi * 1000.0 * n / kRate;
        (void)pre.processSample(static_cast<float>(0.01 * std::sin(ph)));
        if (n < settle) continue;
        const double y = pre.getPIGridSourceVoltage();
        for (int h = 1; h <= 3; ++h) { re[h] += y * std::cos(h * ph); im[h] += y * std::sin(h * ph); }
    }
    auto mag = [&](int h) { return 2.0 * std::hypot(re[h], im[h]) / measure; };
    return {mag(1), mag(2) / mag(1), mag(3) / mag(1)};
}

void testSupplyIndependentSmallSignal() {
    std::vector<Harmonics> r;
    double k2min = 1, k2max = 0, k3max = 0, gmin = 1e9, gmax = 0, curv = 0;
    for (double vd = 270.0; vd <= 285.0 + 1e-9; vd += 0.25) {
        r.push_back(preampHarmonics(vd));
        const auto& h = r.back();
        k2min = std::min(k2min, h.k2); k2max = std::max(k2max, h.k2); k3max = std::max(k3max, h.k3);
        gmin = std::min(gmin, h.h1); gmax = std::max(gmax, h.h1);
    }
    // Smoothness: second difference of k2 over 0.25 V steps (a 2 V table ripple shows as
    // second differences of the order of the k2 swing itself).
    for (size_t i = 1; i + 1 < r.size(); ++i) curv = std::max(curv, std::abs(r[i + 1].k2 - 2 * r[i].k2 + r[i - 1].k2));
    std::cout << "    node D 270/277.8/285 V: k2 " << fmt(100 * r.front().k2, 3) << " / " << fmt(100 * r[31].k2, 3) << " / "
              << fmt(100 * r.back().k2, 3) << " %, k3 max " << fmt(100 * k3max, 3) << " %\n";
    check(k2max - k2min < 0.002 && curv < 5e-5 && k3max < 0.002,
          "Small-signal k2/k3 at the PI input are smooth over node D 270-285 V (#48)",
          "k2 " + fmt(100 * k2min, 3) + "-" + fmt(100 * k2max, 3) + " %, max 2nd diff " + fmt(100 * curv, 4) +
          " %, k3 max " + fmt(100 * k3max, 3) + " %");
    check((gmax - gmin) / gmin < 0.03, "Small-signal gain varies smoothly with node D (#48)",
          fmt(gmin, 4) + " ... " + fmt(gmax, 4) + " V");
}

// 6V6GT law against the RCA table values it was fitted to (docs/reference-data/6v6gt-rca).
void test6V6AgainstRCA() {
    struct Row { double va, vs, vg, ia, gm; };
    const Row rows[] = {{180, 180, -8.5, 0.029, 0.0037}, {250, 250, -12.5, 0.045, 0.0041}, {315, 225, -13.0, 0.034, 0.00375}};
    double worstI = 0, worstG = 0;
    for (const auto& r : rows) {
        const auto x = pa::Tube6V6GT::evaluate(r.vg, r.vs, r.va);
        worstI = std::max(worstI, std::abs(x.ia / r.ia - 1));
        worstG = std::max(worstG, std::abs(x.gm / r.gm - 1));
    }
    // Push-pull zero-signal pair currents (class AB1 rows).
    const double ab1 = 2 * pa::Tube6V6GT::evaluate(-15.0, 250, 250).ia, ab2 = 2 * pa::Tube6V6GT::evaluate(-19.0, 285, 285).ia;
    worstI = std::max({worstI, std::abs(ab1 / 0.070 - 1), std::abs(ab2 / 0.070 - 1)});
    check(worstI < 0.035 && worstG < 0.07, "6V6GT law vs RCA table: zero-signal anode currents within 3.5 %, gm within 7 %",
          "Ia " + fmt(100 * worstI, 2) + " %, gm " + fmt(100 * worstG, 2) + " %");
    // Anode current must not depend on anode voltage below 0 V (no reverse current) and knee is monotone.
    double prev = -1; bool mono = true;
    for (double va = -20; va < 450; va += 0.5) { const double i = pa::Tube6V6GT::evaluate(-10, 300, va).ia; mono = mono && i >= prev - 1e-15 && i >= 0; prev = i; }
    check(mono, "6V6GT anode current non-negative and monotone in the anode voltage");
}

// ---------------------------------------------------------------------------
// 2. Quiescent supply voltages against the Fender AB763 Deluxe Reverb chart
//    (R. Robinette annotation: A ~420, B 415, C 325, D 280, bias -35 V).
//    Only A is fitted (transformer winding resistance); B, C, D are predictions
//    from the stage currents. Fender charts carry +-20 %; the gate here is 5 %.
// ---------------------------------------------------------------------------
void testIdleRails() {
    preamps::BlackfacePreamp pre;
    pre.prepare(kRate);
    AB763Amplifier amp;
    amp.prepare(kRate);
    amp.reset(pre);
    const auto avg = averageRails(amp, pre, 2.0 / 60.0);
    auto within = [](double v, double ref, double tol) { return std::abs(v - ref) <= tol * ref; };
    check(within(avg.a, 420.0, 0.02), "Node A (6V6 plates) at chart 420 V (fitted node)", fmt(avg.a, 1) + " V");
    check(within(avg.b, 415.0, 0.05), "Node B (screens) vs chart 415 V", fmt(avg.b, 1) + " V");
    check(within(avg.c, 325.0, 0.05), "Node C (PI) vs chart 325 V", fmt(avg.c, 1) + " V");
    check(within(avg.d, 280.0, 0.05), "Node D (preamp) vs chart 280 V", fmt(avg.d, 1) + " V");
    // Bias network: wiper set to the printed -35 V (service adjustment), filter node predicted.
    double w = 0, f = 0, wmin = 1e9, wmax = -1e9;
    const int n = static_cast<int>(kRate / 60.0) * 4;
    for (int k = 0; k < n; ++k) {
        (void)amp.processSample(0.0f, 0.0f, pre);
        const auto& b = amp.getBiasSupply();
        w += b.getBias(); f += b.getFilter();
        wmin = std::min(wmin, b.getBias()); wmax = std::max(wmax, b.getBias());
    }
    w /= n; f /= n;
    check(std::abs(w + 35.0) < 0.1, "Bias wiper at the schematic's -35 V (bias pot set like a service adjustment)",
          fmt(w, 2) + " V, pot " + fmt(amp.getBiasSupply().getPotPosition(), 3) + ", ripple " + fmt((wmax - wmin) * 1e3, 0) + " mV pp");
    check(f < -48.0 && f > -66.0, "Bias filter node vs printed -55 V tremolo tap (prediction, +-20 % chart tolerance)",
          fmt(f, 1) + " V");
    const double ip = amp.getQuiescentPlateCurrent();
    check(ip > 0.015 && ip < 0.035, "6V6 idle plate current per tube in a fixed-bias Deluxe range (15..35 mA)",
          fmt(ip * 1e3, 2) + " mA, screen " + fmt(amp.getQuiescentScreenCurrent() * 1e3, 2) + " mA");
    const double pd = ip * (avg.a - 214.0 * ip);
    check(pd < 12.0 * 1.0, "6V6 idle anode dissipation within the 12 W rating", fmt(pd, 2) + " W");
}

// ---------------------------------------------------------------------------
// 3. Phase inverter DC: KCL closure, input grid at the tail voltage, balance
//    of the 82k/100k plates.
// ---------------------------------------------------------------------------
void testPhaseInverterDC() {
    pa::PhaseInverterAB763 pi;
    pi.prepare(kRate);
    pi.reset(325.0, -35.0);
    const auto& d = pi.getDC();
    check(pi.converged(), "PI DC solve converged", "residual " + fmt(pi.getResidualAmps() * 1e12, 3) + " pA");
    check(std::abs(d.grid1 - d.tail) < 1e-6 && std::abs(d.grid2 - d.tail) < 1e-6,
          "Both 1M grid returns sit at the tail junction voltage", "tail " + fmt(d.tail, 2) + " V");
    const double ia = (325.0 - d.plate1) / 82e3 + (325.0 - d.plate2) / 100e3;
    const double itail = (d.tail - d.feedback) / 22e3;
    const double ik = (d.cathode - d.tail) / 470.0;
    check(std::abs(ia - itail) < 1e-9 && std::abs(ia - ik) < 1e-9, "Plate, cathode and tail currents agree (KCL)",
          fmt(ia * 1e3, 4) + " mA");
    check(std::abs(d.plate1 - d.plate2) < 0.05 * d.plate1, "82k/100k plates balance the long-tailed pair (<5 %)",
          fmt(d.plate1, 1) + " / " + fmt(d.plate2, 1) + " V");
    check(d.power1 == -35.0 && d.power2 == -35.0, "6V6 grids at the bias rail at idle");
}

// ---------------------------------------------------------------------------
// 4. Speaker feedback is negative and closed without delay: the closed-loop
//    gain at 1 kHz is lower than the open-loop gain (secondary held at 0 V in
//    the PI), and the closed loop solves every sample.
// ---------------------------------------------------------------------------
void testNegativeFeedback() {
    auto run = [](bool closed) {
        pa::PhaseInverterAB763 pi;
        pi.prepare(kRate);
        pi.reset(325.0, -35.0);
        pa::OutputTransformerFluxCore ot(6600.0f, 8.0f, AB763Amplifier::kPrimaryInductance, AB763Amplifier::coreKneeFluxLinkage());
        ot.prepare(kRate);
        double peak = 0;
        bool ok = true;
        const int n = static_cast<int>(kRate * 0.05);
        for (int k = 0; k < n; ++k) {
            const double src = 0.05 * std::sin(2 * kPi * 1000.0 * k / kRate);
            pa::PhaseInverterAB763::OutputLoop L;
            L.plateSupply = 410.0; L.screenA = L.screenB = 405.0;
            L.lpState = ot.getLowpassState(); L.lpCoeff = ot.getLowpassCoeff();
            L.turns = ot.getTurnsRatio(); L.invTurns = 1.0 / L.turns; L.copperHalf = 214.0;
            L.core = ot.loopState();
            double out;
            if (closed) {
                const auto& r = pi.solveClosedLoop(src, 100e3, 325.0, -35.0, L);
                out = r.secondary;
                ot.commitLoop(pi.getOutputState().lambda, pi.getOutputState().primary, out);
            } else {
                const auto& r = pi.solveTrial(src, 100e3, 0.0, 325.0, -35.0);
                const auto a = pa::Tube6V6GT::solveLoaded(r.powerVgk1, 405.0, 410.0, 214.0, -1.0, false);
                const auto b = pa::Tube6V6GT::solveLoaded(r.powerVgk2, 405.0, 410.0, 214.0, -1.0, false);
                out = ot.processSample(static_cast<float>(b.ia), static_cast<float>(a.ia));
            }
            ok = ok && pi.converged();
            pi.commit();
            if (k > n / 2) peak = std::max(peak, std::abs(out));
        }
        return std::make_pair(peak, ok);
    };
    const auto open = run(false), closed = run(true);
    check(open.second && closed.second, "PI/output loop converges every sample (open and closed)");
    const double ratio = open.first / std::max(closed.first, 1e-12);
    check(ratio > 1.2 && ratio < 10.0, "820R/47R feedback is negative (open/closed gain ratio)",
          "open " + fmt(open.first, 3) + " V, closed " + fmt(closed.first, 3) + " V, ratio " + fmt(ratio, 2));
}

// ---------------------------------------------------------------------------
// 5. Complete amp: sag from the supply under full drive, recovery, idle hum,
//    PI input-grid consistency and no period-2 residue after a burst.
// ---------------------------------------------------------------------------
void testCompleteAmp() {
    preamps::BlackfacePreamp pre;
    pre.prepare(kRate);
    pre.setVolume(0.6f);
    // Reverb pedal closed (V4a grid grounded): with it open the 4AB3C1B tail of the
    // full-drive burst bleeds through the shared V4a/V4b cathode even at REVERB 0 and its
    // 4 kHz spring content shows up in the second difference below. The period-2 check
    // with the tank running is in test_ab763_channels.cpp (Nyquist bin).
    pre.setReverbFootswitch(false);
    AB763Amplifier amp;
    amp.prepare(kRate);
    amp.reset(pre);
    const auto idle = averageRails(amp, pre, 2.0 / 60.0);

    // Hum at idle. 120 Hz: HV supply ripple (full-wave GZ34), measured with the
    // bias supply held ripple-free (diagnostic switch), because the bias
    // sawtooth has its own 120 Hz harmonic. 60 Hz: the half-wave bias supply
    // (one 25 uF after the diode, as on the schematic) reaches both 6V6 grids
    // through the 220k returns; the PI's unequal 82k/100k plates make part of it
    // differential. That is a property of the original circuit, gated as a
    // prediction (about -55 dB below the rated output voltage).
    auto hum = [&](bool idealBias, double& h60, double& h120, double& peak) {
        preamps::BlackfacePreamp p2;
        p2.prepare(kRate);
        p2.setVolume(0.6f);
        p2.setReverbFootswitch(false);
        AB763Amplifier a2;
        auto bp = a2.getBiasSupplyMutable().getParameters();
        bp.ideal = idealBias;
        a2.getBiasSupplyMutable().setParameters(bp);
        a2.prepare(kRate);
        a2.reset(p2);
        (void)averageRails(a2, p2, 0.2);
        const int n = static_cast<int>(kRate * 0.5);
        double re = 0, im = 0, re60 = 0, im60 = 0;
        peak = 0;
        for (int k = 0; k < n; ++k) {
            const double y = a2.processSample(0.0f, 0.0f, p2);
            re += y * std::cos(2 * kPi * 120.0 * k / kRate);
            im += y * std::sin(2 * kPi * 120.0 * k / kRate);
            re60 += y * std::cos(2 * kPi * 60.0 * k / kRate);
            im60 += y * std::sin(2 * kPi * 60.0 * k / kRate);
            peak = std::max(peak, std::abs(y));
        }
        h120 = 2.0 * std::hypot(re, im) / n;
        h60 = 2.0 * std::hypot(re60, im60) / n;
    };
    {
        double h60, h120, peak;
        hum(true, h60, h120, peak);
        check(h120 < 1e-3 && peak < 5e-3, "Idle output: HV supply ripple (120 Hz) below 1 mV at the 8 Ohm tap (ripple-free bias)",
              "120 Hz " + fmt(h120 * 1e6, 1) + " uV, peak " + fmt(peak * 1e3, 3) + " mV");
        hum(false, h60, h120, peak);
        check(h60 < 0.1 && peak < 0.15, "Idle output: hum from the original half-wave bias supply below 100 mV (prediction)",
              "60 Hz " + fmt(h60 * 1e3, 2) + " mV, 120 Hz " + fmt(h120 * 1e3, 2) + " mV, peak " + fmt(peak * 1e3, 1) + " mV");
    }

    // Full drive: sag must come from the circuit.
    double minA = 1e9, minD = 1e9, peakOut = 0, gridMismatch = 0;
    unsigned fails0 = amp.getFailures();
    const int n = static_cast<int>(kRate * 0.5);
    for (int k = 0; k < n; ++k) {
        const float x = static_cast<float>(1.0 * std::sin(2 * kPi * 110.0 * k / kRate));
        peakOut = std::max(peakOut, static_cast<double>(std::abs(amp.processSample(x, 0.0f, pre))));
        const auto r = amp.getSupply().getRails();
        minA = std::min(minA, r.plate);
        minD = std::min(minD, r.preamp);
        const auto& res = amp.getPhaseInverter().getResult();
        gridMismatch = std::max(gridMismatch, std::abs(pre.getCoupledSystem().getVz() -
                                                       (res.grid1 - amp.getPhaseInverter().getDC().grid1)));
    }
    check(amp.getFailures() == fails0, "Full drive: every sample converged", std::to_string(amp.getFailures() - fails0) + " failures");
    check(idle.a - minA > 20.0 && idle.d - minD > 5.0, "Full drive sags nodes A and D (GZ34 + ladder)",
          "A " + fmt(idle.a, 1) + " -> " + fmt(minA, 1) + " V, D " + fmt(idle.d, 1) + " -> " + fmt(minD, 1) + " V");
    check(peakOut > 15.0 && peakOut < 30.0, "Full drive output in the range of a 22 W / 8 Ohm amp",
          fmt(peakOut, 2) + " V peak");
    // Newton stops at 1e-11 A residual; through the ~100k driving-point
    // resistance of node Z that is up to ~1 uV, so the gate is 5 uV.
    check(gridMismatch < 5e-6, "Preamp node Z and PI input grid agree (1M bootstrap solved with the PI)",
          fmt(gridMismatch * 1e9, 1) + " nV");

    // Recovery after the burst; no period-2 (Nyquist) residue.
    const auto rec = averageRails(amp, pre, 1.5);
    (void)rec;
    double alt = 0, prev = 0, prev2 = 0;
    for (int k = 0; k < 2000; ++k) {
        const double y = amp.processSample(0.0f, 0.0f, pre);
        if (k > 2) alt = std::max(alt, std::abs(y - 2 * prev + prev2));
        prev2 = prev; prev = y;
    }
    const auto after = amp.getSupply().getRails();
    check(std::abs(after.plate - idle.a) < 6.0, "Node A recovers within 1.5 s after full drive",
          fmt(after.plate, 1) + " V (idle " + fmt(idle.a, 1) + " V, ripple included)");
    check(alt < 1e-5, "No sample-to-sample (Nyquist) residue after the burst", fmt(alt * 1e6, 3) + " uV");
}

// ---------------------------------------------------------------------------
// 5b. Reference: rated output. Fender rates the AB763 Deluxe Reverb at 22 W
//     RMS at 5 % THD into 8 Ohm (R. Robinette: "rated at 22 watts with 5 %
//     total harmonic distortion"). The power section (PI, 6V6GT pair, 1750H/
//     125A1A, feedback, GZ34 supply with sag, bias supply) is driven at the PI
//     input by a clean 1 kHz source; the output level at which THD reaches 5 %
//     must lie within +-20 % of 22 W (Fender's own chart tolerance; tube and
//     mains spread). Before package 8 the generic 6V6/OT reached ~6 W.
// ---------------------------------------------------------------------------
void testRatedPower() {
    preamps::BlackfacePreamp pre;
    pre.prepare(kRate);
    auto measure = [&](double a, double& thd, double& sagMin) {
        AB763Amplifier amp;
        amp.prepare(kRate);
        amp.reset(pre);
        const int n0 = static_cast<int>(kRate * 0.3), n = static_cast<int>(kRate * 0.1);
        std::vector<double> y;
        y.reserve(n);
        sagMin = 1e9;
        for (int k = 0; k < n0 + n; ++k) {
            const double v = amp.processPowerSection(a * std::sin(2 * kPi * 1000.0 * k / kRate), 100e3, 0.0f);
            if (k >= n0) { y.push_back(v); sagMin = std::min(sagMin, amp.getSupply().getRails().plate); }
        }
        double h[11] = {};
        for (int m = 1; m <= 10; ++m) {
            double re = 0, im = 0;
            for (int k = 0; k < n; ++k) {
                const double w = 0.5 - 0.5 * std::cos(2 * kPi * k / n);
                re += w * y[k] * std::cos(2 * kPi * 1000.0 * m * k / kRate);
                im += w * y[k] * std::sin(2 * kPi * 1000.0 * m * k / kRate);
            }
            h[m] = 4.0 * std::hypot(re, im) / n;
        }
        double hs = 0;
        for (int m = 2; m <= 10; ++m) hs += h[m] * h[m];
        thd = std::sqrt(hs) / h[1];
        return h[1] * h[1] / (2.0 * 8.0);
    };
    // Bisection on the drive level for THD = 5 %.
    double lo = 1.0, hi = 6.0, p = 0, thd = 0, sag = 0;
    for (int it = 0; it < 14; ++it) {
        const double mid = 0.5 * (lo + hi);
        p = measure(mid, thd, sag);
        if (thd < 0.05) lo = mid; else hi = mid;
    }
    check(p > 22.0 * 0.8 && p < 22.0 * 1.2, "Rated output: power at 5 % THD within +-20 % of Fender's 22 W",
          fmt(p, 1) + " W at " + fmt(100 * thd, 2) + " % THD, node A sags to " + fmt(sag, 1) + " V");
}

// ---------------------------------------------------------------------------
// 6. RigManager routing: factory preset and modular AB763 + 6V6 use the
//    complete path; AB763 preamp with another output stage stays modular.
// ---------------------------------------------------------------------------
void testRouting() {
    auto rig = std::make_unique<RigManager>();
    rig->setOversamplingEnabled(true);
    rig->prepare(48000.0, 128);
    rig->setRigPreset(RigPreset::Blackface65);
    check(rig->isCompleteAB763(), "Factory preset '65 Blackface uses the complete AB763 path");
    rig->setCustomRig(PedalType::GreenOD9, PreampType::BlackfaceAB763, PowerampType::_6V6_22W);
    check(rig->isCompleteAB763(), "Modular routing AB763 preamp + 6V6 uses the complete AB763 path");
    rig->setCustomRig(PedalType::None, PreampType::BlackfaceAB763, PowerampType::EL34_100W);
    check(!rig->isCompleteAB763(), "AB763 preamp + EL34 stays modular (coupled preamp into generic stage)");

    bool finite = true;
    double peak = 0;
    for (RigPreset p : {RigPreset::Blackface65}) {
        rig->setRigPreset(p);
        std::vector<float> in(128), l(128), r(128);
        long n = 0;
        for (int b = 0; b < static_cast<int>(48000 * 2 / 128); ++b) {
            for (auto& v : in) { v = static_cast<float>(0.5 * std::sin(2 * kPi * 196.0 * n / 48000.0) * std::exp(-2.0 * std::fmod(n / 48000.0, 1.0))); ++n; }
            rig->processBlockStereo(in.data(), l.data(), r.data(), 128);
            for (int i = 0; i < 128; ++i) { finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]); peak = std::max(peak, static_cast<double>(std::abs(l[i]))); }
        }
    }
    check(finite && peak > 1e-3, "Blackface preset renders finite, non-silent audio at 48k/128 with 4x OS", "peak " + fmt(peak, 4));
    check(rig->getAB763Amplifier().getFailures() == 0, "No unconverged samples in the RigManager run",
          std::to_string(rig->getAB763Amplifier().getFailures()));
    // The AB763 has no master volume: the plugin MASTER must not change it.
    auto energy = [&](float master) {
        auto fresh = std::make_unique<RigManager>();
        fresh->setOversamplingEnabled(true);
        fresh->prepare(48000.0, 128);
        fresh->setRigPreset(RigPreset::Blackface65);
        fresh->setMaster(master);
        std::vector<float> in(128), l(128), r(128);
        double e = 0;
        long n = 0;
        for (int b = 0; b < 400; ++b) {
            for (auto& v : in) { v = static_cast<float>(0.3 * std::sin(2 * kPi * 196.0 * n / 48000.0)); ++n; }
            fresh->processBlockStereo(in.data(), l.data(), r.data(), 128);
            if (b >= 300) for (float v : l) e += static_cast<double>(v) * v;
        }
        return e;
    };
    const double eFull = energy(1.0f), eZero = energy(0.0f);
    check(eFull == eZero, "Plugin MASTER has no effect (AB763 has no master volume)",
          "energy m=1 " + fmt(eFull, 4) + ", m=0 " + fmt(eZero, 4));

    // Drive into sag, then leave the complete path: node D of the modular
    // preamp must return to its nominal value, not keep the sagged rail.
    {
        rig->setRigPreset(RigPreset::Blackface65);
        rig->setMaster(1.0f);
        std::vector<float> in(128), l(128), r(128);
        long n = 0;
        for (int b = 0; b < 375; ++b) {
            for (auto& v : in) { v = static_cast<float>(1.0 * std::sin(2 * kPi * 110.0 * n / 48000.0)); ++n; }
            rig->processBlockStereo(in.data(), l.data(), r.data(), 128);
        }
        const double sagged = rig->getBlackfacePreamp().getCoupledSystem().getSupplyVoltage();
        rig->setCustomRig(PedalType::None, PreampType::BlackfaceAB763, PowerampType::EL34_100W);
        std::fill(in.begin(), in.end(), 0.0f);
        rig->processBlockStereo(in.data(), l.data(), r.data(), 128);
        const auto& pre = rig->getBlackfacePreamp();
        const double after = pre.getCoupledSystem().getSupplyVoltage();
        check(std::abs(after - pre.getNominalSupplyVoltage()) < 1e-9,
              "Leaving the complete path restores the nominal node D of the modular preamp",
              "sagged " + fmt(sagged, 2) + " V -> " + fmt(after, 2) + " V (nominal " + fmt(pre.getNominalSupplyVoltage(), 2) + " V)");
    }

    rig->setCustomRig(PedalType::None, PreampType::BlackfaceAB763, PowerampType::EL34_100W);
    std::vector<float> in(128, 0.1f), l(128), r(128);
    finite = true;
    for (int b = 0; b < 100; ++b) {
        rig->processBlockStereo(in.data(), l.data(), r.data(), 128);
        for (int i = 0; i < 128; ++i) finite = finite && std::isfinite(l[i]);
    }
    check(finite, "Modular AB763 preamp + EL34 renders finite audio");
}
}  // namespace

int main() {
    std::cout << "=== AB763 Deluxe Reverb complete path (issues #13/#14) ===\n";
    testSupplyAgainstDenseReference();
    testTabulated6V6Law();
    testSmoothKorenLaw();
    testSupplyIndependentSmallSignal();
    test6V6AgainstRCA();
    testIdleRails();
    testPhaseInverterDC();
    testNegativeFeedback();
    testCompleteAmp();
    testRatedPower();
    testRouting();
    std::cout << (failures == 0 ? "ALL PASS\n" : "FAILURES: " + std::to_string(failures) + "\n");
    return failures == 0 ? 0 : 1;
}
