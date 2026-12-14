// Issues #20/#21: Deluxe (Jensen C12N), Greenback (G12M), Blue and V30 cabinet proxies.
// Compares the IR the rig actually loads with the manufacturer CSV, read independently
// from docs/reference-data at run time (not from the generated header).
// Gates as for the Bassman proxy: 0.5 dB 80 Hz-8 kHz, 1 dB 40 Hz-18 kHz,
// cross-rate spread <= 0.5 dB (80 Hz-8 kHz), unity at 1 kHz.
#include "dsp/circuits/RigManager.h"
#include "dsp/convolver/DriverProxyCabinet.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <fstream>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

#ifndef WDF_REFERENCE_DIR
#define WDF_REFERENCE_DIR "docs/reference-data"
#endif

using dsp::circuits::CabType;

namespace {
struct Case { CabType cab; const char* name; const char* csv; };
const Case kCases[] = {
    {CabType::Blackface1x12, "Blackface1x12 / Jensen C12N", "deluxe-cabinet/jensen-c12n-8ohm-response.csv"},
    {CabType::Brit25W4x12, "Brit25W4x12 / G12M", "greenback-cabinet/celestion-g12m-greenback-8ohm-response.csv"},
    {CabType::BlueAlnico2x12, "BlueAlnico2x12 / Celestion Blue", "celestion-blue-response.csv"},
    {CabType::Brit60W4x12, "Brit60W4x12 / V30", "v30-cabinet/celestion-v30-8ohm-response.csv"},
    {CabType::Tweed1x8, "Tweed1x8 / Jensen P8R", "tweed-1x8-cabinet/jensen-p8r-4ohm-response.csv"},
    {CabType::BlueAlnico1x12, "BlueAlnico1x12 / Celestion Blue", "celestion-blue-response.csv"},
    {CabType::Tweed1x12, "Tweed1x12 / Jensen P12R", "tweed-1x12-cabinet/jensen-p12r-8ohm-response.csv"},
    {CabType::Blackface1x10, "Blackface1x10 / Jensen C10R", "blackface-1x10-cabinet/jensen-c10r-8ohm-response.csv"},
    {CabType::Blackface2x12, "Blackface2x12 / 2x Jensen C12N", "deluxe-cabinet/jensen-c12n-8ohm-response.csv"},
};

std::vector<std::pair<double, double>> readCsv(const std::string& path) {
    std::ifstream in(path);
    std::vector<std::pair<double, double>> rows;
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::istringstream s(line);
        double f = 0, db = 0;
        char comma = 0;
        if (s >> f >> comma >> db) rows.emplace_back(f, db);
    }
    return rows;
}

double target(const std::vector<std::pair<double, double>>& p, double f) {
    for (size_t k = 1; k < p.size(); ++k)
        if (p[k].first >= f) {
            const auto& a = p[k - 1];
            const auto& b = p[k];
            return a.second + std::log(f / a.first) / std::log(b.first / a.first) * (b.second - a.second);
        }
    return p.back().second;
}

double magnitudeDb(const std::vector<float>& h, double f, double rate) {
    std::complex<double> sum = 0;
    const double w = -2 * std::numbers::pi * f / rate;
    for (size_t n = 0; n < h.size(); ++n) sum += double(h[n]) * std::polar(1.0, w * double(n));
    return 20 * std::log10(std::abs(sum));
}
} // namespace

