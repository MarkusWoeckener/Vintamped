// Issue #51: small-signal k2/k3 of the tube stages that used the bilinear Triode2DLUT must not
// depend periodically on the operating point (supply). Same measurement as #48
// (tests/test_ab763_complete.cpp, testSupplyIndependentSmallSignal), applied to the stages of the
// other models, plus law/table accuracy gates for the C1 evaluation.
//
// Build with -DTRIODE_C1_SWEEP_ONLY to run only the sweeps (used to measure main for the PR).
#include <cstring>
#include "dsp/circuits/poweramps/ClassA30PhaseInverter.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"
#include "dsp/circuits/preamps/DualInputStage.h"
#include "dsp/wdf/Triode12AX7.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace {

int failures = 0;

std::string fmt(double v, int p) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(p) << v;
    return s.str();
}

void check(bool ok, const std::string& name, const std::string& detail = "") {
    std::cout << (ok ? "PASS " : "FAIL ") << name << (detail.empty() ? "" : "  [" + detail + "]") << "\n";
    if (!ok) ++failures;
}

struct Harmonics { double h1 = 0, k2 = 0, k3 = 0; };

// One stage step: (input sample, supply) -> output sample.
using Stage = std::function<double(double, double)>;
using Factory = std::function<Stage(double supply)>;

constexpr double kRate = 48000.0;

Harmonics measure(const Factory& make, double supply, double amp) {
    Stage step = make(supply);
    const int period = static_cast<int>(kRate / 1000.0);
    const int settle = period * 300, meas = period * 50;
    double re[4]{}, im[4]{}, mean = 0;
    std::vector<double> y(meas);
    for (int n = 0; n < settle + meas; ++n) {
        const double ph = 2.0 * std::numbers::pi * 1000.0 * n / kRate;
        const double out = step(amp * std::sin(ph), supply);
        if (n < settle) continue;
        y[n - settle] = out;
        mean += out;
    }
    mean /= meas;
    for (int n = 0; n < meas; ++n) {
        const double ph = 2.0 * std::numbers::pi * 1000.0 * (n + settle) / kRate;
        for (int h = 1; h <= 3; ++h) { re[h] += (y[n] - mean) * std::cos(h * ph); im[h] += (y[n] - mean) * std::sin(h * ph); }
    }
    auto mag = [&](int h) { return 2.0 * std::hypot(re[h], im[h]) / meas; };
    return {mag(1), mag(2) / mag(1), mag(3) / mag(1)};
}

struct SweepGate { double k2Curv, k3Max, gainSpan; };

// Supply sweep +-8 V around nominal in 0.25 V steps. Gate on the second difference of k2 (a table
// ripple shows as second differences of the order of the k2 swing), k3 and the gain span.
void sweep(const std::string& name, const Factory& make, double nominal, double amp, const SweepGate& g) {
    std::vector<Harmonics> r;
    double k2min = 1e9, k2max = 0, k3max = 0, gmin = 1e9, gmax = 0, curv = 0;
    for (double v = nominal - 8.0; v <= nominal + 8.0 + 1e-9; v += 0.25) {
        r.push_back(measure(make, v, amp));
        const auto& h = r.back();
        k2min = std::min(k2min, h.k2); k2max = std::max(k2max, h.k2); k3max = std::max(k3max, h.k3);
        gmin = std::min(gmin, h.h1); gmax = std::max(gmax, h.h1);
    }
    for (size_t i = 1; i + 1 < r.size(); ++i) curv = std::max(curv, std::abs(r[i + 1].k2 - 2 * r[i].k2 + r[i - 1].k2));
    const std::string detail = "k2 " + fmt(100 * k2min, 3) + "-" + fmt(100 * k2max, 3) + " %, max 2nd diff " +
                               fmt(100 * curv, 4) + " %, k3 max " + fmt(100 * k3max, 3) + " %, gain " +
                               fmt(gmin / amp, 3) + "-" + fmt(gmax / amp, 3);
    check(curv < g.k2Curv && k3max < g.k3Max && (gmax - gmin) / gmin < g.gainSpan,
          name + ": small-signal k2/k3 smooth over supply " + fmt(nominal - 8, 0) + "-" + fmt(nominal + 8, 0) + " V", detail);
}

// --- stage factories (each builds a fresh stage at the given supply and settles its DC) -------

Factory tweedInput() {   // 5F6-A V1 (GE 12AY7 table), Bright+Normal mixer
    return [](double supply) -> Stage {
        auto s = std::make_shared<dsp::circuits::preamps::DualInputStage>(false);
        s->prepare(kRate);
        s->setSupplyVoltage(supply);
        s->reset();
        return [s](double x, double) { return double(s->processSample(float(x))); };
    };
}

