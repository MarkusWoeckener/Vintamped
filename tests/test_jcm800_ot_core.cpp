// JCM800 output transformer core saturation (issue #29).
//
// The former OutputTransformer limited the primary voltage at every frequency
// (420 V, scaled with B+) and capped the 2203 100 W stage at ~54 W. The new
// OutputTransformerFluxCore saturates on flux (integral of Vaa), calibrated
// from the datasheets of the drop-in replacements:
//   2203: Hammond 1750U, 1700 Ohm CT, 100 W 50 Hz - 12 kHz, Lp 8.85 H
//         (1 kHz, 1 V OC), distortion < 1 % @ 70 Hz.
//   2204: Hammond 1750N, 3200 Ohm CT, 50 W 70 Hz - 15 kHz, Lp 18.3 H,
//         distortion < 1 % @ 70 Hz.
// References computed here, independently of the processing path:
//  1. Core alone, current-source drive at rated power: THD at 70 Hz equals the
//     calibration target (1 %, tolerance 0.9..1.0 %), at 48 k and 192 k.
//  2. 2203 core at 50 Hz and 100 W: fundamental loss < 1 dB (full-power band
//     of the 1750U starts at 50 Hz, 0/-1 dB).
//  3. No core distortion in band: THD at 440 Hz and rated power < 0.01 %.
//  4. Small-signal low-frequency corner of the magnetising branch at
//     Zaa / (2 pi Lp) (-3 dB within +-5 %).
//  5. A transformer passes no DC: constant differential current decays to 0.
//  6. 2203 stage at full drive (440 Hz) reaches its 100 W rating (was ~50 W).
//  7. Extreme low-frequency drive stays finite at 48 kHz (2203 and 2204).
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/poweramps/OutputTransformerFluxCore.h"
#include "dsp/circuits/poweramps/PowerampEL34.h"
#include "dsp/circuits/poweramps/PowerampEL34_2204.h"

using dsp::circuits::poweramps::OutputTransformerFluxCore;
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

double harmonic(const std::vector<double>& x, double f, double fs, int n) {
    std::complex<double> s = 0.0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        s += x[i] * std::polar(1.0, -2.0 * std::numbers::pi * n * f * static_cast<double>(i) / fs);
    }
    return std::abs(s) * 2.0 / static_cast<double>(x.size());
}

struct CoreResult { double v1, vLinear, thd; };

// Drive the core with a sinusoidal differential current whose linear response
// across Zaa || j w Lp has the rated-power amplitude sqrt(2 P Zaa); analyse an
// integer number of periods after 2 s settling. Output referred to the primary.
CoreResult driveCore(float zaa, double lp, double knee, double power, double f, double fs) {
    OutputTransformerFluxCore t(zaa, 8.0f, lp, knee);
    t.prepare(fs);
    const double w = 2.0 * std::numbers::pi * f;
    const std::complex<double> zPar = 1.0 / (1.0 / static_cast<double>(zaa) + 1.0 / std::complex<double>(0.0, w * lp));
    const double vLin = std::sqrt(2.0 * power * zaa);
    const double iD = vLin / std::abs(zPar);
    const int settle = static_cast<int>(2.0 * fs);
    const int len = static_cast<int>(std::round(std::floor(f) * fs / f)); // floor(f) periods, ~1 s
    std::vector<double> y;
    y.reserve(static_cast<std::size_t>(len));
    for (int i = 0; i < settle + len; ++i) {
        const double id = iD * std::sin(w * i / fs);
        // ip1 - ip2 = 2 iD
        const float v = t.processSample(static_cast<float>(id), static_cast<float>(-id));
        if (i >= settle) y.push_back(static_cast<double>(v) * t.getTurnsRatio());
    }
    const double h1 = harmonic(y, f, fs, 1);
    double sq = 0.0;
    for (int n = 2; n <= 11; ++n) {
        const double h = harmonic(y, f, fs, n);
        sq += h * h;
    }
    return {h1, vLin, std::sqrt(sq) / h1};
}

void testCoreCalibration() {
    struct Ot { const char* name; float zaa; double lp, power, knee; };
    const Ot ots[] = {
        {"2203 (1750U)", PowerampEL34::kPrimaryImpedance, PowerampEL34::kPrimaryInductance,
         PowerampEL34::kRatedPower, PowerampEL34::coreKneeFluxLinkage()},
        {"2204 (1750N)", PowerampEL34_2204::kPrimaryImpedance, PowerampEL34_2204::kPrimaryInductance,
         PowerampEL34_2204::kRatedPower, PowerampEL34_2204::coreKneeFluxLinkage()},
    };
    for (const auto& ot : ots) {
        for (double fs : {48000.0, 192000.0}) {
            const auto r = driveCore(ot.zaa, ot.lp, ot.knee, ot.power, 70.0, fs);
            report(std::string("Core THD at rated power, 70 Hz = 1 % datasheet limit, ") + ot.name,
                   r.thd > 0.009 && r.thd <= 0.010,
                   fmt("%.3f %% at %.0f kHz (knee %.3f Vs)", r.thd * 100.0, fs / 1000.0, ot.knee));
        }
        const auto hi = driveCore(ot.zaa, ot.lp, ot.knee, ot.power, 440.0, 192000.0);
        report(std::string("No core distortion in band (440 Hz, rated power), ") + ot.name, hi.thd < 1.0e-4,
               fmt("THD %.5f %%", hi.thd * 100.0));
    }

    const auto lo = driveCore(PowerampEL34::kPrimaryImpedance, PowerampEL34::kPrimaryInductance,
                              PowerampEL34::coreKneeFluxLinkage(), 100.0, 50.0, 192000.0);
    const double lossDb = 20.0 * std::log10(lo.v1 / lo.vLinear);
    report("2203 core at 100 W, 50 Hz within the 1750U full-power band (loss < 1 dB)", lossDb > -1.0,
           fmt("%.2f dB, THD %.1f %%", lossDb, lo.thd * 100.0));
}

