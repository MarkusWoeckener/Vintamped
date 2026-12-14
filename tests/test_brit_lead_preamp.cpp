// Brit Lead '81 preamp input jacks (issue #94).
//
// Source: Marshall "JCM800 Lead Series 50W & 100W Preamp", drawing 1 24-4-81, and
// "2203/2204 STD Preamp" iss. 4 19-5-88. The Low jack J2 feeds the R5 470k || C4 470p
// node directly; its switch contact disconnects C3 (first-stage output). High J1 goes
// through R3 68k and the first stage. Component table: docs/brit-lead-preamp.md.
#include <cmath>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/preamps/BritLeadPreamp.h"
#include "dsp/circuits/RigManager.h"

using dsp::circuits::preamps::BritLeadPreamp;

namespace {
constexpr double kRate = 192000.0;
int failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what.c_str());
    if (!ok) ++failures;
}

BritLeadPreamp makePreamp(bool low) {
    BritLeadPreamp p;
    p.prepare(kRate);
    p.setPreampGain(0.5f);
    p.setMasterVolume(0.7f);
    p.setLowInput(low);
    return p;
}

std::vector<float> sine(double freq, double amp, int n) {
    std::vector<float> x(n);
    for (int i = 0; i < n; ++i) x[i] = float(amp * std::sin(2.0 * std::numbers::pi * freq * i / kRate));
    return x;
}

double rmsTail(const std::vector<float>& y, int tail) {
    double s = 0.0;
    for (int i = int(y.size()) - tail; i < int(y.size()); ++i) s += double(y[i]) * y[i];
    return std::sqrt(s / tail);
}
} // namespace

