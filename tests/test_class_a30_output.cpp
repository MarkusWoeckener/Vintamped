// AC30 output section against its reference (JMI OS/065 issue 4, OS/010 issue 3,
// Mullard EL84 issue 1). Issues #16 (values), #17 (phase inverter), #18 (bias + supply).
//
// Every gate here compares the model with a value printed on the schematic or the
// valve sheet, or with an independent small-signal calculation of the same netlist.

#include "dsp/circuits/RigManager.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"
#include "dsp/circuits/poweramps/ClassA30PhaseInverter.h"
#include "dsp/circuits/poweramps/ClassA30PowerSupply.h"
#include "dsp/circuits/poweramps/EL84DataSheet.h"
#include "dsp/circuits/preamps/ClassA30Preamp.h"
#include "dsp/wdf/Triode12AX7.h"

#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace {

int gFailures = 0;
int gPasses = 0;

void report(const std::string& name, bool ok, const std::string& msg) {
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name << " - " << msg << "\n";
    (ok ? gPasses : gFailures)++;
}

std::string fmt(double v, int p = 2) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(p) << v;
    return s.str();
}

using dsp::circuits::poweramps::ClassA30PhaseInverter;
using dsp::circuits::poweramps::ClassA30PowerSupply;
using dsp::circuits::poweramps::EL84DataSheet;
using dsp::circuits::poweramps::PowerampEL84;

// ---------------------------------------------------------------------------
// 1. EL84 law against the Mullard table values (sheet 454-1/2)
// ---------------------------------------------------------------------------
void testEL84Table() {
    std::cout << "\n--- EL84 law vs Mullard EL84 issue 1 table values ---\n";
    struct Row { double va, vs, vg, ia, is; const char* what; };
    const Row rows[] = {
        {250, 250, -7.3, 48.0e-3, 5.5e-3, "characteristics"},
        {250, 210, -6.4, 36.0e-3, 3.9e-3, "class A, Rk 160"},
        {250, 250, -8.4, 36.0e-3, 4.1e-3, "class A, Rk 210"},
    };
    double worstIa = 0.0, worstIs = 0.0;
    std::string detail;
    for (const auto& r : rows) {
        const auto e = EL84DataSheet::evaluate(r.vg, r.vs, r.va);
        const double ea = std::abs(e.ia / r.ia - 1.0);
        const double es = std::abs(e.ig2 / r.is - 1.0);
        worstIa = std::max(worstIa, ea);
        worstIs = std::max(worstIs, es);
        detail += std::string(r.what) + ": Ia " + fmt(e.ia * 1e3, 1) + "/" + fmt(r.ia * 1e3, 1)
                + " mA, Ig2 " + fmt(e.ig2 * 1e3, 2) + "/" + fmt(r.is * 1e3, 2) + " mA; ";
    }
    // Ia is printed to 0.5 mA; Ig2 to 0.1 mA at ~4 mA (2.5 % quantisation alone).
    report("EL84 anode current at table points within 3 %", worstIa < 0.03, detail + "worst " + fmt(100 * worstIa, 1) + " %");
    report("EL84 screen current at table points within 6 %", worstIs < 0.06, "worst " + fmt(100 * worstIs, 1) + " %");

    const auto e = EL84DataSheet::evaluate(-7.3, 250, 250);
    const double gm = e.dIa_dVg * 1e3;          // mA/V
    const double ra = 1.0 / e.dIa_dVa / 1e3;    // kOhm
    report("EL84 gm 11.3 mA/V within 5 %", std::abs(gm / 11.3 - 1.0) < 0.05, "gm = " + fmt(gm) + " mA/V");
    report("EL84 ra 38 k within 25 % (sheet value vs curve slope)", std::abs(ra / 38.0 - 1.0) < 0.25, "ra = " + fmt(ra, 1) + " k");
}

// The tables of the sample loop against the law itself, off the nodes and across the seams.
void testEL84Interpolation() {
    const auto& table = EL84DataSheet::Table::shared();
    double current = 0.0, slope = 0.0;
    for (double vg = -60.0; vg < 12.0; vg += 0.37)
        for (double va = -12.0; va < 1100.0; va += va < 40.0 ? 0.0713 : 3.37)
            for (const double vs : {60.0, 250.0, 331.0}) {
                const auto e = EL84DataSheet::evaluate(vg, vs, va), t = table.evaluate(vg, vs, va);
                const double ik = e.ia + e.ig2, gk = e.dIa_dVg + e.dIs_dVg;
                current = std::max({current, std::abs(t.ia - e.ia) / ik, std::abs(t.ig2 - e.ig2) / ik});
                // Slopes relative to the cathode slope; per volt of anode relative to Ik per 1 V.
                slope = std::max({slope, std::abs(t.dIa_dVg - e.dIa_dVg) / gk, std::abs(t.dIs_dVg - e.dIs_dVg) / gk,
                                  std::abs(t.dIa_dVa - e.dIa_dVa) / ik, std::abs(t.dIs_dVa - e.dIs_dVa) / ik});
            }
    std::ostringstream d;
    d << "current " << current << ", slopes " << slope << " (relative)";
    report("EL84 tables follow the law", current < 1.0e-6 && slope < 1.0e-5, d.str());
}

// ---------------------------------------------------------------------------
// 1b. EL84 law under large signal against the Philips EL84 push-pull tables
//     (Philips EL84 sheet 4, 3.3.1955, "Operating characteristics class AB /
//     class B, two tubes"; Vi per grid, Raa 8k a-a). Two valves, ideal OT, Va and
//     Vg2 at the printed values, bypassed cathode resistor solved for its mean.
//     This checks the bias shift and screen current under drive that the AC30's
//     crossover gap depends on (issue #44). The drive stays below the bias, so
//     the control grid does not conduct, as on the sheet.
// ---------------------------------------------------------------------------
struct PushPullResult { double vk = 0, ia = 0, ig2 = 0, watts = 0; };

