// Marshall JCM800 2204 (50 W, 2x EL34) output stage verification (issue #24).
//
// References are computed here from component values and the shared EL34 tube
// law, independently of the processing path:
//  1. Idle operating point: 40 mA per tube [ampbooks], B+ 460 V / 455 V screen
//     rail, grid bias at the tube pins equal to the configured -38.71 V.
//  2. NFB network as built into the 2204 against the analytic transfer
//     H(s) = k_tap * G22 (1 + s Rp C17) / (G0 + s C17 (1 + G0 Rp)).
//  3. Closed loop against the classic A / (1 + A H) with the measured open-loop
//     gain A. The model also returns the PI tail current into node F, which the
//     plain divider H omits, so the model must show at least the analytic
//     feedback and at most 1 dB more.
//  4. Open-loop gain ratio 2203 / 2204 against n * gm * sqrt(8 * Zaa) per stage.
//  5. Full-drive output power within the 50 W rating band (45..60 W; ampbooks
//     estimates ~57 W) and B+ sag of the 50 W supply (60 V at full power,
//     tau = R_source * 100 uF).
//  6. Rig wiring: JCM800 preset uses the 2204, the 2203 stays selectable.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <string>

#include "dsp/circuits/RigManager.h"
#include "dsp/circuits/poweramps/PowerampEL34.h"
#include "dsp/circuits/poweramps/PowerampEL34_2204.h"

using dsp::circuits::poweramps::NFBNetworkBritLead;
using dsp::circuits::poweramps::PowerampEL34;
using dsp::circuits::poweramps::PowerampEL34_2204;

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

constexpr double kFs = 192000.0;

std::complex<double> analyticH(double f, double presence) {
    const double G22 = 1.0 / NFBNetworkBritLead::kR22_eff;
    const double G0 = G22 + 1.0 / NFBNetworkBritLead::kR23;
    const double Rp = (1.0 - presence) * NFBNetworkBritLead::kRpot;
    const double C = NFBNetworkBritLead::kC17;
    const std::complex<double> s(0.0, 2.0 * std::numbers::pi * f);
    return NFBNetworkBritLead::kTapScale * G22 * (1.0 + s * Rp * C) / (G0 + s * C * (1.0 + G0 * Rp));
}

// Complex gain of a stage at frequency f (second half of a 1 s run).
template <class Amp>
std::complex<double> measureGain(Amp& amp, double f, float level) {
    const int n = static_cast<int>(kFs);
    std::complex<double> acc = 0.0;
    for (int i = 0; i < n; ++i) {
        const double ph = 2.0 * std::numbers::pi * f * i / kFs;
        const float y = amp.processSample(level * static_cast<float>(std::sin(ph)));
        if (i >= n / 2) acc += std::complex<double>(y * std::sin(ph), y * std::cos(ph));
    }
    return acc * 2.0 / static_cast<double>(n / 2) / static_cast<double>(level);
}

std::complex<double> gain2204(double f, float presence, float feedbackFactor) {
    PowerampEL34_2204 a;
    a.prepare(kFs);
    a.setPresence(presence);
    a.setFeedbackFactor(feedbackFactor);
    return measureGain(a, f, 0.05f);
}

void testIdle() {
    PowerampEL34_2204 a;
    a.prepare(kFs);
    for (int i = 0; i < static_cast<int>(kFs); ++i) (void)a.processSample(0.0f);
    const auto& b1 = a.getLastBranch1();
    const auto& b2 = a.getLastBranch2();
    report("Idle anode current per tube (target 40 mA)",
           std::abs(b1.iAnodeSingle - 0.040f) < 0.0005f && std::abs(b2.iAnodeSingle - 0.040f) < 0.0005f,
           fmt("tube1 %.3f mA, tube2 %.3f mA", b1.iAnodeSingle * 1e3, b2.iAnodeSingle * 1e3));
    report("Idle screen current per tube below 10 mA",
           b1.iScreenSingle > 0.0f && b1.iScreenSingle < 0.010f,
           fmt("%.3f mA", b1.iScreenSingle * 1e3));
    report("Idle B+ = 460 V (no sag at idle)", std::abs(a.getSupplyVoltage() - 460.0f) < 0.5f,
           fmt("%.2f V", a.getSupplyVoltage()));
    report("Idle screen node below 455 V rail by Ig2 * 1k",
           std::abs((455.0f - b1.vSk) - 1000.0f * b1.iScreenSingle) < 0.05f,
           fmt("vSk %.2f V, drop %.3f V", b1.vSk, 455.0f - b1.vSk));
    const float vg = a.getPhaseInverter().getGridPosVoltage();
    report("Grid bias at tube pins = -38.71 V", std::abs(vg - PowerampEL34_2204::kVBias) < 0.05f,
           fmt("%.3f V", vg));
    // Counter-check: the 2203 bias (-38 V) on the same tube gives a different current.
    const auto hot = PowerampEL34::solveBranchLoaded(0.0f, 460.0f, 455.0f, 428.0f, 449.0f,
                                                     PowerampEL34_2204::kRLTube, -38.0f, 1);
    report("Counter-check: -38 V bias would idle hotter", hot.iAnodeSingle > 0.042f,
           fmt("%.3f mA at -38 V", hot.iAnodeSingle * 1e3));
}

