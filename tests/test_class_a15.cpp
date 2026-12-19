// Class-A 15 '60 (EF86 Normal channel, 2x EL84, EZ81), issue #107.
//
// References, all independent of the processing path:
//  1. EF86 law against the Philips EF86 data sheet (4.4.1956): typical operating
//     point (Va 250, Vg2 140, Vg1 -2 V: Ia 3.0 mA, Ig2 0.6 mA, S 2.0 mA/V) and the
//     pentode resistance-coupled tables of sheet 2 (cathode current and gain for
//     Ra 100k / 220k at Vb 200..400 V). The DC point of each table row is solved
//     here with a numeric Newton on the printed resistors.
//  2. EZ81 law against the Philips EZ81 sheet (9.9.1957): capacitor-input DC output
//     at 150 mA for 2x250 V / 150 R, 2x300 V / 200 R, 2x350 V / 240 R with 50 uF.
//  3. Idle DC voltages printed on JMI drawing OA/031 (29-4-60): C40 325 V, C41 315 V,
//     EF86 anode 90 V and cathode 2.7 V, ECC83 cathodes 56 V and anodes 220 V,
//     EL84 anodes 310 V.
//  4. Controls: Volume raises the level monotonically; Cut lowers the treble
//     (3 kHz against 300 Hz); Brilliance raises the treble at mid volume.
//  5. Output power (440 Hz at volume 10, 15 R tap): fundamental power at 5 % THD
//     within 12..20 W of the 15 W rating; at full drive every Newton solve converged.
//  6. Rate independence: idle HT and EL84 cathode at 96 and 192 kHz agree.
//  7. Picked notes at pedal level (4 V, clipped): the EF86 anode is slammed into its knee
//     several times per note; every sample converges, within 40 steps.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/poweramps/ClassA15PowerSupply.h"
#include "dsp/circuits/poweramps/PowerampClassA15.h"
#include "dsp/circuits/preamps/EF86DataSheet.h"

using dsp::circuits::poweramps::ClassA15PowerSupply;
using dsp::circuits::poweramps::PowerampClassA15;
using dsp::circuits::preamps::EF86DataSheet;

namespace {
int failures = 0;

void report(const std::string& name, bool ok, const std::string& detail) {
    std::printf("[%s] %s: %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (!ok) ++failures;
}

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0, double d = 0.0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c, d);
    return buf;
}

double relErr(double got, double want) { return std::abs(got / want - 1.0); }

// --- 1. EF86 --------------------------------------------------------------------
void testEf86Typical() {
    const auto r = EF86DataSheet::evaluate(-2.0, 140.0, 250.0);
    const double h = 1e-3;
    const double s = (EF86DataSheet::evaluate(-2.0 + h, 140.0, 250.0).ia -
                      EF86DataSheet::evaluate(-2.0 - h, 140.0, 250.0).ia) / (2 * h);
    report("EF86 typical Ia", relErr(r.ia, 3.0e-3) < 0.05, fmt("%.3f mA (sheet 3.0)", r.ia * 1e3));
    report("EF86 typical Ig2", relErr(r.ig2, 0.6e-3) < 0.08, fmt("%.3f mA (sheet 0.6)", r.ig2 * 1e3));
    report("EF86 typical S", relErr(s, 2.0e-3) < 0.10, fmt("%.3f mA/V (sheet 2.0)", s * 1e3));
}

struct RcRow { double ra, rgNext, vb, ikmA, rg2, rk, gain; };