// fixedBias > 0: cathode at 0 V, grid at -fixedBias (Va, Vg2 unchanged). Otherwise the
// common cathode resistor rk sets vk, and Va/Vg2 are taken from ground (same convention
// as the Mullard push-pull fit in docs/reference-data/el84-mullard/fit.py).
PushPullResult el84PushPull(double vb, double rk, double raa, double viRms, double fixedBias) {
    constexpr int kN = 720;
    auto pass = [&](double vk, double vgBias, PushPullResult& out) {
        double sumIa = 0, sumIs = 0, sumP = 0;
        for (int i = 0; i < kN; ++i) {
            const double v = viRms * std::sqrt(2.0) * std::sin(2.0 * std::numbers::pi * i / kN);
            // d = ia1 - ia2 must be consistent with the anode swing Va = vb -+ raa/4*d
            auto f = [&](double d) {
                return EL84DataSheet::evaluate(-vgBias + v, vb - vk, vb - raa / 4.0 * d - vk).ia
                     - EL84DataSheet::evaluate(-vgBias - v, vb - vk, vb + raa / 4.0 * d - vk).ia - d;
            };
            double lo = -1.0, hi = 1.0;
            for (int it = 0; it < 80; ++it) { const double m = 0.5 * (lo + hi); (f(m) > 0 ? lo : hi) = m; }
            const double d = 0.5 * (lo + hi);
            const auto a = EL84DataSheet::evaluate(-vgBias + v, vb - vk, vb - raa / 4.0 * d - vk);
            const auto b = EL84DataSheet::evaluate(-vgBias - v, vb - vk, vb + raa / 4.0 * d - vk);
            sumIa += 0.5 * (a.ia + b.ia);
            sumIs += 0.5 * (a.ig2 + b.ig2);
            const double vaa = raa / 2.0 * (a.ia - b.ia);
            sumP += vaa * vaa / raa;
        }
        out.vk = vgBias; out.ia = sumIa / kN; out.ig2 = sumIs / kN; out.watts = sumP / kN;
        return 2.0 * rk * (out.ia + out.ig2) - vk;   // self-bias residual
    };
    PushPullResult r;
    if (fixedBias > 0.0) { pass(0.0, fixedBias, r); return r; }
    double lo = 1.0, hi = 40.0;
    for (int it = 0; it < 60; ++it) { const double m = 0.5 * (lo + hi); (pass(m, m, r) > 0 ? lo : hi) = m; }
    pass(0.5 * (lo + hi), 0.5 * (lo + hi), r);
    return r;
}

void testEL84PushPullPhilips() {
    std::cout << "\n--- EL84 law vs Philips EL84 push-pull tables (large signal) ---\n";
    struct Row { const char* what; double vb, rk, bias, vi, ia, ig2, w; };
    // ia / ig2 per valve (mA), w = output power (W)
    const Row rows[] = {
        {"AB 250 V Rk 130, Vi 0",      250, 130, 0.0,  0.0, 31.0, 3.5,  0.0},
        {"AB 250 V Rk 130, Vi 8 V",    250, 130, 0.0,  8.0, 37.5, 7.5, 11.0},
        {"AB 300 V Rk 130, Vi 0",      300, 130, 0.0,  0.0, 36.0, 4.0,  0.0},
        {"AB 300 V Rk 130, Vi 10 V",   300, 130, 0.0, 10.0, 46.0, 11.0, 17.0},
        {"B 250 V -11.6 V, Vi 0",      250,   0, 11.6, 0.0, 10.0, 1.1,  0.0},
        {"B 250 V -11.6 V, Vi 8 V",    250,   0, 11.6, 8.0, 37.5, 7.5, 11.0},
        {"B 300 V -14.7 V, Vi 0",      300,   0, 14.7, 0.0,  7.5, 0.8,  0.0},
        {"B 300 V -14.7 V, Vi 10 V",   300,   0, 14.7, 10.0, 46.0, 11.0, 17.0},
    };
    // Class AB (cathode bias, the AC30's mode) and class B (fixed bias, near cutoff)
    // are gated separately: only the fixed-bias rows expose the current near cutoff
    // (issue #46, now part of the fit in docs/reference-data/el84-mullard/fit.py).
    struct Worst { double ia = 0, w = 0, isQ = 0, isDrive = 0; } ab, b;
    for (const auto& r : rows) {
        const auto m = el84PushPull(r.vb, r.rk, 8000.0, r.vi, r.bias);
        Worst& wst = r.bias > 0.0 ? b : ab;
        wst.ia = std::max(wst.ia, std::abs(m.ia * 1e3 / r.ia - 1.0));
        double& isW = r.vi > 0 ? wst.isDrive : wst.isQ;
        isW = std::max(isW, std::abs(m.ig2 * 1e3 / r.ig2 - 1.0));
        if (r.w > 0) wst.w = std::max(wst.w, std::abs(m.watts / r.w - 1.0));
        std::cout << "    " << r.what << ": Ia " << fmt(m.ia * 1e3, 1) << "/" << fmt(r.ia, 1)
                  << " mA, Ig2 " << fmt(m.ig2 * 1e3, 2) << "/" << fmt(r.ig2, 1)
                  << " mA, W " << fmt(m.watts, 1) << "/" << fmt(r.w, 1) << ", bias " << fmt(m.vk, 2) << " V\n";
    }
    report("Philips class AB (Rk 130): anode current per valve within 10 %", ab.ia < 0.10, "worst " + fmt(100 * ab.ia, 1) + " %");
    report("Philips class AB (Rk 130): output power within 8 %", ab.w < 0.08, "worst " + fmt(100 * ab.w, 1) + " %");
    report("Philips class AB (Rk 130): quiescent screen current within 10 %", ab.isQ < 0.10, "worst " + fmt(100 * ab.isQ, 1) + " %");
    // Known deviation: under full drive the screen takes more current than the
    // Philips table (anode near the knee). Regression guard at the present value.
    report("Philips class AB (Rk 130): screen current under drive within 25 % (known: model high)", ab.isDrive < 0.25,
           "worst " + fmt(100 * ab.isDrive, 1) + " %");
    // Class B rows are part of the #46 fit (near-cutoff current). Output power under
    // drive stays high: the Mullard 454-3 family itself implies about 12.5 W at
    // 250 V / 8k where Philips prints 11 W, so the two sheets disagree there.
    report("Philips class B (fixed bias): anode current within 10 %", b.ia < 0.10,
           "worst " + fmt(100 * b.ia, 1) + " %");
    report("Philips class B (fixed bias): output power within 22 % (known: model high, sheets disagree)", b.w < 0.22,
           "worst " + fmt(100 * b.w, 1) + " %");
}