void testNfbNetwork() {
    PowerampEL34_2204 a;
    a.prepare(kFs);
    double worstDb = 0.0, worstDeg = 0.0;
    for (float presence : {0.0f, 0.5f, 1.0f}) {
        a.setPresence(presence);
        for (double f : {100.0, 1000.0, 5000.0}) {
            auto& nfb = a.getNFB();
            nfb.reset();
            const int n = static_cast<int>(kFs);
            std::complex<double> acc = 0.0;
            for (int i = 0; i < n; ++i) {
                const double ph = 2.0 * std::numbers::pi * f * i / kFs;
                const float y = nfb.processSample(static_cast<float>(std::sin(ph)), 0.0f, 0.0f);
                if (i >= n / 2) acc += std::complex<double>(y * std::sin(ph), y * std::cos(ph));
            }
            const auto H = acc * 2.0 / static_cast<double>(n / 2);
            // Bilinear transform: compare with the analog response at the prewarped frequency.
            const double fw = kFs / std::numbers::pi * std::tan(std::numbers::pi * f / kFs);
            const auto ref = analyticH(fw, presence);
            worstDb = std::max(worstDb, std::abs(20.0 * std::log10(std::abs(H) / std::abs(ref))));
            worstDeg = std::max(worstDeg, std::abs(std::arg(H / ref)) * 180.0 / std::numbers::pi);
        }
    }
    report("NFB/presence network (100k, 4.7k, 0.1u, 22k, 4 Ohm tap) vs analytic H(s)",
           worstDb < 0.05 && worstDeg < 0.5, fmt("worst %.4f dB, %.3f deg", worstDb, worstDeg));
}

void testClosedLoop() {
    for (float presence : {0.0f, 1.0f}) {
        for (double f : {100.0, 1000.0, 5000.0}) {
            const auto A = gain2204(f, presence, 0.0f);
            const auto G = gain2204(f, presence, -1.0f);
            const auto Gpred = A / (1.0 + A * analyticH(f, presence));
            const double fbModel = 20.0 * std::log10(std::abs(A / G));
            const double fbRef = 20.0 * std::log10(std::abs(A / Gpred));
            const bool ok = (fbModel - fbRef) > -0.3 && (fbModel - fbRef) < 1.0;
            report(fmt("Closed loop vs A/(1+AH), presence %.0f, %.0f Hz", presence, f), ok,
                   fmt("feedback %.2f dB, analytic %.2f dB, |A| %.2f", fbModel, fbRef, std::abs(A)));
        }
    }
}