Factory britInput() {  // JTM45/Bluesbreaker-style dual input (Koren 12AX7)
    return [](double supply) -> Stage {
        auto s = std::make_shared<dsp::circuits::preamps::DualInputStage>(true);
        s->prepare(kRate);
        s->setSupplyVoltage(supply);
        s->reset();
        return [s](double x, double) { return double(s->processSample(float(x))); };
    };
}

Factory triodeStage(float ra, float rk, float ck, float rg, float cout, float rl,
                    dsp::wdf::TriodeKorenParameters p = dsp::wdf::make12AX7Params(), float rdc = -1.0f) {
    return [=](double supply) -> Stage {
        auto s = std::make_shared<dsp::wdf::TriodeStage>(ra, rk, ck, rg, float(supply), cout, rl, p, rdc);
        s->prepare(kRate);
        s->setSupplyVoltage(float(supply));
        for (int i = 0; i < 4800; ++i) (void)s->processSample(0.0f);
        return [s](double x, double) { return double(s->processSample(float(x))); };
    };
}

Factory classA30PhaseInverter(double vkEl) {  // AC30 Top Boost network + LTP (GE 12AX7 table)
    return [vkEl](double vPi) -> Stage {
        auto s = std::make_shared<dsp::circuits::poweramps::ClassA30PhaseInverter>();
        s->prepare(kRate);
        s->setSourceResistance(324.0);
        s->resetToOperatingPoint(vPi, vkEl);
        return [s, vkEl](double x, double v) { const auto& o = s->process(x, v, vkEl); return o.u1 - o.u2; };
    };
}

#ifndef TRIODE_C1_SWEEP_ONLY
// --- law / table accuracy -------------------------------------------------------------------

void testKorenLaw() {
    using namespace dsp::wdf;
    for (const auto& [name, p] : {std::pair{std::string("12AX7"), make12AX7Params()},
                                  std::pair{std::string("12AT7 parallel"), make12AT7ParallelParams()}}) {
        Triode2DLUT lut(p);
        TriodeKorenSmooth ref(p);
        double eI = 0, eM = 0, eP = 0, eX = 0;
        for (double vg = -40.0; vg <= 8.0; vg += 0.37)
            for (double vp = 0.05; vp <= 700.0; vp *= 1.07) {
                double i, m, g, x, ri, rm, rg;
                lut.lookupIaAndDerivativesCrossDouble(vg, vp, i, m, g, x);
                ref.evalExact(vg, vp, ri, rm, rg);
                if (ri < 1e-9) continue;   // below 1 nA: relative error meaningless
                eI = std::max(eI, std::abs(i / ri - 1));
                eM = std::max(eM, std::abs(m - rm) / std::max(rm, 1e-9));
                eP = std::max(eP, std::abs(g - rg) / std::max(rg, 1e-12));
                // Cross derivative against a central difference of the exact gm.
                const double h = 1e-3 * std::max(1.0, vp);
                double a, b, c, d1, d2, e;
                ref.evalExact(vg, vp + h, a, d1, b);
                ref.evalExact(vg, vp - h, c, d2, e);
                const double fd = (d1 - d2) / (2 * h);
                if (std::abs(fd) > 1e-12) eX = std::max(eX, std::abs(x - fd) / std::abs(fd));
            }
        check(eI < 1e-7 && eM < 1e-6 && eP < 1e-6,
              name + " Koren tube: Triode2DLUT now evaluates the exact law (C1)",
              "Ia " + fmt(eI * 1e9, 1) + "e-9, gm " + fmt(eM * 1e9, 1) + "e-9, gp " + fmt(eP * 1e9, 1) + "e-9");
        check(eX < 1e-3, name + " cross derivative gmp vs finite difference", fmt(eX * 1e6, 1) + "e-6");
    }
}