int main(int argc, char** argv) {
    const bool mutateLowThroughFirstStage = argc > 1 && std::string(argv[1]) == "--mutate-low-through-first-stage";
    if (mutateLowThroughFirstStage) std::printf(">>> MUTATION: Low jack routed through the first stage\n");

    // 1. High is the default jack.
    {
        BritLeadPreamp p;
        check(!p.isLowInput(), "Default input jack is High");
    }

    // 2. Low = High without the first stage, sample by sample: feeding the Low jack with
    //    the output of an identical first stage reproduces the High path exactly.
    {
        BritLeadPreamp high = makePreamp(false);
        BritLeadPreamp low = makePreamp(!mutateLowThroughFirstStage);
        // Same first stage as in the preamp (R4 100k, R1 2k7 || C1 0.68u, R3 68k, C3 22n,
        // load R5 + VR1); the DC plate voltage confirms the parameters match.
        dsp::wdf::TriodeStage firstStage{100000.0f, 2700.0f, 0.68e-6f, 68000.0f, BritLeadPreamp::kV1Node2204, 22.0e-9f, 1470000.0f};
        firstStage.prepare(kRate);
        check(firstStage.getDCPlateVoltage() == high.getFirstStage().getDCPlateVoltage(), "Reference first stage matches the preamp's");
        const auto x = sine(440.0, 0.3, int(kRate * 0.2));
        double maxDiff = 0.0, maxOut = 0.0;
        for (float v : x) {
            const float yHigh = high.processSample(v);
            const float yLow = low.processSample(firstStage.processSample(v));
            maxDiff = std::max(maxDiff, double(std::abs(yHigh - yLow)));
            maxOut = std::max(maxOut, double(std::abs(yHigh)));
        }
        std::printf("    max |High - Low(first stage)| = %.3g V (peak %.3g V)\n", maxDiff, maxOut);
        check(maxOut > 0.1 && maxDiff == 0.0, "Low jack enters at the R5/C4 node, first stage bypassed");
    }

    // 3. Level: Low is quieter by the first-stage gain (12AX7, 100k, 2k7 || 0.68u: ~35 dB).
    {
        BritLeadPreamp high = makePreamp(false);
        BritLeadPreamp low = makePreamp(!mutateLowThroughFirstStage);
        const auto x = sine(1000.0, 0.002, int(kRate * 0.3));
        std::vector<float> yh(x.size()), yl(x.size());
        for (size_t i = 0; i < x.size(); ++i) { yh[i] = high.processSample(x[i]); yl[i] = low.processSample(x[i]); }
        const double db = 20.0 * std::log10(rmsTail(yh, int(kRate * 0.05)) / rmsTail(yl, int(kRate * 0.05)));
        std::printf("    High/Low at 1 kHz, 2 mV: %.2f dB\n", db);
        check(db > 30.0 && db < 40.0, "Low jack is one stage gain quieter than High (30..40 dB)");
    }

    // 4. Switching back to High resets the first stage to its operating point and
    //    converges to a fresh High preamp; no NaN/Inf around the switches.
    {
        BritLeadPreamp ref = makePreamp(false);
        BritLeadPreamp sw = makePreamp(false);
        const auto x = sine(220.0, 0.5, int(kRate * 1.0));
        bool finite = true;
        double tailDiff = 0.0, tailPeak = 0.0;
        for (size_t i = 0; i < x.size(); ++i) {
            if (i == size_t(kRate * 0.1)) sw.setLowInput(true);
            if (i == size_t(kRate * 0.2)) sw.setLowInput(false);
            const float a = ref.processSample(x[i]);
            const float b = sw.processSample(x[i]);
            finite = finite && std::isfinite(b);
            if (i + size_t(kRate * 0.05) >= x.size()) {
                tailDiff = std::max(tailDiff, double(std::abs(a - b)));
                tailPeak = std::max(tailPeak, double(std::abs(a)));
            }
        }
        std::printf("    after Low->High: tail diff %.3g V of peak %.3g V\n", tailDiff, tailPeak);
        check(finite, "Jack switching stays finite");
        check(tailDiff < 1.0e-3 * tailPeak, "High after a Low excursion converges to a fresh High preamp");
    }

    // 5. DC operating points against the voltage table of the 1981 drawing (master volume
    //    columns, "all voltages are average only"): within 4 %.
    {
        struct Row { const char* what; float v2204, v2203; };
        const Row table[] = {{"first stage cathode (3)", 1.6f, 1.75f}, {"first stage plate (4)", 192.0f, 210.0f},
                             {"cold clipper cathode (1)", 2.4f, 2.6f}, {"cold clipper plate (2)", 230.0f, 250.0f},
                             {"V2a plate (8)", 150.0f, 165.0f}, {"V2b cathode (9)", 152.0f, 167.0f}};
        for (int m = 0; m < 2; ++m) {
            BritLeadPreamp p;
            p.prepare(kRate);
            if (m == 1) p.setSupplyVoltages(BritLeadPreamp::kV1Node2203, BritLeadPreamp::kV2Node2203);
            const float vb = p.getV1SupplyVoltage();
            const float ia = p.getFirstStage().getDCAnodeCurrent(), ic = p.getV1bColdClipper().getDCAnodeCurrent();
            const float model[] = {ia * 2700.0f, vb - 100000.0f * ia, ic * 10000.0f, vb - 100000.0f * ic,
                                   p.getV2aPlateVoltage(), p.getV2bCathodeVoltage()};
            for (int i = 0; i < 6; ++i) {
                const float ref = m ? table[i].v2203 : table[i].v2204;
                char line[160];
                std::snprintf(line, sizeof line, "%s %s: model %.2f V, table %.2f V", m ? "2203" : "2204", table[i].what, model[i], ref);
                check(std::abs(model[i] / ref - 1.0f) < 0.04f, line);
            }
        }
    }

    // 6. The guitar/pedal sees the jack network of the selected input.
    {
        auto rig = std::make_unique<dsp::circuits::RigManager>();
        rig->prepare(48000.0, 512);
        rig->setRigPreset(dsp::circuits::RigPreset::BritLeadHighGain);
        auto spec = rig->getPreampInputSpec();
        check(spec.rLeak == 1.0e6f && spec.rStopper == 68000.0f, "High jack: R2 1M at the jack, R3 68k grid stopper");
        rig->setBritLeadLowInput(true);
        spec = rig->getPreampInputSpec();
        check(rig->getBritLeadLowInput() && spec.rLeak == 1.47e6f && spec.rStopper == 0.0f,
              "Low jack: R5 470k + VR1 1M, no grid stopper");
        rig->setBritLeadLowInput(false);
        // High -> Low while a signal is present: the resistive Low coupling must not keep
        // the old filter history (no ringing at z = -1 after the input goes silent).
        std::vector<float> buf(512);
        for (int i = 0; i < 512; ++i) buf[i] = 0.2f * float(std::sin(2.0 * std::numbers::pi * 220.0 * i / 48000.0));
        rig->processBlock(buf.data(), 512);
        rig->setBritLeadLowInput(true);
        float history = 0.0f;
        for (int b = 0; b < 4; ++b) {
            std::fill(buf.begin(), buf.end(), 0.0f);
            rig->processBlock(buf.data(), 512);
            history = std::max(history, std::abs(rig->getInputCouplingHistory()));
        }
        check(history == 0.0f, "Silent input after High -> Low leaves no coupling history at the grid");
        rig->setBritLeadLowInput(false);
        check(!rig->getBritLeadLowInput() && rig->getPreampInputSpec().rStopper == 68000.0f, "Back to High");
    }

    std::printf("%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