// ---------------------------------------------------------------------------
// 2. Quiescent voltages against the values printed on OS/065 issue 4
//    (valve-voltmeter readings; the sheet gives no tolerance, +-10 % used)
// ---------------------------------------------------------------------------
void testQuiescent() {
    std::cout << "\n--- Quiescent voltages vs JMI OS/065 issue 4 / OS/010 issue 3 ---\n";
    auto pre = std::make_unique<dsp::circuits::preamps::ClassA30Preamp>();
    auto pa = std::make_unique<PowerampEL84>();
    pa->prepare(192000.0);
    pre->prepare(192000.0);
    pre->setLinkedPoweramp(pa.get());
    pa->reset();
    for (int i = 0; i < 96000; ++i) (void)pa->processSample(0.0f, 0.0f);   // 0.5 s idle

    const auto& r = pa->getRails();
    const auto& o = pa->getPhaseInverter().last();
    struct Item { const char* name; double model, printed; double tol = 0.10; };
    const Item items[] = {
        {"320 V node (C40, screens)", r.screen, 320.0},
        {"V1 node (C4, 290 V)", r.v1, 290.0},
        {"Top Boost node (32 uF, 290 V)", r.toneUnit, 290.0},
        {"PI anode pin 1 (230 V)", o.plate1, 230.0},
        {"PI anode pin 6 (230 V)", o.plate2, 230.0},
        {"PI cathodes (56.5 V)", o.cathode, 56.5},
        // The nominal GE 12AX7 table draws somewhat more tail current here than the
        // valve measured in 1964 (docs/class-a30-reference.md); the Vib/Trem section's DC
        // load on C40 (issue #53) brings the tail inside the common 10 %.
        {"PI tail R15 (55 V)", o.tail, 55.0},
        {"EL84 cathode R24 (quiescent 10 V)", pa->getCathodeVoltage(), 10.0},
        {"V1 cathode R4 (1.6 V)", pre->getV1aCathodeVoltage(), 1.6},
        {"V1 anode (170 V)", pre->getV1aPlateVoltageDC(), 170.0},
        {"V2a anode (180 V)", pre->getV2aPlateVoltage(), 180.0},
        {"V2b cathode (180 V)", pre->getV2bCathodeVoltage(), 180.0},
    };
    for (const auto& it : items) {
        const double dev = it.model / it.printed - 1.0;
        report(std::string("Quiescent ") + it.name, std::abs(dev) < it.tol,
               fmt(it.model) + " V vs " + fmt(it.printed, 1) + " V printed (" + fmt(100 * dev, 1) + " %)");
    }
    const double perValve = pa->getPlateCurrent() / 4.0 * 1e3;
    report("EL84 quiescent anode current per valve in Mullard push-pull range (31..48 mA)",
           perValve > 31.0 && perValve < 48.0, fmt(perValve, 1) + " mA");
}

// ---------------------------------------------------------------------------
// 3. Phase inverter + Top Boost network small-signal response vs an independent
//    complex nodal calculation of the same netlist (OS/010 + OS/065)
// ---------------------------------------------------------------------------
using cd = std::complex<double>;

struct Lin {
    double gm = 0, gp = 0;   // per triode (both halves at the same operating point)
};

// Netlist written directly from the schematics. Node numbering is local.
std::array<cd, 2> referenceResponse(double f, double treble, double bass, double cut, double rcf, Lin t1, Lin t2) {
    enum { CFK, T1, W, T2, M, NB, MIX, G1, G2, K, TL, P1, P2, U1, U2, X, NN };
    std::array<std::array<cd, NN + 1>, NN> A{};
    auto y = [&](int a, int b, cd g) {
        if (a >= 0) A[a][a] += g;
        if (b >= 0) A[b][b] += g;
        if (a >= 0 && b >= 0) { A[a][b] -= g; A[b][a] -= g; }
    };
    const double w = 2.0 * std::numbers::pi * f;
    auto cap = [&](int a, int b, double c) { y(a, b, cd(0.0, w * c)); };
    auto res = [&](int a, int b, double r) { y(a, b, cd(1.0 / r, 0.0)); };
    const double tt = std::clamp(treble * treble * treble, 1e-4, 1 - 1e-4);
    const double bb = std::clamp(bass * bass * bass, 1e-4, 1 - 1e-4);
    const double rc = 250000.0 * std::pow(1.0 - cut, 3.0) + 1.0;
    // source: 1 V behind the cathode-follower output resistance
    res(CFK, -1, rcf); A[CFK][NN] += 1.0 / rcf;
    cap(CFK, T1, 50e-12);                  // Top Boost 50 pF
    res(T1, W, (1.0 - tt) * 1e6);          // Treble 1M (T1 end)
    res(W, T2, tt * 1e6);                  // Treble 1M (T2 end)
    cap(T2, M, 22e-9);                     // .022 (was .03)
    res(CFK, M, 100e3);                    // 100k
    cap(M, NB, 22e-9);                     // .022
    res(T2, NB, bb * 1e6);                 // Bass 1M, wiper NB
    res(NB, -1, (1.0 - bb) * 1e6);
    res(NB, -1, 10e3);                     // 10k
    res(W, MIX, 220e3);                    // R9
    res(MIX, -1, 220e3);                   // R7 to Normal volume (at 0)
    cap(MIX, G1, 47e-9);                   // C5
    cap(G2, -1, 47e-9);                    // C7 to Vib volume (at 0)
    res(G1, TL, 1e6); res(G2, TL, 1e6);    // R8, R17
    res(K, TL, 1200.0); res(TL, -1, 47e3); // R16, R15
    res(P1, -1, 100e3); res(P2, -1, 100e3);// R18, R19 (PI node is AC ground)
    cap(P1, U1, 0.15e-6); cap(P2, U2, 0.15e-6);
    res(U1, -1, 220e3); res(U2, -1, 220e3);// R21, R20
    res(U1, X, rc); cap(X, U2, 4.7e-9);    // Cut VR3 + C10
    // triodes: current gm*vgk + gp*vpk from anode into cathode
    auto triode = [&](int p, int g, int k, Lin l) {
        A[p][g] += l.gm; A[p][k] -= l.gm + l.gp; A[p][p] += l.gp;
        A[k][g] -= l.gm; A[k][k] += l.gm + l.gp; A[k][p] -= l.gp;
    };
    triode(P1, G1, K, t1);
    triode(P2, G2, K, t2);
    // Gaussian elimination
    for (int c = 0; c < NN; ++c) {
        int piv = c;
        for (int r = c + 1; r < NN; ++r) if (std::abs(A[r][c]) > std::abs(A[piv][c])) piv = r;
        std::swap(A[c], A[piv]);
        for (int r = 0; r < NN; ++r) {
            if (r == c) continue;
            const cd fct = A[r][c] / A[c][c];
            for (int k = c; k <= NN; ++k) A[r][k] -= fct * A[c][k];
        }
    }
    return {A[U1][NN] / A[U1][U1], A[U2][NN] / A[U2][U2]};
}

struct Measured { cd u1, u2; };