void testOpenLoopRatio() {
    PowerampEL34 a2203;
    a2203.prepare(kFs);
    a2203.setPresence(0.0f);
    a2203.setFeedbackFactor(0.0f);
    const double A2203 = std::abs(measureGain(a2203, 1000.0, 0.05f));
    const double A2204 = std::abs(gain2204(1000.0, 0.0f, 0.0f));

    // gm = dIa/dVg1 at each idle point; dE/dVg1 = mu * dE/dVg2.
    auto gmAt = [](float vAk, float vSk, float vBias) {
        float ia, ig2, dIaDVak, dIaDVsk, dIg2DVak, dIg2DVsk;
        PowerampEL34::evaluateTubeLaw(vAk, vSk, vBias, ia, ig2, &dIaDVak, &dIaDVsk, &dIg2DVak, &dIg2DVsk);
        return static_cast<double>(dIaDVsk) * PowerampEL34::kMuG1G2;
    };
    // 2203 idle point on its own HT supply (#43); bias pot set for the idle current
    const auto& idle2203 = PowerampEL34::idleOperatingPoint().branch;
    const auto idle2204 = PowerampEL34_2204::solveIdle(460.0f, 455.0f);
    const double gm2203 = gmAt(idle2203.vAk, idle2203.vSk, PowerampEL34::idleOperatingPoint().vBias);
    const double gm2204 = gmAt(idle2204.vAk, idle2204.vSk, PowerampEL34_2204::kVBias);
    const double ref = (2.0 * gm2203 * std::sqrt(1750.0)) / (1.0 * gm2204 * std::sqrt(3200.0));
    const double model = A2203 / A2204;
    report("Open-loop gain 2203/2204 vs n*gm*sqrt(8*Zaa)", std::abs(model / ref - 1.0) < 0.03,
           fmt("model %.4f, analytic %.4f (gm %.2f / %.2f mA/V)", model, ref, gm2203 * 1e3, gm2204 * 1e3));
}

void testPowerAndSag() {
    PowerampEL34_2204 a;
    a.prepare(kFs);
    const int n = static_cast<int>(kFs);
    double sumP = 0.0, sumB = 0.0;
    for (int i = 0; i < n; ++i) {
        const float y = a.processSample(16.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * i / kFs)));
        if (i >= n / 2) {
            sumP += static_cast<double>(y) * y;
            sumB += a.getSupplyVoltage();
        }
    }
    const double pOut = sumP / (n / 2) / 8.0;
    const double sag = 460.0 - sumB / (n / 2);
    report("Full-drive output power into 8 Ohm in 50 W rating band (45..60 W)", pOut > 45.0 && pOut < 60.0,
           fmt("%.1f W", pOut));
    report("Mean B+ sag at full drive ~60 V (50..70 V)", sag > 50.0 && sag < 70.0, fmt("%.1f V", sag));

    // Sag time constant: step from idle to full drive, 63 % of the settled sag
    // should be reached after about tau = R_source * C (tolerance +-30 %).
    PowerampEL34_2204 s;
    s.prepare(kFs);
    std::vector<float> bplus(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        (void)s.processSample(16.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * i / kFs)));
        bplus[static_cast<size_t>(i)] = s.getSupplyVoltage();
    }
    double settled = 0.0;
    for (int i = n / 2; i < n; ++i) settled += 460.0 - bplus[static_cast<size_t>(i)];
    settled /= (n / 2);
    int idx = 0;
    while (idx < n && (460.0 - bplus[static_cast<size_t>(idx)]) < 0.632 * settled) ++idx;
    const double tMeas = idx / kFs;
    const double tau = PowerampEL34_2204::kSagTau;
    report("Sag time constant ~ R_source * 100 uF", std::abs(tMeas / tau - 1.0) < 0.3,
           fmt("63%% at %.1f ms, tau %.1f ms", tMeas * 1e3, tau * 1e3));

    // Robustness: extreme drive stays finite.
    PowerampEL34_2204 r;
    r.prepare(48000.0);
    bool finite = true;
    for (int i = 0; i < 48000; ++i) {
        const float y = r.processSample(200.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 82.4 * i / 48000.0)));
        finite = finite && std::isfinite(y);
    }
    report("Extreme drive at 48 kHz stays finite", finite, "");
}

void testRigWiring() {
    using namespace dsp::circuits;
    RigManager rig;
    rig.prepare(48000.0, 128);
    rig.setRigPreset(RigPreset::BritLeadHighGain);
    report("JCM800 preset uses the 2204 output stage", rig.getPowerampType() == PowerampType::EL34_50W, "");
    rig.setCustomRig(PedalType::None, PreampType::BritLead, PowerampType::EL34_100W);
    report("2203 output stage still selectable", rig.getPowerampType() == PowerampType::EL34_100W, "");
}
} // namespace

int main() {
    std::printf("=== JCM800 2204 output stage (issue #24) ===\n");
    testIdle();
    testNfbNetwork();
    testClosedLoop();
    testOpenLoopRatio();
    testPowerAndSag();
    testRigWiring();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
