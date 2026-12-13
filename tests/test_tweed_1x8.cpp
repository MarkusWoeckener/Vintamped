// Tweed '58 1x8 after the 5F1 schematic (issue #108).
//
// References (docs/tweed-1x8-reference.md):
//  1. 5Y3GT law against the data sheet's typical capacitor-input operation
//     (350 VAC per plate, 20 uF, 50 ohm per plate): 390 V at 62.5 mA and
//     360 V at 125 mA (within 3 %).
//  2. Single-ended core: kneeFromRatingWithDC meets its rating (1 % THD at
//     5 W, 70 Hz, 50 mA DC) and reduces to the symmetric closed form
//     kneeFromRating without DC.
//  3. Idle operating point against the voltage chart of the schematic:
//     B+1 360 V (fitted winding resistance, 1 %), B+2 325 V and B+3 250 V
//     (predictions, 10 %), V1 plates ~170 V (10 %), 6V6 cathode 19-20 V (10 %).
//     The 6V6 idle dissipation stays inside its 14 W design maximum (RCA 6V6GT).
//  4. The DC flux of the quiescent plate current sits below the core knee.
//  5. A single-ended stage distorts even-order first: at 1 W the 2nd harmonic
//     of the speaker voltage exceeds the 3rd.
//  6. Newton convergence at full VOLUME with a hot input (pedal level) and at
//     every sample of a level sweep; output finite.
//  7. Rig integration: the amp menu entry selects the complete 1x8 path, the
//     P8R cabinet and VOLUME as the only control; the output is finite and grows
//     with VOLUME.
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/RigManager.h"
#include "dsp/circuits/Tweed1x8Amplifier.h"
#include "dsp/circuits/poweramps/OutputTransformerFluxCore.h"
#include "dsp/circuits/poweramps/Tweed1x8PowerSupply.h"

using dsp::circuits::Tweed1x8Amplifier;
using dsp::circuits::poweramps::OutputTransformerFluxCore;
using dsp::circuits::poweramps::Tweed1x8PowerSupply;