Measured measureModel(ClassA30PhaseInverter& pi, double rate, double f, double vPi, double vkEl) {
    pi.resetToOperatingPoint(vPi, vkEl);
    const double u10 = pi.last().u1, u20 = pi.last().u2;
    const double amp = 0.01;
    const int settle = static_cast<int>(0.6 * rate);
    const int cycles = std::max(4, static_cast<int>(std::round(0.1 * f)));
    const int n = static_cast<int>(std::round(cycles * rate / f));
    cd a1 = 0, a2 = 0;
    for (int i = 0; i < settle + n; ++i) {
        const double ph = 2.0 * std::numbers::pi * f * i / rate;
        const auto& o = pi.process(amp * std::sin(ph), vPi, vkEl);
        if (i >= settle) {
            const cd e = std::polar(1.0, -ph);
            a1 += (o.u1 - u10) * e;
            a2 += (o.u2 - u20) * e;
        }
    }
    // sin(ph) = Im(e^{j ph}) -> phasor of the input is -j*amp
    const cd in(0.0, -amp);
    return {2.0 * a1 / double(n) / in, 2.0 * a2 / double(n) / in};
}

void testPhaseInverterResponse() {
    std::cout << "\n--- Phase inverter + Top Boost network vs independent nodal calculation ---\n";
    constexpr double rate = 192000.0;
    auto pa = std::make_unique<PowerampEL84>();
    pa->prepare(rate);
    const double vPi = pa->getRails().phaseInverter;
    const double vk = pa->getCathodeVoltage();
    constexpr double rcf = 324.0;

    struct Setting { double treble, bass, cut; };
    const Setting settings[] = {{0.5, 0.5, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.5, 0.5, 1.0}};
    const double freqs[] = {100.0, 1000.0, 5000.0};

    dsp::wdf::Triode2DLUT lut(dsp::wdf::makeDataSheet12AX7Params());
    double worstDb = 0.0, worstDeg = 0.0;
    std::string detail;
    double bassLo = 0, bassHi = 0, trebLo = 0, trebHi = 0, cutOpen = 0, cutMax = 0;
    for (const auto& s : settings) {
        ClassA30PhaseInverter pi;
        pi.prepare(rate);
        pi.setSourceResistance(rcf);
        pi.setTreble(s.treble); pi.setBass(s.bass); pi.setCut(s.cut);
        pi.resetToOperatingPoint(vPi, vk);
        Lin l1, l2;
        double ia;
        lut.lookupIaAndDerivativesDouble(pi.node(ClassA30PhaseInverter::G1) - pi.node(ClassA30PhaseInverter::K),
                                         pi.node(ClassA30PhaseInverter::P1) - pi.node(ClassA30PhaseInverter::K), ia, l1.gm, l1.gp);
        lut.lookupIaAndDerivativesDouble(pi.node(ClassA30PhaseInverter::G2) - pi.node(ClassA30PhaseInverter::K),
                                         pi.node(ClassA30PhaseInverter::P2) - pi.node(ClassA30PhaseInverter::K), ia, l2.gm, l2.gp);
        for (double f : freqs) {
            const auto ref = referenceResponse(f, s.treble, s.bass, s.cut, rcf, l1, l2);
            const auto m = measureModel(pi, rate, f, vPi, vk);
            for (int side = 0; side < 2; ++side) {
                const cd r = side ? ref[1] : ref[0];
                const cd x = side ? m.u2 : m.u1;
                const double db = 20.0 * std::log10(std::abs(x) / std::abs(r));
                const double deg = std::abs(std::arg(x / r)) * 180.0 / std::numbers::pi;
                worstDb = std::max(worstDb, std::abs(db));
                worstDeg = std::max(worstDeg, deg);
            }
            const double gDiff = std::abs(m.u1 - m.u2);
            if (f == 100.0 && s.treble == 1.0) bassLo = gDiff;
            if (f == 100.0 && s.bass == 1.0) bassHi = gDiff;
            if (f == 5000.0 && s.treble == 0.0) trebLo = gDiff;
            if (f == 5000.0 && s.treble == 1.0) trebHi = gDiff;
            if (f == 5000.0 && s.cut == 0.0 && s.treble == 0.5) cutOpen = gDiff;
            if (f == 5000.0 && s.cut == 1.0) cutMax = gDiff;
            detail += "T" + fmt(s.treble, 1) + "/B" + fmt(s.bass, 1) + "/C" + fmt(s.cut, 1) + "@" + fmt(f, 0)
                    + ": " + fmt(20 * std::log10(std::abs(ref[0] - ref[1])), 1) + " dB; ";
        }
    }
    report("PI grid-line response matches nodal reference (|err| < 0.25 dB, < 3 deg)",
           worstDb < 0.25 && worstDeg < 3.0,
           "worst " + fmt(worstDb, 3) + " dB, " + fmt(worstDeg, 2) + " deg. Reference diff gain: " + detail);
    report("Bass control raises 100 Hz", bassHi > 2.0 * bassLo, fmt(20 * std::log10(bassHi / bassLo), 1) + " dB from bass 0 to 1");
    report("Treble control raises 5 kHz", trebHi > 2.0 * trebLo, fmt(20 * std::log10(trebHi / trebLo), 1) + " dB from treble 0 to 1");
    report("Cut control lowers 5 kHz", cutMax < 0.5 * cutOpen, fmt(20 * std::log10(cutMax / cutOpen), 1) + " dB at full cut");

    // Mutation: anode pin 1 coupled to the pin-6 grid line and vice versa.
    ClassA30PhaseInverter mut;
    mut.prepare(rate);
    mut.setSourceResistance(rcf);
    mut.setMutateCrossedCouplingForTest(true);
    mut.resetToOperatingPoint(vPi, vk);
    Lin l1, l2;
    double ia;
    lut.lookupIaAndDerivativesDouble(mut.node(ClassA30PhaseInverter::G1) - mut.node(ClassA30PhaseInverter::K),
                                     mut.node(ClassA30PhaseInverter::P1) - mut.node(ClassA30PhaseInverter::K), ia, l1.gm, l1.gp);
    lut.lookupIaAndDerivativesDouble(mut.node(ClassA30PhaseInverter::G2) - mut.node(ClassA30PhaseInverter::K),
                                     mut.node(ClassA30PhaseInverter::P2) - mut.node(ClassA30PhaseInverter::K), ia, l2.gm, l2.gp);
    const auto ref = referenceResponse(1000.0, 0.5, 0.5, 0.0, rcf, l1, l2);
    const auto m = measureModel(mut, rate, 1000.0, vPi, vk);
    const double errDeg = std::abs(std::arg(m.u1 / ref[0])) * 180.0 / std::numbers::pi;
    report("Mutation (crossed anode coupling) is detected by the reference comparison", errDeg > 90.0,
           "phase error " + fmt(errDeg, 1) + " deg (correct wiring < 3 deg)");
}

