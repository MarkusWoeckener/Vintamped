// Simulated cabinets (dsp::convolver::SimCabinet): every factory cabinet plays its simulated IR
// through the rig's convolvers, at every mic position and host rate, with its level gain, and the
// amp sees the speaker load of the same simulation.
#include "dsp/circuits/RigManager.h"
#include "dsp/convolver/SimCabinet.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <iostream>
#include <numbers>
#include <vector>

using dsp::circuits::CabType;
using dsp::convolver::SimCabinet;
namespace simcab = dsp::convolver::simcab;

namespace {
int failures = 0;
void report(bool ok, const char* what, double a, double b = 0) {
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << what << " (" << a << ", " << b << ")\n";
    if (!ok) ++failures;
}
double magnitudeDb(const std::vector<float>& h, double f, double rate) {
    std::complex<double> s = 0;
    for (std::size_t n = 0; n < h.size(); ++n) s += double(h[n]) * std::polar(1.0, -2 * std::numbers::pi * f * double(n) / rate);
    return 20 * std::log10(std::abs(s));
}
std::vector<float> rigImpulse(dsp::circuits::RigManager& rig, double rate, double& lr) {
    std::vector<float> h(std::size_t(rate * 0.06));
    lr = 0;
    for (std::size_t n = 0; n < h.size(); ++n) {
        const float x = n == 0 ? 1.f : 0.f;
        h[n] = rig.getCabConvolverL().processSample(x);
        lr = std::max(lr, double(std::abs(h[n] - rig.getCabConvolverR().processSample(x))));
    }
    return h;
}
} // namespace

int main() {
    std::cout << "=== Simulated cabinets ===\n";
    std::vector<double> freqs;
    for (double f = 80; f <= 8000; f *= std::pow(2., 1. / 24)) freqs.push_back(f);
    for (std::size_t c = 0; c < simcab::kEntries.size(); ++c) {
        const auto cab = static_cast<CabType>(c);
        report(SimCabinet::available(cab), "table entry valid", double(c));
        for (int mic = 0; mic < SimCabinet::kMics; ++mic) {
            std::vector<std::vector<double>> curves;
            for (double rate : {44100., 48000., 96000., 384000.}) {
                auto rig = std::make_unique<dsp::circuits::RigManager>();
                rig->prepare(rate, 128);
                rig->setCabMic(mic);
                rig->setCabType(cab);
                double lr = 0;
                const auto h = rigImpulse(*rig, rate, lr);
                bool finite = true;
                double total = 0, tail = 0;
                for (std::size_t n = 0; n < h.size(); ++n) {
                    finite = finite && std::isfinite(h[n]);
                    total += double(h[n]) * h[n];
                    if (n > std::size_t(rate * 0.041)) tail += double(h[n]) * h[n];
                }
                report(finite && total > 0 && lr == 0 && tail < 1e-10 * total, "rig plays the simulated IR (finite, L = R, ends at 40 ms)", double(c * 10 + std::size_t(mic)), rate);
                // Rig IR = 48 kHz table scaled by the level gain (checked at 48 kHz, where no resampling applies).
                if (rate == 48000.) {
                    const auto& src = simcab::kEntries[c].ir[std::size_t(mic)];
                    const double g = std::pow(10., (SimCabinet::kLevelDb[c][mic] - SimCabinet::kHeadroomDb) / 20);
                    double err = 0;
                    for (std::size_t n = 0; n < src.size(); ++n) err = std::max(err, std::abs(double(h[n]) - g * src[n]));
                    report(err < 1e-5, "48 kHz IR = table x level gain", err);
                }
                std::vector<double> curve;
                for (double f : freqs) curve.push_back(magnitudeDb(h, f, rate));
                curves.push_back(curve);
            }
            double spread = 0;
            for (std::size_t i = 0; i < freqs.size(); ++i) {
                const auto [lo, hi] = std::minmax({curves[0][i], curves[1][i], curves[2][i], curves[3][i]});
                spread = std::max(spread, hi - lo);
            }
            report(spread <= 0.5, "cross-rate spread 44.1-384 kHz, 80 Hz-8 kHz <= 0.5 dB", spread);
        }
        // The speaker load is the same simulation's T/S equivalent.
        auto rig = std::make_unique<dsp::circuits::RigManager>();
        rig->prepare(48000, 128);
        rig->setCabType(cab);
        const auto& l = SimCabinet::load(cab);
        const auto& p = rig->getSpeaker().getParameters();
        report(p.Re0 == l.Re && p.Le0 == l.Le && p.Bl0 == l.Bl && p.Mms == l.Mms && p.Rms == l.Rms && p.Kms0 == l.Kms,
               "speaker load from the simulation", p.Re0, l.Re);
        // The complete Bassman's own four-driver load: one driver of the simulated Tweed 4x10.
        const auto& t = SimCabinet::load(CabType::Tweed4x10);
        const auto& b = rig->getTweedAmplifier().getSpeaker().getParameters();
        report(b.Re0 == t.Re * 4.f && b.Le0 == t.Le * 4.f && b.Bl0 == t.Bl && b.Mms == t.Mms / 4.f && b.Kms0 == t.Kms / 4.f,
               "Bassman driver = simulated 4x10 per driver", b.Re0, t.Re * 4.f);
    }
    // Switching the mic position reloads the IR.
    {
        auto rig = std::make_unique<dsp::circuits::RigManager>();
        rig->prepare(48000, 128);
        rig->setCabType(CabType::Blackface1x12);
        double lr = 0;
        const auto close = rigImpulse(*rig, 48000, lr);
        rig->setCabMic(2);
        const auto room = rigImpulse(*rig, 48000, lr);
        double diff = 0;
        for (std::size_t n = 0; n < close.size(); ++n) diff = std::max(diff, double(std::abs(close[n] - room[n])));
        report(rig->getCabMic() == 2 && diff > 1e-3, "mic switch reloads the IR", diff);
    }
    std::cout << (failures ? "FAILED: " : "ALL PASSED") << failures << '\n';
    return failures ? 1 : 0;
}