void testEf86ResistanceCoupled() {
    // Sheet 2, pentode connection, cathode and screen decoupled.
    const RcRow rows[] = {
        {100e3, 330e3, 400, 3.3, 390e3, 1000, 124}, {100e3, 330e3, 350, 2.9, 390e3, 1000, 120},
        {100e3, 330e3, 300, 2.5, 390e3, 1000, 116}, {100e3, 330e3, 250, 2.1, 390e3, 1000, 112},
        {100e3, 330e3, 200, 1.7, 390e3, 1000, 106},
        {220e3, 680e3, 400, 1.6, 1e6, 2200, 200},   {220e3, 680e3, 350, 1.4, 1e6, 2200, 196},
        {220e3, 680e3, 300, 1.1, 1e6, 2200, 188},   {220e3, 680e3, 250, 0.9, 1e6, 2200, 180},
        {220e3, 680e3, 200, 0.8, 1e6, 2200, 170},
    };
    double worstIk = 0, worstGain = 0;
    for (const auto& row : rows) {
        // Unknowns: Vk, Va, Vs (to ground). Grid at 0 V.
        std::array<double, 3> x{1.5, row.vb * 0.5, row.vb * 0.4};
        auto residual = [&](const std::array<double, 3>& v) {
            const auto t = EF86DataSheet::evaluate(-v[0], v[2] - v[0], v[1] - v[0]);
            return std::array<double, 3>{t.ia + t.ig2 - v[0] / row.rk,
                                         t.ia - (row.vb - v[1]) / row.ra,
                                         t.ig2 - (row.vb - v[2]) / row.rg2};
        };
        for (int it = 0; it < 60; ++it) {
            const auto f = residual(x);
            double J[3][3];
            for (int j = 0; j < 3; ++j) {
                auto xp = x; xp[j] += 1e-4;
                const auto fp = residual(xp);
                for (int i = 0; i < 3; ++i) J[i][j] = (fp[i] - f[i]) / 1e-4;
            }
            // Cramer's rule on the 3x3 system.
            auto det = [](double m[3][3]) {
                return m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                       m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
            };
            const double D = det(J);
            std::array<double, 3> d{};
            for (int c = 0; c < 3; ++c) {
                double M[3][3];
                for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) M[i][j] = j == c ? -f[i] : J[i][j];
                d[c] = det(M) / D;
            }
            for (int i = 0; i < 3; ++i) x[i] += std::clamp(d[i], -20.0, 20.0);
        }
        const auto t = EF86DataSheet::evaluate(-x[0], x[2] - x[0], x[1] - x[0]);
        const double ik = t.ia + t.ig2;
        // Small-signal gain with decoupled cathode and screen: gm / (G_load + ga).
        const double gLoad = 1.0 / row.ra + 1.0 / row.rgNext;
        const double gain = t.dIa_dVg / (gLoad + t.dIa_dVa);
        worstIk = std::max(worstIk, relErr(ik, row.ikmA * 1e-3));
        worstGain = std::max(worstGain, relErr(gain, row.gain));
        std::printf("  Ra %.0fk Vb %.0f: Ik %.2f mA (sheet %.1f), gain %.0f (sheet %.0f)\n",
                    row.ra / 1e3, row.vb, ik * 1e3, row.ikmA, gain, row.gain);
    }
    report("EF86 RC table cathode current", worstIk < 0.08, fmt("worst %.1f %% (limit 8 %%)", worstIk * 100));
    report("EF86 RC table gain", worstGain < 0.08, fmt("worst %.1f %% (limit 8 %%)", worstGain * 100));
}

// --- 2. EZ81 --------------------------------------------------------------------
void testEz81() {
    struct Row { double vrms, rt, vout; };
    const Row rows[] = {{250, 150, 245}, {300, 200, 293}, {350, 240, 347}};
    double worst = 0;
    for (const auto& row : rows) {
        ClassA15PowerSupply supply;
        ClassA15PowerSupply::Parameters p;
        p.secondaryRms = row.vrms;
        p.windingOhm = row.rt;
        p.reservoirF = 50e-6;
        p.chokeOhm = 0.0;
        p.vibTremCurrent = 0.0;
        supply.setParameters(p);
        supply.prepare(48000.0);
        supply.resetState();
        const ClassA15PowerSupply::Loads loads{0.150, 0.0, 0.0};
        supply.settle(loads, 2.0);
        double sum = 0;
        const int n = 48000;
        for (int i = 0; i < n; ++i) sum += supply.process(loads).reservoir;
        const double v = sum / n;
        worst = std::max(worst, relErr(v, row.vout));
        std::printf("  2x%.0f V / %.0f R at 150 mA: %.1f V (sheet %.0f)\n", row.vrms, row.rt, v, row.vout);
    }
    report("EZ81 capacitor-input output at 150 mA", worst < 0.015, fmt("worst %.2f %% (limit 1.5 %%)", worst * 100));
}