// ---------------------------------------------------------------------------
// 4. Rated output and cathode bias under drive ("12.5 V at 30 watts")
// ---------------------------------------------------------------------------
struct Drive { double power, thd, vk, screenMean, ikMean, plateMean, g2Mean, piMean; };

Drive drive(double amp, double rate) {
    auto pa = std::make_unique<PowerampEL84>();
    pa->prepare(rate);
    pa->setToneUnitSource(true, 324.0);
    pa->setToneUnitTreble(1.0f);
    pa->setToneUnitBass(0.0f);
    pa->reset();
    const int n = static_cast<int>(0.5 * rate), m = static_cast<int>(0.1 * rate);
    double p = 0, c1 = 0, s1 = 0, e = 0, vk = 0, scr = 0, ik = 0, ia = 0, ig2 = 0, ipi = 0;
    for (int i = 0; i < n; ++i) {
        const double ph = 2.0 * std::numbers::pi * 1000.0 * i / rate;
        const double y = pa->processSample(static_cast<float>(amp * std::sin(ph)), 0.0f);
        if (i >= n - m) {
            p += y * pa->getLoadCurrent();
            c1 += y * std::cos(ph); s1 += y * std::sin(ph); e += y * y;
            vk += pa->getCathodeVoltage();
            scr += pa->getRails().screen;
            ik += pa->getPlateCurrent() + pa->getScreenCurrent();
            ia += pa->getPlateCurrent();
            ig2 += pa->getScreenCurrent();
            ipi += pa->getPhaseInverter().last().supplyCurrent;
        }
    }
    const double fund = 2.0 * (c1 * c1 + s1 * s1) / m;
    return {p / m, std::sqrt(std::max(0.0, e - fund) / fund), vk / m, scr / m, ik / m, ia / m, ig2 / m, ipi / m};
}

// ---------------------------------------------------------------------------
// Normal and Vib/Trem channels (issue #93, OS/065 issue 4)
// ---------------------------------------------------------------------------
using dsp::circuits::preamps::ClassA30Preamp;
using dsp::circuits::preamps::ClassA30VibTrem;

struct Chain {
    std::unique_ptr<ClassA30Preamp> pre = std::make_unique<ClassA30Preamp>();
    std::unique_ptr<PowerampEL84> pa = std::make_unique<PowerampEL84>();
    explicit Chain(double rate) {
        pa->prepare(rate); pre->prepare(rate);
        pre->setLinkedPoweramp(pa.get());
        pa->reset(); pre->reset();
    }
    float step(float vIn) { return pa->processSample(pre->processSample(vIn), 0.0f); }
};

void testChannelQuiescent() {
    std::cout << "\n--- Vib/Trem section quiescent voltages vs JMI OS/065 issue 4 ---\n";
    constexpr double rate = 96000.0;
    Chain c(rate);
    c.pre->setVibTremVolume(0.5f);                    // audio network running
    c.pre->setVibTremFootswitch(false);               // effect off: oscillator stopped
    for (int i = 0; i < int(rate); ++i) (void)c.step(0.0f);
    for (int i = 0; i < int(3 * rate); ++i) (void)c.step(0.0f); // oscillation decays
    // Valve-voltmeter readings: average over 2 s.
    const auto& v = c.pre->getVibTrem();
    double s[10] = {};
    const int n = int(2 * rate);
    for (int i = 0; i < n; ++i) {
        (void)c.step(0.0f);
        const double x[10] = {v.v7aAnode(), v.v7aCathode(), v.v7bAnode(), v.v7bCathode(), 0.5 * (v.v8Anode(0) + v.v8Anode(1)),
                              v.v8Cathode(), v.v9aAnode(), v.v9aCathode(), v.v9bAnode(), v.v9bCathode()};
        for (int k = 0; k < 10; ++k) s[k] += x[k] / n;
    }
    struct Item { const char* name; double model, printed; bool gate = true; };
    const Item items[] = {
        {"V7a anode (140 V)", s[0], 140.0}, {"V7a cathode (1.2 V)", s[1], 1.2},
        {"V7b anode (200 V)", s[2], 200.0}, {"V7b cathode (18 V)", s[3], 18.0},
        {"V8 anodes (75 V)", s[4], 75.0},   {"V8 cathode (3 V)", s[5], 3.0},
        {"V9a anode (120 V)", s[6], 120.0},
        // Not gated: with R60 270k and R68 3k9 as printed, an anode at 120 V allows at most
        // (218 - 120) V / 270k = 0.36 mA, i.e. 1.4 V on R68; the printed 1.7 V does not fit
        // the printed anode voltage and resistors.
        {"V9a cathode (1.7 V)", s[7], 1.7, false},
        {"V9b anode (195 V)", s[8], 195.0},
        // Not gated: the printed pair (195 V anode, 26 V cathode) needs 1.1 mA at Vgk -1.6 V;
        // the nominal GE 12AX7 table gives about 0.9 mA there (valve spread, as for the PI).
        {"V9b cathode (26 V)", s[9], 26.0, false},
    };
    for (const auto& it : items) {
        const double dev = it.model / it.printed - 1.0;
        const std::string msg = fmt(it.model) + " V vs " + fmt(it.printed, 1) + " V printed (" + fmt(100 * dev, 1) + " %)";
        if (it.gate) report(std::string("Quiescent ") + it.name, std::abs(dev) < 0.10, msg);
        else std::cout << "  [INFO] Quiescent " << it.name << " - " << msg << "\n";
    }
    const auto& r = c.pa->getRails();
    report("Vib/Trem node B (R42 22k / C19 32 uF) carries the section's own current",
           std::abs((r.screen - r.vibTrem) / 22.0e3 - v.supplyCurrent()) < 0.2e-3,
           "node B " + fmt(r.vibTrem, 1) + " V, R42 current " + fmt((r.screen - r.vibTrem) / 22.0e3 * 1e3) +
           " mA, valve currents " + fmt(v.supplyCurrent() * 1e3) + " mA");
}

void test12AU7Law() {
    std::cout << "\n--- ECC82 law (V8 modulator) vs RCA 12AU7 typical operation ---\n";
    const dsp::wdf::Triode2DLUT lut(ClassA30VibTrem::make12AU7Params());
    struct Row { double vp, vg, ia; };
    const Row rows[] = {{100.0, 0.0, 11.8e-3}, {250.0, -8.5, 10.5e-3}};
    double worst = 0.0; std::string d;
    for (const auto& r : rows) {
        const double ia = lut.lookupIaDouble(r.vg, r.vp);
        worst = std::max(worst, std::abs(ia / r.ia - 1.0));
        d += fmt(r.vp, 0) + " V/" + fmt(r.vg, 1) + " V: " + fmt(ia * 1e3) + " vs " + fmt(r.ia * 1e3) + " mA; ";
    }
    report("12AU7 anode current at the sheet's two operating points within 10 %", worst < 0.10, d);
}

