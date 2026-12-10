// JCM800 2203 HT supply built from the drawing (issue #43).
//
// Circuit: Marshall "2203 STD Output Stage & PSU" (iss. 6, 7-12-88) and
// "2203 STD Preamp" (iss. 4, 19-5-88); undrawn values from the Hammond 290HX
// (mains TX) and 194F (choke) drawings, see BritLeadPowerSupply.h.
// References computed here, independently of the processing path:
//  1. Transformer: no-load secondary at 240 V mains and the referred winding
//     resistance reproduce Hammond's full-load rating (356 V at 420 mA, +-1 V).
//  2. Bridge open circuit: the reservoir charges to the secondary peak minus two
//     1N4007 drops at microamps (sqrt(2) * 367.8 V - < 2 V).
//  3. DC chain at idle (means over one mains period): choke DCR, R29 and R8 drops
//     follow Ohm's law with the node currents (+-0.1 V).
//  4. Idle anode B+ inside the range reported for stock 2203s (450..500 V; the
//     drawing prints no voltages).
//  5. Full drive (440 Hz, 192 kHz) within +-10 % of Marshall's "115 W RMS typical
//     power at clipping" (2203 spec sheet, 11/81).
//  6. Sag and recovery: B+ drops by > 20 V under full drive and returns to the
//     idle mean within 0.5 V after 2 s of silence.
//  7. Supply rate independence: idle B+ mean at 48 kHz and 192 kHz agree (0.5 V).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>

#include "dsp/circuits/poweramps/BritLeadPowerSupply.h"
#include "dsp/circuits/poweramps/PowerampEL34.h"

using dsp::circuits::poweramps::BritLeadPowerSupply;
using dsp::circuits::poweramps::PowerampEL34;

namespace {
int failures = 0;

void report(const std::string& name, bool ok, const std::string& detail) {
    std::printf("[%s] %s: %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (!ok) ++failures;
}

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0, double d = 0.0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c, d);
    return buf;
}

void testTransformerRating() {
    const BritLeadPowerSupply::Parameters p{};
    const double noLoad120 = 370.3; // Hammond 290HX, GRY-BLU with 120 V on ORG-RED
    const double fullLoad = noLoad120 - 0.420 * p.sourceOhm;
    report("Mains TX: 290HX no-load voltage and referred DCR give the 356 V / 420 mA rating",
           std::abs(fullLoad - 356.0) < 1.0 && std::abs(p.secondaryOpenRms - 367.84) < 0.01,
           fmt("full load %.1f V (rating 356 V), R_source %.2f Ohm, open-circuit at 240 V %.2f V rms",
               fullLoad, p.sourceOhm, p.secondaryOpenRms));
}

void testOpenCircuit() {
    BritLeadPowerSupply s;
    s.prepare(48000.0);
    const BritLeadPowerSupply::Loads none{};
    s.settle(none, 20.0);
    double vmax = 0.0;
    for (int i = 0; i < 960; ++i) vmax = std::max(vmax, s.process(none).raw);
    const double peak = std::sqrt(2.0) * s.getParameters().secondaryOpenRms;
    report("Bridge open circuit charges C23 to the secondary peak minus two diode drops",
           vmax < peak && vmax > peak - 2.0, fmt("C23 %.2f V, peak %.2f V, drop %.2f V", vmax, peak, peak - vmax));
}