void testSmallSignalCorner() {
    const float zaa = PowerampEL34::kPrimaryImpedance;
    const double lp = PowerampEL34::kPrimaryInductance;
    const double fc = zaa / (2.0 * std::numbers::pi * lp);
    // Constant small-signal current (5 mA, far below the knee) at fc and 1 kHz.
    OutputTransformerFluxCore t(zaa, 8.0f, lp, PowerampEL34::coreKneeFluxLinkage());
    const double fs = 192000.0;
    auto amp = [&](double f) {
        t.prepare(fs);
        std::vector<double> y;
        const int settle = static_cast<int>(fs);
        const int len = static_cast<int>(std::round(std::floor(f) * fs / f));
        for (int i = 0; i < settle + len; ++i) {
            const double id = 0.005 * std::sin(2.0 * std::numbers::pi * f * i / fs);
            const float v = t.processSample(static_cast<float>(id), static_cast<float>(-id));
            if (i >= settle) y.push_back(v);
        }
        return harmonic(y, f, fs, 1);
    };
    const double ratio = 20.0 * std::log10(amp(fc) / amp(1000.0));
    report("Magnetising-branch corner: constant-current response at Zaa/(2 pi Lp) = -3 dB (+-0.2 dB)",
           std::abs(ratio + 3.0103) < 0.2, fmt("%.2f dB at %.1f Hz", ratio, fc));
}

void testNoDc() {
    OutputTransformerFluxCore t(PowerampEL34::kPrimaryImpedance, 8.0f, PowerampEL34::kPrimaryInductance,
                                PowerampEL34::coreKneeFluxLinkage());
    t.prepare(48000.0);
    float first = 0.0f, last = 0.0f;
    for (int i = 0; i < 48000; ++i) {
        const float v = t.processSample(0.010f, -0.010f); // 10 mA differential DC
        if (i == 10) first = v;
        last = v;
    }
    const double tau = PowerampEL34::kPrimaryInductance / PowerampEL34::kPrimaryImpedance;
    report("Transformer blocks DC (constant current decays with tau = Lp / Zaa)",
           std::abs(last) < 1.0e-3 * std::abs(first) && std::isfinite(last),
           fmt("after 1 s: %.2e V (start %.3f V, tau %.2f ms)", last, first, tau * 1e3));
}

template <class Amp>
double fullDrivePower(Amp& a, double f, float level, double fs) {
    a.prepare(fs);
    const int n = static_cast<int>(fs);
    double s = 0.0;
    for (int i = 0; i < n; ++i) {
        const float y = a.processSample(level * static_cast<float>(std::sin(2.0 * std::numbers::pi * f * i / fs)));
        if (i >= n / 2) s += static_cast<double>(y) * y;
    }
    return s / (n / 2) / 8.0;
}

void testStagePower() {
    PowerampEL34 a;
    const double p = fullDrivePower(a, 440.0, 16.0f, 192000.0);
    report("2203 full drive (440 Hz) reaches the 100 W rating (was ~50 W with the 420 V limiter)", p >= 100.0,
           fmt("%.1f W", p));

    bool finite = true;
    PowerampEL34 x;
    PowerampEL34_2204 y;
    x.prepare(48000.0);
    y.prepare(48000.0);
    for (int i = 0; i < 96000; ++i) {
        const float in = 200.0f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 41.2 * i / 48000.0));
        finite = finite && std::isfinite(x.processSample(in)) && std::isfinite(y.processSample(in));
    }
    report("Extreme 41 Hz drive at 48 kHz stays finite (2203 and 2204)", finite,
           fmt("flux 2203 %.3f / knee %.3f Vs", x.getTransformer().getFluxLinkage(),
               x.getTransformer().getKneeFluxLinkage()));
}
} // namespace

int main() {
    std::printf("=== JCM800 output transformer core saturation (issue #29) ===\n");
    testCoreCalibration();
    testSmallSignalCorner();
    testNoDc();
    testStagePower();
    std::printf("%s (%d failure%s)\n", failures == 0 ? "ALL PASSED" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