struct Lfo { double hz, pp; };
Lfo measureLfo(ClassA30VibTrem& v, double rate, double seconds) {
    double prev = v.lfoA(), t0 = -1, t1 = 0, mx = -1e9, mn = 1e9; int cross = 0;
    const int n = int(seconds * rate);
    for (int i = 0; i < n; ++i) {
        v.advanceLfo();
        const double a = v.lfoA();
        if (i > n / 2) {
            mx = std::max(mx, a); mn = std::min(mn, a);
            if (prev < 0 && a >= 0) { if (t0 < 0) t0 = i; t1 = i; ++cross; }
        }
        prev = a;
    }
    return {cross > 1 ? (cross - 1) / ((t1 - t0) / rate) : 0.0, mx - mn};
}

void testOscillator() {
    std::cout << "\n--- V9 phase-shift oscillator, speed switch SW1, footswitch SW2 ---\n";
    constexpr double rate = 96000.0;
    double f[3];
    std::string d;
    bool running = true;
    for (int sp = 0; sp < 3; ++sp) {
        ClassA30VibTrem v; v.prepare(rate); v.setSpeed(ClassA30VibTrem::Speed(sp)); v.reset();
        const Lfo l = measureLfo(v, rate, 6.0);
        f[sp] = l.hz; running = running && l.pp > 2.0;
        d += fmt(l.hz) + " Hz (" + fmt(l.pp, 1) + " Vpp); ";
    }
    // The drawing prints no frequency; the ladder (3x .01 uF, 1M / R6x / 1M) sets it.
    report("Oscillator runs in every speed position, slow < medium < fast, 3..12 Hz",
           running && f[0] < f[1] && f[1] < f[2] && f[0] > 3.0 && f[2] < 12.0, d);
    ClassA30VibTrem v; v.prepare(rate); v.reset();
    (void)measureLfo(v, rate, 2.0);
    v.setFootswitch(false);
    (void)measureLfo(v, rate, 3.0);
    const Lfo off = measureLfo(v, rate, 1.0);
    report("Footswitch open stops the oscillator (LFO a below 50 mVpp after 3 s)", off.pp < 0.05, fmt(off.pp * 1e3, 1) + " mVpp");
}

// Envelope and phase (I/Q against the 1 kHz input, per period) of a tone through the
// Vib/Trem channel. The phase is only read while the envelope is above 30 % of its peak.
struct Mod { double ampDepth, phaseDevDeg, level; bool converged; };
Mod modulation(bool trem, double rate) {
    Chain c(rate);
    c.pre->setInput(ClassA30Preamp::Input::VibTrem);
    c.pre->setVibTremVolume(0.6f);
    c.pre->setVibTremTremolo(trem);
    const double w = 2.0 * std::numbers::pi * 1000.0 / rate;
    for (int i = 0; i < int(rate); ++i) (void)c.step(float(0.05 * std::sin(w * i)));
    const int per = int(rate / 1000.0), periods = 2000;
    std::vector<double> env(periods), ph(periods);
    bool conv = true;
    long idx = long(rate);
    for (int p = 0; p < periods; ++p) {
        double I = 0, Q = 0;
        for (int k = 0; k < per; ++k, ++idx) {
            const double y = c.step(float(0.05 * std::sin(w * idx)));
            conv = conv && c.pre->getVibTrem().audioConverged();
            I += y * std::sin(w * idx); Q += y * std::cos(w * idx);
        }
        env[p] = 2.0 * std::hypot(I, Q) / per;
        ph[p] = std::atan2(Q, I);
    }
    double emax = 0, emin = 1e9;
    for (double e : env) { emax = std::max(emax, e); emin = std::min(emin, e); }
    double pmin = 1e9, pmax = -1e9, ref = 0; bool first = true;
    for (int p = 0; p < periods; ++p) {
        if (env[p] < 0.3 * emax) continue;
        if (first) { ref = ph[p]; first = false; }
        double d = ph[p] - ref;
        while (d > std::numbers::pi) d -= 2 * std::numbers::pi;
        while (d < -std::numbers::pi) d += 2 * std::numbers::pi;
        pmin = std::min(pmin, d); pmax = std::max(pmax, d);
    }
    return {(emax - emin) / emax, (pmax - pmin) * 180.0 / std::numbers::pi, emax, conv};
}

void testVibTrem() {
    std::cout << "\n--- Vib/Trem channel: tremolo modulates level, vibrato modulates phase ---\n";
    constexpr double rate = 96000.0;
    const Mod t = modulation(true, rate), vb = modulation(false, rate);
    report("Tremolo (SW3 closed): level modulation of a 1 kHz tone > 30 %", t.ampDepth > 0.30,
           fmt(100 * t.ampDepth, 1) + " % level, " + fmt(t.phaseDevDeg, 1) + " deg phase swing, peak " + fmt(t.level, 2) + " V");
    report("Vibrato (SW3 open): phase swing > 20 deg and larger than with tremolo", vb.phaseDevDeg > 20.0 && vb.phaseDevDeg > t.phaseDevDeg,
           fmt(vb.phaseDevDeg, 1) + " deg phase swing, " + fmt(100 * vb.ampDepth, 1) + " % level, peak " + fmt(vb.level, 2) + " V");
    report("Vib/Trem audio network converges on every sample", t.converged && vb.converged, "");
}