// --- 3. Idle DC against OA/031 --------------------------------------------------
void testIdleVoltages() {
    auto amp = std::make_unique<PowerampClassA15>();
    amp->setVolume(0.5f);
    amp->prepare(192000.0);
    for (int i = 0; i < 192000 / 2; ++i) (void)amp->processSample(0.0f);
    const auto& o = amp->getNetwork().last();
    const auto r = amp->getRails();
    struct Check { const char* name; double got, printed, tol; };
    const Check checks[] = {
        {"C40 reservoir", r.reservoir, 325, 0.03},
        {"C41 HT / OT centre tap", r.ht, 315, 0.03},
        {"EF86 anode", o.ef86Anode, 90, 0.10},
        {"EF86 cathode", o.ef86Cathode, 2.7, 0.15},
        {"ECC83 cathodes", o.cathode, 56, 0.15},
        {"ECC83 anode 1", o.plate1, 220, 0.05},
        {"ECC83 anode 2", o.plate2, 220, 0.05},
        {"EL84 anode 1", amp->getPlateVoltage(0), 310, 0.03},
        {"EL84 anode 2", amp->getPlateVoltage(1), 310, 0.03},
    };
    for (const auto& c : checks)
        report(std::string("OA/031 idle ") + c.name, relErr(c.got, c.printed) < c.tol,
               fmt("%.2f V (printed %.1f V, limit %.0f %%)", c.got, c.printed, c.tol * 100));
}

double toneLevel(PowerampClassA15& amp, double freq, double fs, double in) {
    amp.reset();
    const int settle = int(fs * 0.15), n = int(fs * 0.1);
    double re = 0, im = 0;
    for (int i = 0; i < settle + n; ++i) {
        const double x = in * std::sin(2 * std::numbers::pi * freq * i / fs);
        const double y = amp.processSample(float(x));
        if (i >= settle) {
            re += y * std::cos(2 * std::numbers::pi * freq * i / fs);
            im += y * std::sin(2 * std::numbers::pi * freq * i / fs);
        }
    }
    return 2.0 * std::hypot(re, im) / n;
}

// --- 4. Controls -----------------------------------------------------------------
void testControls() {
    const double fs = 96000.0;
    auto amp = std::make_unique<PowerampClassA15>();
    amp->prepare(fs);
    double last = 0;
    bool monotonic = true;
    std::string levels;
    for (float v : {0.1f, 0.3f, 0.5f, 0.7f}) {
        amp->setVolume(v);
        const double l = toneLevel(*amp, 1000, fs, 0.01);
        monotonic = monotonic && l > last * 1.05;
        last = l;
        levels += fmt("%.3f ", l);
    }
    report("Volume raises the level", monotonic, "1 kHz out at 10 mV in: " + levels + "V");

    amp->setVolume(0.3f);
    auto tilt = [&]() { return toneLevel(*amp, 3000, fs, 0.005) / toneLevel(*amp, 300, fs, 0.005); };
    amp->setCut(0.0f);
    const double open = tilt();
    amp->setCut(1.0f);
    const double cut = tilt();
    amp->setCut(0.0f);
    report("Cut lowers the treble", 20 * std::log10(cut / open) < -6.0,
           fmt("3 kHz / 300 Hz: open %.2f, full cut %.2f (%.1f dB)", open, cut, 20 * std::log10(cut / open)));

    amp->setBrilliance(false);
    const double dull = tilt();
    amp->setBrilliance(true);
    const double bright = tilt();
    amp->setBrilliance(false);
    report("Brilliance raises the treble", 20 * std::log10(bright / dull) > 1.0,
           fmt("3 kHz / 300 Hz: off %.2f, on %.2f (%.1f dB)", dull, bright, 20 * std::log10(bright / dull)));
}

// --- 5. Output power and full drive ----------------------------------------------
// Fundamental power and THD of a 440 Hz tone at volume 10 into the 15 R tap.
struct Drive { double fundamentalW, thd; bool converged, finite; int maxIt; };