void testDcChain() {
    const auto& dc = PowerampEL34::idleOperatingPoint();
    BritLeadPowerSupply s = dc.supply;
    const double plate = 2.0 * dc.branch.iAnodeBranch, screen = 2.0 * dc.branch.iScreenBranch;
    const double iPi = 2.985e-3; // PI pair at 400 V; the chain is checked against the currents loaded
    const BritLeadPowerSupply::Loads L{plate, screen, iPi + PowerampEL34::kPreampXCurrent, PowerampEL34::kPreampV1Current};
    s.settle(L, 8.0);
    double r = 0, sc = 0, x = 0, v1 = 0, il = 0;
    constexpr int n = 960;
    for (int i = 0; i < n; ++i) {
        const auto q = s.process(L);
        r += q.raw / n; sc += q.screen / n; x += q.x / n; v1 += q.v1 / n; il += q.chokeCurrent / n;
    }
    const auto& p = s.getParameters();
    const double eChoke = (r - sc) - p.chokeOhm * il;
    const double eR29 = (sc - x) - p.r29 * (L.x + L.v1);
    const double eR8 = (x - v1) - p.r8 * L.v1;
    const double eKcl = il - (screen + L.x + L.v1);
    report("DC chain at idle: choke 115 R, R29 10k, R8 10k drops and choke current (KCL)",
           std::abs(eChoke) < 0.1 && std::abs(eR29) < 0.1 && std::abs(eR8) < 0.1 && std::abs(eKcl) < 1e-5,
           fmt("raw %.1f, screen %.1f, X %.1f V; residuals %.3f V", r, sc, x, std::max({std::abs(eChoke), std::abs(eR29), std::abs(eR8)})));
}

double idleMean(double fs) {
    PowerampEL34 a;
    a.prepare(fs);
    const int n = static_cast<int>(fs);
    double m = 0.0;
    for (int i = 0; i < n; ++i) { (void)a.processSample(0.0f); m += a.getSupplyVoltage(); }
    return m / n;
}

void testIdleBplus() {
    const double v = idleMean(192000.0);
    const auto& dc = PowerampEL34::idleOperatingPoint();
    report("Idle anode B+ within stock-2203 reports (450..500 V)", v > 450.0 && v < 500.0,
           fmt("%.1f V (screen node %.1f V, node X %.1f V, bias %.2f V)", v, dc.screenAverage, dc.xAverage, dc.vBias));
    const double v48 = idleMean(48000.0);
    report("Supply rate independence: idle B+ mean at 48 kHz vs 192 kHz", std::abs(v48 - v) < 0.5,
           fmt("48 kHz %.2f V, 192 kHz %.2f V", v48, v));
}

void testFullDriveAndRecovery() {
    constexpr double fs = 192000.0;
    PowerampEL34 a;
    a.prepare(fs);
    const double idle = PowerampEL34::idleOperatingPoint().rawAverage;
    const int n = static_cast<int>(fs);
    double p = 0.0, bplus = 0.0;
    for (int i = 0; i < n; ++i) {
        const float y = a.processSample(16.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * i / fs)));
        if (i >= n / 2) { p += static_cast<double>(y) * y; bplus += a.getSupplyVoltage(); }
    }
    p = p / (n / 2) / 8.0;
    bplus /= (n / 2);
    report("Full drive 440 Hz vs Marshall spec 115 W RMS at clipping (+-10 %)", p > 103.5 && p < 126.5,
           fmt("%.1f W, B+ %.1f V (idle %.1f V)", p, bplus, idle));
    report("B+ sags under full drive (> 20 V)", idle - bplus > 20.0, fmt("sag %.1f V", idle - bplus));
    double rec = 0.0;
    for (int i = 0; i < 2 * n; ++i) {
        (void)a.processSample(0.0f);
        if (i >= 2 * n - 3840) rec += a.getSupplyVoltage() / 3840.0;
    }
    report("B+ recovers to the idle mean after 2 s silence (0.5 V)", std::abs(rec - idle) < 0.5,
           fmt("%.2f V vs idle %.2f V", rec, idle));
}
} // namespace

int main() {
    std::printf("=== JCM800 2203 HT supply from the drawing (issue #43) ===\n");
    testTransformerRating();
    testOpenCircuit();
    testDcChain();
    testIdleBplus();
    testFullDriveAndRecovery();
    std::printf(failures == 0 ? "ALL PASSED (0 failures)\n" : "FAILED (%d failures)\n", failures);
    return failures == 0 ? 0 : 1;
}