void testNormalChannel() {
    std::cout << "\n--- Normal channel and input selection ---\n";
    constexpr double rate = 96000.0;
    const double w = 2.0 * std::numbers::pi * 1000.0 / rate;
    auto level = [&](ClassA30Preamp::Input in, float normal, float brilliant, float vib) {
        Chain c(rate);
        c.pre->setInput(in); c.pre->setNormalVolume(normal); c.pre->setGain(brilliant); c.pre->setVibTremVolume(vib);
        double e = 0;
        for (int i = 0; i < int(rate); ++i) {
            const double y = c.step(float(0.05 * std::sin(w * i)));
            if (i > int(rate / 2)) e = std::max(e, std::abs(y));
        }
        return e;
    };
    const double normal = level(ClassA30Preamp::Input::Normal, 0.7f, 0.7f, 0.0f);
    const double normalOff = level(ClassA30Preamp::Input::Normal, 0.0f, 0.7f, 0.0f);
    const double brilliant = level(ClassA30Preamp::Input::Brilliant, 0.0f, 0.7f, 0.0f);
    const double brilliantNormalUp = level(ClassA30Preamp::Input::Brilliant, 0.7f, 0.7f, 0.0f);
    report("Normal input with Normal volume up reaches the speaker", normal > 0.5, fmt(normal, 2) + " V peak");
    report("Normal input with Normal volume at 0 is silent (< -40 dB re volume up)", normalOff < 0.01 * normal,
           fmt(normalOff * 1e3, 2) + " mV peak");
    // VR1 at 0 grounds R7: raising it loads the mixer with the wiper resistance, which the
    // Brilliant signal sees through R9 (the original mixer); it must not add signal.
    report("Brilliant input: Normal volume changes only the mixer load (< 3 dB)",
           std::abs(20 * std::log10(brilliantNormalUp / brilliant)) < 3.0,
           fmt(brilliant, 2) + " V -> " + fmt(brilliantNormalUp, 2) + " V");
}

void testVolumeFromZero() {
    std::cout << "\n--- Channel volume raised from 0 (no stale state) ---\n";
    constexpr double rate = 96000.0;
    // Silent input, vibrato running. Volume 0 for 3 s, then 0.6; compare with the same window
    // when the volume was 0.6 all along (the LFO's own low-frequency output).
    auto peakAfter = [&](float before) {
        Chain c(rate);
        c.pre->setInput(ClassA30Preamp::Input::VibTrem);
        c.pre->setGain(0.0f);
        c.pre->setVibTremVolume(before);
        for (int i = 0; i < int(3 * rate); ++i) (void)c.step(0.0f);
        c.pre->setVibTremVolume(0.6f);
        double p = 0;
        for (int i = 0; i < int(rate); ++i) p = std::max(p, std::abs(double(c.step(0.0f))));
        return p;
    };
    const double fromZero = peakAfter(0.0f), steady = peakAfter(0.6f);
    report("Vib/Trem volume 0 -> 0.6 with silent input gives no transient (peak < 2x steady + 0.1 V)",
           fromZero < 2.0 * steady + 0.1, fmt(fromZero, 3) + " V vs " + fmt(steady, 3) + " V steady");
}

void testModulatorGridsStayNegative() {
    std::cout << "\n--- V8 modulator grids stay below the cathode (depth preset VR5) ---\n";
    constexpr double rate = 96000.0;
    double worst = -1e9;
    std::string msg;
    for (int sp = 0; sp < 3; ++sp) {
        Chain c(rate);
        c.pre->setInput(ClassA30Preamp::Input::VibTrem);
        c.pre->setVibTremVolume(0.6f);
        c.pre->setVibTremSpeed(ClassA30VibTrem::Speed(sp));
        for (int i = 0; i < int(4 * rate); ++i) (void)c.step(0.0f);
        const auto& v = c.pre->getVibTrem();
        double vgk = -1e9;
        for (int i = 0; i < int(2 * rate); ++i) {
            (void)c.step(0.0f);
            vgk = std::max({vgk, v.v8Grid(0) - v.v8Cathode(), v.v8Grid(1) - v.v8Cathode()});
        }
        worst = std::max(worst, vgk);
        msg += fmt(vgk, 2) + " V; ";
    }
    // Grid current on the LFO peaks knocks at twice the LFO rate (heard at VR5 250k).
    report("V8 grid-cathode voltage stays below 0 V at every speed (no grid-current knock)", worst < 0.0,
           "max Vgk slow/medium/fast: " + msg);
}

void testRatedOutput() {
    std::cout << "\n--- Output power and cathode bias under drive ---\n";
    constexpr double rate = 192000.0;
    // OS/065 prints the rating (30 W) and the EL84 cathode at that output (12.5 V), not a
    // distortion figure. Drive the stage to the printed 30 W (output power rises
    // monotonically with drive) and check the cathode there. A THD threshold is not a
    // usable definition of the rated point: the crossover distortion of this zero-NFB
    // class AB stage sits at 5-6 % over a wide mid range (issue #46), so "power at 5 %
    // THD" jumps between 18 and 33 W for tiny law changes while the power is unchanged.
    double lo = 4.0, hi = 20.0;
    Drive d{};
    for (int it = 0; it < 9; ++it) {
        const double mid = 0.5 * (lo + hi);
        d = drive(mid, rate);
        (d.power < 30.0 ? lo : hi) = mid;
    }
    const Drive full = drive(20.0, rate);
    report("Stage reaches the printed 30 W below hard clipping (THD at 30 W < 8 %)", std::abs(d.power - 30.0) < 0.5 && d.thd < 0.08,
           fmt(d.power, 1) + " W at THD " + fmt(100 * d.thd, 1) + " %; full drive " + fmt(full.power, 1) + " W at THD " + fmt(100 * full.thd, 1) + " %");
    report("EL84 cathode at the printed 30 W near printed 12.5 V (+-1 V)", std::abs(d.vk - 12.5) < 1.0,
           fmt(d.vk) + " V at " + fmt(d.power, 1) + " W");

    // Sag comes from the supply parts: the drop of the 320 V node under drive equals
    // what the same supply gives for the same extra DC load current.
    const Drive idle = drive(0.0, rate);
    const double dV = idle.screenMean - d.screenMean;
    const double dI = d.ikMean - idle.ikMean;
    ClassA30PowerSupply ps;
    ps.prepare(48000.0);
    ClassA30PowerSupply::Loads l0{idle.plateMean, idle.g2Mean, idle.piMean, 1.07e-3, 4.3e-3};
    ps.settle(l0, 1.5);
    const double v0 = ps.getRails().screen;
    ClassA30PowerSupply::Loads l1{d.plateMean, d.g2Mean, d.piMean, 1.07e-3, 4.3e-3};
    ps.settle(l1, 1.5);
    const double v1 = ps.getRails().screen;
    const double expect = v0 - v1;
    report("Sag of the 320 V node follows the supply circuit (within 10 % of DC load-step)",
           dV > 0.0 && std::abs(dV / expect - 1.0) < 0.10,
           "drive: -" + fmt(dV) + " V for +" + fmt(dI * 1e3, 1) + " mA; DC step: -" + fmt(expect) + " V");
}