int main() {
    int failures = 0;
    std::vector<double> freqs(1200);
    for (size_t i = 0; i < freqs.size(); ++i) freqs[i] = 40 * std::pow(18000. / 40, double(i) / (freqs.size() - 1));

    for (const auto& c : kCases) {
        const auto ref = readCsv(std::string(WDF_REFERENCE_DIR) + "/" + c.csv);
        if (ref.size() < 50) {
            std::cout << c.name << ": reference CSV missing or short (" << ref.size() << " rows)\n";
            ++failures;
            continue;
        }
        const double ref1k = target(ref, 1000);
        std::vector<std::vector<double>> curves;
        for (double rate : {44100., 48000., 96000.}) {
            dsp::circuits::RigManager rig;
            rig.prepare(rate, 128);
            rig.setCabType(c.cab);
            // Impulse through the rig's own cabinet convolvers: what the user hears.
            const size_t len = size_t(rate * 0.06);
            std::vector<float> h(len);
            double lr = 0;
            for (size_t n = 0; n < len; ++n) {
                const float x = n == 0 ? 1.f : 0.f;
                h[n] = rig.getCabConvolverL().processSample(x);
                lr = std::max(lr, double(std::abs(h[n] - rig.getCabConvolverR().processSample(x))));
            }
            double e80 = 0, e40 = 0;
            std::vector<double> curve;
            for (double f : freqs) {
                const double db = magnitudeDb(h, f, rate);
                curve.push_back(db);
                const double err = std::abs(db - (target(ref, f) - ref1k));
                e40 = std::max(e40, err);
                if (f >= 80 && f <= 8000) e80 = std::max(e80, err);
            }
            curves.push_back(curve);
            const double g1k = magnitudeDb(h, 1000, rate);
            double total = 0, tail = 0;
            for (size_t n = 0; n < len; ++n) {
                total += double(h[n]) * h[n];
                if (n > size_t(rate * 0.0427)) tail += double(h[n]) * h[n];
            }
            const bool ok = e80 <= 0.5 && e40 <= 1.0 && std::abs(g1k) < 0.001 && lr == 0 && tail < 1e-10 * total;
            std::cout << c.name << " @" << rate << " Hz: max err 80-8k " << e80 << " dB, 40-18k " << e40
                      << " dB, 1 kHz " << g1k << " dB, L-R " << lr << (ok ? "  PASS" : "  FAIL") << '\n';
            if (!ok) ++failures;
        }
        double spread = 0;
        for (size_t i = 0; i < freqs.size(); ++i) {
            if (freqs[i] < 80 || freqs[i] > 8000) continue;
            const auto [lo, hi] = std::minmax({curves[0][i], curves[1][i], curves[2][i]});
            spread = std::max(spread, hi - lo);
        }
        const bool ok = spread <= 0.5;
        std::cout << c.name << ": cross-rate spread 80-8k " << spread << " dB" << (ok ? "  PASS" : "  FAIL") << '\n';
        if (!ok) ++failures;
    }

    // Factory presets play their proxy.
    struct P { dsp::circuits::RigPreset preset; CabType cab; };
    for (auto [preset, cab] : {P{dsp::circuits::RigPreset::Blackface65, CabType::Blackface1x12},
                               P{dsp::circuits::RigPreset::ClassA30Chime, CabType::BlueAlnico2x12},
                               P{dsp::circuits::RigPreset::BritLeadHighGain, CabType::Brit60W4x12},
                               P{dsp::circuits::RigPreset::Tweed58_1x8, CabType::Tweed1x8},
                               P{dsp::circuits::RigPreset::ClassA15EF86, CabType::BlueAlnico1x12},
                               P{dsp::circuits::RigPreset::Tweed57_1x12, CabType::Tweed1x12},
                               P{dsp::circuits::RigPreset::Blackface65_1x10, CabType::Blackface1x10},
                               P{dsp::circuits::RigPreset::Blackface65_2x12, CabType::Blackface2x12}}) {
        dsp::circuits::RigManager rig;
        rig.prepare(48000, 128);
        rig.setRigPreset(preset);
        std::array<float, dsp::convolver::DriverProxyCabinet::capacity> ir{};
        const size_t n = dsp::convolver::DriverProxyCabinet::generate(cab, 48000, ir.data());
        double err = 0, peak = 0;
        for (size_t k = 0; k < n + 64; ++k) {
            const float y = rig.getCabConvolverL().processSample(k == 0 ? 1.f : 0.f);
            const float want = k < n ? ir[k] : 0.f;
            err = std::max(err, double(std::abs(y - want)));
            peak = std::max(peak, double(std::abs(want)));
        }
        const bool ok = rig.getCabType() == cab && err < 1e-4 * peak;
        std::cout << "preset " << int(preset) << " -> cab " << int(cab) << ", IR deviation " << err << (ok ? "  PASS" : "  FAIL") << '\n';
        if (!ok) ++failures;
    }
    std::cout << (failures ? "FAILED " : "ALL PASSED ") << failures << '\n';
    return failures ? 1 : 0;
}