namespace {
int failures = 0;

void report(const std::string& name, bool ok, const std::string& detail) {
    std::printf("[%s] %s: %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (!ok) ++failures;
}

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

// Full-wave 5Y3 into one capacitor with a constant-current load (data sheet circuit).
double rectifierOutput(double vac, double cap, double rPlate, double load) {
    constexpr double fs = 192000.0;
    double v = vac;
    double sum = 0.0;
    int cnt = 0;
    const int n = static_cast<int>(fs * 2.0);
    for (int i = 0; i < n; ++i) {
        const double ac = vac * std::sqrt(2.0) * std::sin(2.0 * std::numbers::pi * 60.0 * i / fs);
        double x = v;
        for (int k = 0; k < 40; ++k) {
            const auto a = Tweed1x8PowerSupply::anode(ac - x, rPlate);
            const auto b = Tweed1x8PowerSupply::anode(-ac - x, rPlate);
            const double f = cap * fs * (x - v) - a.current - b.current + load;
            const double step = f / (cap * fs + a.conductance + b.conductance);
            x -= step;
            if (std::abs(step) < 1e-10) break;
        }
        v = x;
        if (i > n / 2) { sum += v; ++cnt; }
    }
    return sum / cnt;
}

double harmonic(const std::vector<double>& x, double f, double fs) {
    std::complex<double> acc{};
    for (std::size_t i = 0; i < x.size(); ++i)
        acc += x[i] * std::polar(1.0, -2.0 * std::numbers::pi * f * static_cast<double>(i) / fs);
    return 2.0 * std::abs(acc) / static_cast<double>(x.size());
}
} // namespace

int main() {
    // 1. 5Y3GT data sheet operation.
    {
        const double half = rectifierOutput(350.0, 20e-6, 50.0, 0.0625);
        const double full = rectifierOutput(350.0, 20e-6, 50.0, 0.125);
        report("5Y3 data sheet 62.5 mA", std::abs(half / 390.0 - 1.0) < 0.03, fmt("%.1f V (sheet 390 V)", half));
        report("5Y3 data sheet 125 mA", std::abs(full / 360.0 - 1.0) < 0.03, fmt("%.1f V (sheet 360 V)", full));
    }

    // 2. Single-ended core rating.
    {
        const double knee = Tweed1x8Amplifier::coreKneeFluxLinkage();
        const double thd = OutputTransformerFluxCore::coreDistortionWithDC(5.0, 70.0, 8000.0, 20.42, knee, 0.050);
        report("core THD at rating (5 W, 70 Hz, 50 mA DC)", std::abs(thd - 0.01) < 1e-4, fmt("%.4f %%", 100.0 * thd));
        const double k0 = OutputTransformerFluxCore::kneeFromRatingWithDC(5.0, 70.0, 8000.0, 20.42, 0.01, 0.0);
        const double kc = OutputTransformerFluxCore::kneeFromRating(5.0, 70.0, 8000.0, 20.42, 0.01);
        report("no DC: numeric knee = closed form", std::abs(k0 / kc - 1.0) < 1e-3, fmt("%.5f vs %.5f V*s", k0, kc));
        report("DC lowers the usable flux (knee above the push-pull value)", knee > kc, fmt("%.4f vs %.4f V*s", knee, kc));
    }

    auto amp = std::make_unique<Tweed1x8Amplifier>();
    amp->prepare(192000.0);

    // 3./4. Idle point.
    {
        const auto r = amp->getIdleRails();
        report("B+1 idle (chart 360 V, fitted)", std::abs(r.plate / 360.0 - 1.0) < 0.01, fmt("%.1f V", r.plate));
        report("B+2 idle (chart 325 V)", std::abs(r.screen / 325.0 - 1.0) < 0.10, fmt("%.1f V", r.screen));
        report("B+3 idle (chart 250 V)", std::abs(r.preamp / 250.0 - 1.0) < 0.10, fmt("%.1f V", r.preamp));
        report("V1a plate (~170 V)", std::abs(amp->getV1aPlate() / 170.0 - 1.0) < 0.10, fmt("%.1f V", amp->getV1aPlate()));
        report("V1b plate (~170 V)", std::abs(amp->getV1bPlate() / 170.0 - 1.0) < 0.10, fmt("%.1f V", amp->getV1bPlate()));
        report("6V6 cathode (19-20 V)", std::abs(amp->getPowerCathode() / 19.5 - 1.0) < 0.10, fmt("%.2f V", amp->getPowerCathode()));
        const double pd = amp->getQuiescentPlateCurrent() * (amp->getPowerPlate() - amp->getPowerCathode());
        report("6V6 idle dissipation < 14 W", pd < 14.0 && pd > 8.0, fmt("%.2f W at %.1f mA", pd, 1e3 * amp->getQuiescentPlateCurrent()));
        report("DC flux below the knee", amp->getFluxLinkage() < 0.6 * amp->getKneeFluxLinkage(),
               fmt("%.3f of knee %.3f V*s", amp->getFluxLinkage(), amp->getKneeFluxLinkage()));
    }

    // 5. Even harmonics first: speaker voltage at ~1 W.
    {
        constexpr double fs = 192000.0, f0 = 400.0;
        amp->setVolume(0.6f);
        amp->reset();
        // find the drive for ~1 W into the 4-ohm load: sqrt(4) = 2 V rms
        double drive = 0.01;
        std::vector<double> y;
        for (int pass = 0; pass < 6; ++pass) {
            amp->reset();
            y.clear();
            const int n = static_cast<int>(fs * 0.3);
            for (int i = 0; i < n; ++i) {
                const float v = amp->processSample(static_cast<float>(drive * std::sin(2.0 * std::numbers::pi * f0 * i / fs)), 0.0f);
                if (i >= n - static_cast<int>(fs * 0.1)) y.push_back(v);
            }
            const double rms = harmonic(y, f0, fs) / std::sqrt(2.0);
            drive *= 2.0 / std::max(rms, 1e-6);
        }
        const double h1 = harmonic(y, f0, fs), h2 = harmonic(y, 2 * f0, fs), h3 = harmonic(y, 3 * f0, fs);
        report("1 W: 2nd harmonic above 3rd (single-ended)", h2 > h3,
               fmt("H2 %.1f dB, H3 %.1f dB rel. H1", 20 * std::log10(h2 / h1), 20 * std::log10(h3 / h1)));
    }

    // 6. Convergence at full volume, hot input and level sweep.
    {
        amp->setVolume(1.0f);
        amp->reset();
        bool finite = true;
        for (int i = 0; i < 96000; ++i) {
            const double level = 3.0 * i / 96000.0;
            const float v = amp->processSample(static_cast<float>(level * std::sin(2.0 * std::numbers::pi * 110.0 * i / 192000.0)), 0.0f);
            finite = finite && std::isfinite(v) && std::abs(v) < 100.0f;
        }
        report("full VOLUME, input up to 3 V peak: converged every sample", amp->getFailures() == 0 && finite,
               fmt("%.0f failures", static_cast<double>(amp->getFailures())));
    }

    // 7. Rig integration.
    {
        using namespace dsp::circuits;
        auto rig = std::make_unique<RigManager>();
        rig->prepare(48000.0, 128);
        rig->setRigPreset(RigPreset::Tweed58_1x8);
        report("menu entry selects the complete 1x8 path", rig->isCompleteTweed1x8() &&
               rig->getPowerampType() == PowerampType::SingleEnded6V6 && rig->getCabType() == CabType::Tweed1x8, "");
        auto rms = [&](float volume) {
            rig->setGain(volume);
            rig->reset();
            std::vector<float> buf(128);
            double s = 0.0;
            int cnt = 0;
            bool ok = true;
            for (int b = 0; b < 375; ++b) {
                for (int i = 0; i < 128; ++i)
                    buf[i] = static_cast<float>(0.1 * std::sin(2.0 * std::numbers::pi * 220.0 * (b * 128 + i) / 48000.0));
                rig->processBlock(buf.data(), buf.size());
                for (float v : buf) { ok = ok && std::isfinite(v); if (b > 200) { s += v * v; ++cnt; } }
            }
            return ok ? std::sqrt(s / cnt) : -1.0;
        };
        const double low = rms(0.2f), mid = rms(0.5f), high = rms(0.9f);
        report("rig output finite and rising with VOLUME", low > 0.0 && mid > low && high > mid,
               fmt("rms %.4f / %.4f / %.4f", low, mid, high));
        report("1x8 path converged in the rig", rig->getTweed1x8Amplifier().getFailures() == 0, "");
        // INPUT 2 = 68k/68k divider: about 6 dB less drive than INPUT 1 at small signal.
        auto smallRms = [&](int input) {
            rig->setInputChannel(input);
            rig->setGain(0.1f);
            rig->reset();
            std::vector<float> buf(128);
            double s = 0.0, im = 0.0;
            int cnt = 0;
            for (int b = 0; b < 375; ++b) {
                for (int i = 0; i < 128; ++i)
                    buf[i] = static_cast<float>(0.02 * std::sin(2.0 * std::numbers::pi * 400.0 * (b * 128 + i) / 48000.0));
                rig->processBlock(buf.data(), buf.size());
                // 400 Hz component only (the hum floor dominates the plain RMS at small drive).
                if (b > 200) for (int i = 0; i < 128; ++i) {
                    const double ph = 2.0 * std::numbers::pi * 400.0 * (b * 128 + i) / 48000.0;
                    s += buf[i] * std::cos(ph); im += buf[i] * std::sin(ph); ++cnt;
                }
            }
            return std::hypot(s, im) / cnt;
        };
        const double in1 = smallRms(0), in2 = smallRms(3);
        const double dropDb = 20.0 * std::log10(in1 / in2);
        report("INPUT 2 is the 68k/68k divider (5-7 dB below INPUT 1)", dropDb > 5.0 && dropDb < 7.0,
               fmt("%.2f dB", dropDb));
        rig->setInputChannel(0);
    }

    std::printf("\n%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