// ---------------------------------------------------------------------------
// 4b. The stage must see the voice coil with its eddy-current loss (VoiceCoil)
// ---------------------------------------------------------------------------
void testVoiceCoilLoad() {
    std::cout << "\n--- Voice coil as load of the output stage ---\n";
    using dsp::circuits::poweramps::VoiceCoil;
    constexpr double rate = 192000.0, re = 3.2, le = 0.325e-3;   // two Celestion Blue in parallel
    for (const double hz : {1000.0, 5000.0, 10000.0}) {
        auto pa = std::make_unique<PowerampEL84>();
        pa->prepare(rate);
        pa->setSpeakerLoad(re, le);
        pa->reset();
        std::complex<double> u = 0.0, i = 0.0;
        const int from = static_cast<int>(rate * 0.1), to = static_cast<int>(rate * 0.2);
        for (int k = 0; k < to; ++k) {
            const double ph = 2.0 * std::numbers::pi * hz * k / rate;
            const double y = pa->processSample(static_cast<float>(0.5 * std::sin(ph)));
            if (k >= from) { u += y * std::polar(1.0, -ph); i += pa->getLoadCurrent() * std::polar(1.0, -ph); }
        }
        const double z = std::abs(u / i), want = VoiceCoil::impedance(re, le, hz);
        report("Load impedance of the stage within 2 %", std::abs(z / want - 1.0) < 0.02, fmt(z) + " ohm (" + fmt(want) + ") at " + fmt(hz, 0) + " Hz");
    }
}

// ---------------------------------------------------------------------------
// 5. Solver robustness on hard edges (square drive, both input modes, 4x of 48/96 kHz)
// ---------------------------------------------------------------------------
void testHardEdges() {
    std::cout << "\n--- Output-stage solver on hard edges ---\n";
    bool finite = true, piConverged = true;
    int worstIt = 0, worstPiIt = 0;
    for (double rate : {192000.0, 384000.0}) {
        for (int linked = 0; linked < 2; ++linked) {
            for (double a : {1.0, 10.0, 100.0}) {
                auto pa = std::make_unique<PowerampEL84>();
                pa->prepare(rate);
                pa->setToneUnitSource(linked != 0, 324.0);
                pa->reset();
                const int n = static_cast<int>(0.2 * rate);
                for (int i = 0; i < n; ++i) {
                    const double ph = 2.0 * std::numbers::pi * 220.0 * i / rate;
                    const double x = a * (std::sin(ph) > 0.0 ? 1.0 : -1.0);
                    const float y = pa->processSample(static_cast<float>(x), static_cast<float>(2.0 * std::sin(0.5 * ph)));
                    finite = finite && std::isfinite(y);
                    worstIt = std::max(worstIt, pa->getLastOutputIterations());
                    worstPiIt = std::max(worstPiIt, pa->getPhaseInverter().lastIterations());
                    piConverged = piConverged && pa->getPhaseInverter().lastConverged();
                }
            }
        }
    }
    report("Output stage stays finite and converges below the 30-iteration cap", finite && worstIt < 30,
           "max Newton iterations " + std::to_string(worstIt));
    report("Phase-inverter network converges on every sample (no capped Newton)", piConverged,
           "max PI iterations " + std::to_string(worstPiIt));
}

// Picked notes through a pedal at full: V2a's anode meets its cathode and V2b's grid conducts
// amperes for an instant. Both solves must converge on every sample.
void testPedalLevel() {
    using namespace dsp::circuits;
    auto rig = std::make_unique<RigManager>();
    rig->setOversamplingEnabled(true);
    rig->prepare(48000.0, 128);
    rig->setRigPreset(RigPreset::ClassA30Chime);
    rig->setGain(1.0f); rig->setTreble(1.0f); rig->setBass(0.5f); rig->setMiddle(0.5f);
    rig->setPedalType(PedalType::GoldTransparentOD);
    rig->setPedalBypass(false);
    rig->setPedalDrive(1.0f); rig->setPedalTone(1.0f); rig->setPedalLevel(1.0f);
    std::vector<float> in(128), l(128), r(128);
    const unsigned v0 = rig->getClassA30Preamp().getV2Failures();
    const unsigned p0 = rig->getEL84Poweramp().getPhaseInverter().getFailures();
    bool finite = true;
    using Node = preamps::ClassA30Brilliant::Node;
    const auto& brilliant = rig->getClassA30Preamp().getBrilliant();
    double grid = -1000.0, cathode = 0.0, current = 0.0;
    for (int b = 0; b < 750; ++b) {
        for (int k = 0; k < 128; ++k) {
            const double t = (b * 128 + k) / 48000.0, tn = std::fmod(t, 0.25);
            in[k] = static_cast<float>(0.4 * std::exp(-6.0 * tn) * (std::sin(2 * 3.141592653589793 * 196.0 * t) + 0.6 * std::sin(2 * 3.141592653589793 * 1244.5 * t)));
        }
        rig->processBlockStereo(in.data(), l.data(), r.data(), 128);
        for (float y : l) finite = finite && std::isfinite(y);
        grid = std::max(grid, brilliant.nodeVoltage(Node::W));
        cathode = std::max(cathode, brilliant.nodeVoltage(Node::K2));
        current = std::max(current, brilliant.v2aGridCurrent());
    }
    // V1a feeds the grid of V2a through 220k || ra and C3: its grid current cannot exceed what
    // 290 V drive through the anode load, and the grid stays near its cathode.
    report("V2a grid current loads the volume pot", current > 1.0e-4 && current < 290.0 / 220.0e3 && grid < 5.0 && cathode < 3.0,
           "grid up to " + fmt(grid) + " V, " + fmt(1e3 * current) + " mA, cathode up to " + fmt(cathode) + " V");
    const unsigned v = rig->getClassA30Preamp().getV2Failures() - v0;
    const unsigned p = rig->getEL84Poweramp().getPhaseInverter().getFailures() - p0;
    report("Preamp and phase inverter converge at pedal level", finite && v == 0 && p == 0,
           "V2 " + std::to_string(v) + ", phase inverter " + std::to_string(p) + " unfinished samples");
}

} // namespace

int main() {
    std::cout << "=== AC30 output section reference tests ===\n";
    testEL84Table();
    testEL84Interpolation();
    testEL84PushPullPhilips();
    testQuiescent();
    testPhaseInverterResponse();
    testRatedOutput();
    testVoiceCoilLoad();
    testHardEdges();
    test12AU7Law();
    testChannelQuiescent();
    testOscillator();
    testVibTrem();
    testNormalChannel();
    testVolumeFromZero();
    testModulatorGridsStayNegative();
    testPedalLevel();
    std::cout << "\nAC30 OUTPUT SUMMARY: " << gPasses << " PASSED, " << gFailures << " FAILED.\n";
    return gFailures == 0 ? 0 : 1;
}