Drive drive(double in) {
    const double fs = 192000.0;
    auto amp = std::make_unique<PowerampClassA15>();
    amp->setSpeakerLoad(15.0, 0.0);
    amp->setVolume(1.0f);
    amp->prepare(fs);
    double re = 0, im = 0, sumsq = 0;
    int n = 0;
    Drive d{0, 0, true, true, 0};
    for (int i = 0; i < int(fs * 0.4); ++i) {
        const double ph = 2 * std::numbers::pi * 440.0 * i / fs;
        const double y = amp->processSample(float(in * std::sin(ph)));
        d.finite = d.finite && std::isfinite(y);
        d.converged = d.converged && amp->getNetwork().lastConverged();
        d.maxIt = std::max(d.maxIt, amp->getNetwork().lastIterations());
        if (i >= int(fs * 0.3)) { re += y * std::cos(ph); im += y * std::sin(ph); sumsq += y * y; ++n; }
    }
    const double a1 = 2.0 * std::hypot(re, im) / n;
    d.fundamentalW = a1 * a1 / 2.0 / 15.0;
    const double total = sumsq / n / 15.0;
    d.thd = std::sqrt(std::max(0.0, total - d.fundamentalW) / d.fundamentalW);
    return d;
}

void testOutputPower() {
    // Rated output of the combo: 15 W. Measured at the first input level (1 mV steps)
    // where the THD reaches 5 %.
    double at5 = 0, level = 0;
    for (double in = 0.001; in < 0.05; in += 0.001) {
        const auto d = drive(in);
        if (d.thd >= 0.05) { at5 = d.fundamentalW; level = in; break; }
    }
    report("Output power at 5 % THD into 15 R", at5 > 12.0 && at5 < 20.0,
           fmt("%.1f W at %.0f mV input (rating 15 W, limits 12..20 W)", at5, level * 1e3));

    const auto full = drive(0.5);
    report("Full drive network converged", full.converged && full.finite,
           fmt("500 mV input: fundamental %.1f W, THD %.0f %%, max %.0f iterations",
               full.fundamentalW, full.thd * 100, full.maxIt));
}

// --- 6. Rate independence --------------------------------------------------------
void testRateIndependence() {
    auto idle = [](double fs) {
        auto amp = std::make_unique<PowerampClassA15>();
        amp->setVolume(0.5f);
        amp->prepare(fs);
        for (int i = 0; i < int(fs * 0.5); ++i) (void)amp->processSample(0.0f);
        return std::pair{amp->getRails().ht, double(amp->getCathodeVoltage())};
    };
    const auto a = idle(96000.0), b = idle(192000.0);
    report("Idle HT and EL84 cathode independent of rate",
           std::abs(a.first - b.first) < 0.5 && std::abs(a.second - b.second) < 0.05,
           fmt("HT %.2f / %.2f V, Vk %.3f / %.3f V", a.first, b.first, a.second, b.second));
}

// --- 7. Pedal level ---------------------------------------------------------------
void testPedalLevel() {
    constexpr double fs = 192000.0;
    auto amp = std::make_unique<PowerampClassA15>();
    amp->prepare(fs);
    amp->setVolume(0.55f);
    amp->setCut(0.5f);
    const unsigned f0 = amp->getNetwork().getFailures();
    int worst = 0;
    bool finite = true;
    for (int i = 0; i < int(fs * 2.0); ++i) {
        const double t = i / fs, tn = std::fmod(t, 0.25);
        const double x = std::exp(-6.0 * tn) * (std::sin(2 * std::numbers::pi * 196.0 * t) + 0.6 * std::sin(2 * std::numbers::pi * 1244.5 * t));
        finite = finite && std::isfinite(amp->processSample(static_cast<float>(4.0 * std::tanh(8.0 * x))));
        worst = std::max(worst, amp->getNetwork().lastIterations());
    }
    const unsigned f = amp->getNetwork().getFailures() - f0;
    report("Pedal level converges on every sample", finite && f == 0 && worst <= 40,
           fmt("%.0f failures, at most %.0f iterations", double(f), double(worst)));
}
} // namespace

int main() {
    std::printf("=== Class-A 15 '60 (issue #107) ===\n");
    testEf86Typical();
    testEf86ResistanceCoupled();
    testEz81();
    testIdleVoltages();
    testControls();
    testOutputPower();
    testRateIndependence();
    testPedalLevel();
    std::printf("CLASS-A 15 SUMMARY: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