void testManufacturerTable(const std::string& name, const dsp::wdf::TriodeKorenParameters& p,
                           const dsp::wdf::TriodeTableC1::Table& table) {
    using namespace dsp::wdf;
    Triode2DLUT lut(p);
    // 1. Stored nodes reproduced exactly.
    double eNode = 0;
    for (int g = 0; g < 256; ++g)
        for (int a = 1; a < 256; ++a) {
            const double ref = table[g][a];
            if (ref <= 0) continue;
            const double vg = -30.0 + g / TriodeTableC1::kUg, vp = a / TriodeTableC1::kUp;
            eNode = std::max(eNode, std::abs(lut.lookupIaDouble(vg, vp) / ref - 1));
        }
    check(eNode < 1e-6, name + ": C1 table reproduces every stored node", fmt(eNode * 1e9, 2) + "e-9 relative");
    // 2. gm and gp continuous across grid lines (bilinear: jumps of the order of the slope change).
    double jumpC1 = 0, jumpBil = 0;
    const double eps = 1e-7;
    for (double vg = -6.0; vg <= 0.0; vg += 0.11)
        for (int a = 10; a < 220; a += 3) {
            const double vp = a / TriodeTableC1::kUp;   // anode grid line
            double i1, m1, p1, i2, m2, p2, b1, bm1, bp1, b2, bm2, bp2;
            lut.lookupIaAndDerivativesDouble(vg, vp - eps, i1, m1, p1);
            lut.lookupIaAndDerivativesDouble(vg, vp + eps, i2, m2, p2);
            lut.lookupBilinearDouble(vg, vp - eps, b1, bm1, bp1);
            lut.lookupBilinearDouble(vg, vp + eps, b2, bm2, bp2);
            if (p1 <= 1e-9) continue;
            jumpC1 = std::max(jumpC1, std::abs(p2 - p1) / p1);
            jumpBil = std::max(jumpBil, std::abs(bp2 - bp1) / std::max(bp1, 1e-12));
        }
    check(jumpC1 < 1e-5, name + ": gp continuous across anode grid lines",
          "C1 " + fmt(100 * jumpC1, 5) + " %, bilinear " + fmt(100 * jumpBil, 2) + " %");
    // 3. Finite, non-negative current; slopes non-negative up to a bound. PCHIP node slopes keep
    //    every grid line monotone; inside a cell the bicubic patch can dip by a few 10 nS where the
    //    table's monotone envelope has plateaus (deep cutoff, Ia of a few uA). Bound: 1e-7 S, i.e.
    //    below 1e-4 of the nominal 12AX7 gm (1.6 mA/V).
    int bad = 0;
    double worstNeg = 0;
    for (double vg = -29.9; vg < 6.0; vg += 0.173)
        for (double vp = 0.3; vp < 499.0; vp += 0.61) {
            double i, m, g;
            lut.lookupIaAndDerivativesDouble(vg, vp, i, m, g);
            bad += !(std::isfinite(i) && std::isfinite(m) && std::isfinite(g) && i >= 0);
            worstNeg = std::min({worstNeg, m, g});
        }
    // 4. Outside the table the returned slopes are the derivatives of the returned current
    //    (consistent Jacobian for the Newton solvers), checked by central differences.
    double worstFd = 0;
    for (double vg : {-12.83, -4.0, -1.0, 0.0, 3.0, 7.5, 9.0})
        for (double vp : {120.0, 350.0, 520.0, 550.0, 700.0}) {
            if (vg <= 6.0 && vp <= 500.0) continue;
            double i, m, g;
            lut.lookupIaAndDerivativesDouble(vg, vp, i, m, g);
            const double hg = 1e-4, hp = 1e-3;
            const double fdm = (lut.lookupIaDouble(vg + hg, vp) - lut.lookupIaDouble(vg - hg, vp)) / (2 * hg);
            const double fdp = (lut.lookupIaDouble(vg, vp + hp) - lut.lookupIaDouble(vg, vp - hp)) / (2 * hp);
            if (i <= 0) continue;
            const double scale = std::max({std::abs(m), std::abs(fdm), 1e-6});
            const double scaleP = std::max({std::abs(g), std::abs(fdp), 1e-7});
            worstFd = std::max({worstFd, std::abs(m - fdm) / scale, std::abs(g - fdp) / scaleP});
        }
    check(worstFd < 1e-4, name + ": edge continuation slopes match finite differences", fmt(worstFd * 1e6, 2) + "e-6 relative");
    check(bad == 0 && worstNeg > -1e-7, name + ": current finite and non-negative, gm/gp not below -1e-7 S",
          std::to_string(bad) + " bad points, most negative slope " + fmt(worstNeg * 1e9, 2) + " nS");
    // 4. The current-only path (residual-only Newton trials, #66) is bit-identical to the full
    //    evaluation's Ia, inside the table, beyond both upper edges, at Vpk <= 0 and below Vgk min.
    {
        long mismatches = 0, n = 0;
        for (double vg = -31.0; vg <= 9.0; vg += 0.0173)
            for (double vp = -3.0; vp <= 620.0; vp += 0.731) {
                double ia, gm, gp;
                lut.lookupIaAndDerivativesDouble(vg, vp, ia, gm, gp);
                const double only = lut.lookupIaDouble(vg, vp);
                ++n;
                if (std::memcmp(&ia, &only, sizeof(double)) != 0) ++mismatches;
            }
        check(mismatches == 0, name + ": current-only evaluation bit-identical to full evaluation",
              std::to_string(mismatches) + " of " + std::to_string(n) + " points differ");
    }
    // 5. The four-lane evaluation (Blackface 2x12, #117) is bit-identical to eval() per lane,
    //    with lanes inside the table, beyond the upper edges, at Vpk <= 0 and below Vgk min mixed.
    {
        const auto& c1 = TriodeTableC1::shared(table);
        long mismatches = 0, n = 0;
        double vg[4], vp[4];
        int l = 0;
        for (double g = -31.0; g <= 9.0; g += 0.0173)
            for (double a = -3.0; a <= 620.0; a += 0.731) {
                vg[l] = g; vp[l] = a + 37.0 * l;
                if (++l < 4) continue;
                l = 0;
                double ia4[4], gm4[4], gp4[4];
                c1.eval4(vg, vp, ia4, gm4, gp4);
                for (int k = 0; k < 4; ++k) {
                    double ia, gm, gp;
                    c1.eval(vg[k], vp[k], ia, gm, gp);
                    ++n;
                    if (std::memcmp(&ia, &ia4[k], sizeof(double)) != 0 || std::memcmp(&gm, &gm4[k], sizeof(double)) != 0
                        || std::memcmp(&gp, &gp4[k], sizeof(double)) != 0) ++mismatches;
                }
            }
        check(mismatches == 0, name + ": four-lane evaluation bit-identical to eval()",
              std::to_string(mismatches) + " of " + std::to_string(n) + " points differ");
    }
}
#endif

}  // namespace

int main() {
    std::cout << "=== Issue #51: C1 tube evaluation in all models ===\n";
#ifndef TRIODE_C1_SWEEP_ONLY
    testKorenLaw();
    testManufacturerTable("GE 12AX7", dsp::wdf::makeDataSheet12AX7Params(), dsp::wdf::data_sheet_12ax7::table);
    testManufacturerTable("GE 12AY7", dsp::wdf::make12AY7Params(), dsp::wdf::data_sheet_12ay7::table);
#endif
    // Gates: k2 second difference < 0.02 %, k3 < 0.1 %, gain span < 1 %. On main (bilinear table)
    // every swept stage fails at least one of them (k2 up to 5.5 %, 2nd diff up to 1.2 %).
    const SweepGate gate{2e-4, 1e-3, 0.01};
    // Bassman 5F6-A V1 (12AY7, both channels), supply node from TweedPowerSupply ~325 V.
    sweep("Bassman V1 dual input (GE 12AY7)", tweedInput(), 325.0, 0.01, gate);
    // JTM45/Bluesbreaker V1 dual input (Koren 12AX7), ~310 V.
    sweep("Marshall V1 dual input (12AX7)", britInput(), 310.0, 0.01, gate);
    // AC30 V1 (model values in ClassA30Preamp: 220k/3k/12.5u, 290 V).
    sweep("AC30 V1 input stage (12AX7)", triodeStage(220000.f, 3000.f, 12.5e-6f, 68000.f, 500e-12f, 500000.f), 290.0, 0.01, gate);
    // JCM800 V1a (100k/2k7/0.68u, 350 V).
    sweep("JCM800 V1a (12AX7)", triodeStage(100000.f, 2700.f, 0.68e-6f, 68000.f, 22e-9f, 1470000.f), 350.0, 0.01, gate);
    // AB763 reverb driver (12AT7 parallel, 22.8k/2k2/25u, 410 V).
    sweep("AB763 reverb driver (12AT7)", triodeStage(22800.f, 2200.f, 25e-6f, 1000000.f, 100e-9f, 22800.f,
                                                     dsp::wdf::make12AT7ParallelParams(), 1500.f), 410.0, 0.1, gate);
    // AC30 PI (OS/065 Top Boost network + LTP, GE 12AX7) at the PI node from the EL84 poweramp.
    {
        auto pa = std::make_unique<dsp::circuits::poweramps::PowerampEL84>();
        pa->prepare(kRate);
        const double vPi = pa->getRails().phaseInverter, vk = pa->getCathodeVoltage();
        sweep("AC30 phase inverter (GE 12AX7)", classA30PhaseInverter(vk), vPi, 0.01, gate);
    }
    std::cout << (failures == 0 ? "ALL PASS\n" : "FAILURES: " + std::to_string(failures) + "\n");
    return failures == 0 ? 0 : 1;
}
