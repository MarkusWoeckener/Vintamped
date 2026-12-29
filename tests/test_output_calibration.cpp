// Issues #56/#57: line output follows the radiated level, not the speaker voltage.
//  1. The 1 kHz sensitivity each cabinet uses equals the manufacturer CSV of its driver
//     (read independently from docs/reference-data at run time).
//  2. Gain = 10^((S1k + 10 log10 N - 100) / 20) * sqrt(8 / Zload) for every factory cab
//     and amp load (Bassman 2 ohm, others 8 ohm); user IRs count as one 100 dB driver.
//  3. End to end in RigManager: per amp, the 1 kHz fundamental at the output relative to
//     the cab-bypass output (speaker voltage * 0.0015) equals that gain * 5 times the
//     simulated cabinet IR's 1 kHz magnitude (SimCabinet, default mic) within 1 dB
//     (the bypass path has no voice-coil back-EMF, which moves the AC30 by ~0.5 dB).
//  4. Relative loudness of the original amps at full power follows the published
//     ratings: Bassman (45 W, 4x P10Q) louder than Deluxe Reverb (22 W, 1x C12N).
#include "dsp/circuits/RigManager.h"
#include "dsp/convolver/SimCabinet.h"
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

using namespace dsp::circuits;

namespace {
int failures = 0;
// 1 kHz magnitude of the cabinet's simulated IR at 48 kHz, default mic position.
double cabIr1k(CabType cab) {
    std::vector<float> h(dsp::convolver::SimCabinet::capacity);
    const auto n = dsp::convolver::SimCabinet::generate(cab, 0, 48000.0, h.data());
    std::complex<double> s = 0;
    for (std::size_t k = 0; k < n; ++k) s += double(h[k]) * std::polar(1.0, -2 * std::numbers::pi * 1000.0 * double(k) / 48000.0);
    return std::abs(s);
}
void report(bool ok, const std::string& name, const std::string& detail) {
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name << " - " << detail << "\n";
    if (!ok) ++failures;
}

double csvAt1k(const std::string& rel) {
    std::ifstream in(std::string(WDF_REFERENCE_DIR) + "/" + rel);
    std::vector<std::pair<double, double>> p;
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line)) {
        std::istringstream s(line);
        double f = 0, db = 0;
        char c = 0;
        if (s >> f >> c >> db) p.emplace_back(f, db);
    }
    for (size_t k = 1; k < p.size(); ++k)
        if (p[k].first >= 1000.0) {
            const auto& a = p[k - 1];
            const auto& b = p[k];
            return a.second + std::log(1000.0 / a.first) / std::log(b.first / a.first) * (b.second - a.second);
        }
    return -1.0;
}

double fundamental(const std::vector<float>& x, size_t start, double f, double fs) {
    std::complex<double> s = 0;
    const size_t n = x.size() - start;
    for (size_t i = start; i < x.size(); ++i) s += double(x[i]) * std::polar(1.0, -2 * std::numbers::pi * f * double(i) / fs);
    return 2.0 * std::abs(s) / double(n);
}

double runAmp(RigPreset p, bool useEl34_100, bool bypass, float amp) {
    auto rig = std::make_unique<RigManager>();
    constexpr double fs = 48000;
    rig->prepare(fs, 128);
    rig->setRigPreset(p);
    if (useEl34_100) rig->setPowerampType(PowerampType::EL34_100W);
    rig->setReverbMixInstant(0.f);
    rig->setCabBypass(bypass);
    // 1 kHz = integer cycles over 48 samples
    std::vector<float> y(48000);
    std::vector<float> b(128);
    for (size_t n = 0; n < y.size(); n += 128) {
        for (size_t i = 0; i < 128; ++i) b[i] = amp * float(std::sin(2 * std::numbers::pi * 1000.0 * double(n + i) / fs));
        rig->processBlock(b.data(), 128);
        std::copy(b.begin(), b.end(), y.begin() + std::ptrdiff_t(n));
    }
    return fundamental(y, 24000, 1000.0, fs);
}
} // namespace

int main() {
    std::cout << "=== Output calibration (#56/#57) ===\n";
    struct C { CabType cab; const char* name; const char* csv; int n; };
    const C cabs[] = {
        {CabType::Blackface1x12, "Deluxe 1x C12N", "deluxe-cabinet/jensen-c12n-8ohm-response.csv", 1},
        {CabType::Tweed4x10, "Tweed 4x P10Q", "bassman-cabinet/jensen-p10q-8ohm-response.csv", 4},
        {CabType::Brit25W4x12, "Greenback 4x G12M", "greenback-cabinet/celestion-g12m-greenback-8ohm-response.csv", 4},
        {CabType::BlueAlnico2x12, "AC30 2x Blue", "celestion-blue-response.csv", 2},
        {CabType::Brit60W4x12, "4x V30", "v30-cabinet/celestion-v30-8ohm-response.csv", 4},
        {CabType::OpenBackAlnico2x12, "Bluesbreaker 2x Blue", "celestion-blue-response.csv", 2},
        {CabType::Tweed1x8, "Tweed 1x P8R", "tweed-1x8-cabinet/jensen-p8r-4ohm-response.csv", 1},
        {CabType::BlueAlnico1x12, "Class-A 15 1x Blue", "celestion-blue-response.csv", 1},
        {CabType::Tweed1x12, "Tweed 1x P12R", "tweed-1x12-cabinet/jensen-p12r-8ohm-response.csv", 1},
    };
    for (const auto& c : cabs) {
        const auto a = RigManager::cabAcoustics(c.cab);
        const double csv = csvAt1k(c.csv);
        std::ostringstream m;
        m << c.name << ": used " << a.sensitivityDb << " dB x" << a.drivers << ", CSV " << csv << " dB";
        report(std::abs(a.sensitivityDb - csv) < 0.05 && a.drivers == c.n, "1 kHz sensitivity from manufacturer curve", m.str());
        const double expect = std::pow(10.0, (a.sensitivityDb + 10 * std::log10(double(c.n)) - 100.0) / 20.0);
        const double got = RigManager::cabAcousticGain(c.cab);
        std::ostringstream g;
        g << c.name << ": gain " << got << " expected " << expect;
        report(std::abs(20 * std::log10(got / expect)) < 0.01, "cabinet gain formula", g.str());
    }

    struct A { const char* name; RigPreset p; bool el34_100; double zLoad; CabType cab; };
    const A amps[] = {
        {"AB763", RigPreset::Blackface65, false, 8, CabType::Blackface1x12},
        {"Bassman 5F6-A", RigPreset::Tweed59, false, 2, CabType::Tweed4x10},
        {"BritKT66", RigPreset::BritKT66_62, false, 8, CabType::OpenBackAlnico2x12},
        {"ClassA30", RigPreset::ClassA30Chime, false, 8, CabType::BlueAlnico2x12},
        {"JCM800 2204", RigPreset::BritLeadHighGain, false, 8, CabType::Brit60W4x12},
        {"JCM800 2203", RigPreset::BritLeadHighGain, true, 8, CabType::Brit60W4x12},
        {"Tweed 1x8 5F1", RigPreset::Tweed58_1x8, false, 4, CabType::Tweed1x8},
        {"ClassA15", RigPreset::ClassA15EF86, false, 15, CabType::BlueAlnico1x12},
        {"Brit EL34 1959", RigPreset::BritEL34_69, false, 8, CabType::Brit25W4x12},
        {"Tweed 1x12 5E3", RigPreset::Tweed57_1x12, false, 8, CabType::Tweed1x12},
        {"Blackface 1x10 AA1164", RigPreset::Blackface65_1x10, false, 8, CabType::Blackface1x10},
        {"Blackface 2x12 AB763", RigPreset::Blackface65_2x12, false, 4, CabType::Blackface2x12},
        {"Solid State 1x10", RigPreset::SolidState85_1x10, false, 8, CabType::SolidState1x10},
        {"Brit KT66 '65 Head", RigPreset::BritKT66_65, false, 8, CabType::Brit25W4x12},
        {"Brit Graphic 120 '72", RigPreset::BritGraphic120_72, false, 8, CabType::BritG12H4x12},
    };
    // Function-level: the load follows the active power stage, also in a modular rig
    // (6L6 stage behind a non-Bassman preamp still drives its 2-ohm secondary).
    {
        auto rig = std::make_unique<RigManager>();
        rig->prepare(48000, 128);
        rig->setCustomRig(PedalType::None, PreampType::BritLead, PowerampType::_6L6_45W);
        rig->setCabType(CabType::Tweed4x10);
        const double g = rig->acousticOutputGain();
        const double expect = RigManager::cabAcousticGain(CabType::Tweed4x10) * 2.0;
        std::ostringstream m;
        m << "JCM800 preamp + 6L6 stage: load " << rig->ampLoadOhms() << " ohm, gain " << g << " expected " << expect;
        report(rig->ampLoadOhms() == 2.0f && std::abs(g / expect - 1.0) < 1e-5, "modular 6L6 rig uses the 2-ohm load", m.str());
    }
    for (const auto& a : amps) {
        const double withCab = runAmp(a.p, a.el34_100, false, 0.01f);
        const double bypass = runAmp(a.p, a.el34_100, true, 0.01f);
        // cab path: V * 0.05 * 0.15 * G; bypass: V * 0.0015 -> ratio 5 G
        const double expect = 5.0 * RigManager::cabAcousticGain(a.cab) * std::sqrt(8.0 / a.zLoad) * cabIr1k(a.cab);
        const double errDb = 20 * std::log10(withCab / bypass / expect);
        std::ostringstream m;
        m << a.name << ": output/bypass " << withCab / bypass << ", expected " << expect << " (" << errDb << " dB)";
        report(std::abs(errDb) < 1.0, "end-to-end output gain", m.str());
    }

    // Full power (input 1.0, volume 10): Bassman (45 W, 4x P10Q 97.2 dB) radiates more
    // than the Deluxe Reverb (22 W, 1x C12N 101.3 dB): 119.7 vs 114.8 dB by the ratings.
    auto fullPower = [](RigPreset p) {
        auto rig = std::make_unique<RigManager>();
        rig->prepare(48000, 128);
        rig->setRigPreset(p);
        rig->setGain(1.f);
        rig->setNormalVolume(1.f);
        rig->setReverbMixInstant(0.f);
        std::vector<float> y(48000), b(128);
        for (size_t n = 0; n < y.size(); n += 128) {
            for (size_t i = 0; i < 128; ++i) b[i] = 0.3f * float(std::sin(2 * std::numbers::pi * 440.0 * double(n + i) / 48000.0));
            rig->processBlock(b.data(), 128);
            std::copy(b.begin(), b.end(), y.begin() + std::ptrdiff_t(n));
        }
        return fundamental(y, 24000, 440.0, 48000.0);
    };
    const double tweed = fullPower(RigPreset::Tweed59);
    const double blackface = fullPower(RigPreset::Blackface65);
    std::ostringstream m;
    m << "Bassman - AB763 at full power = " << 20 * std::log10(tweed / blackface) << " dB (ratings: +4.9 dB)";
    report(tweed > blackface, "Bassman louder than Deluxe Reverb at full power", m.str());

    // Level match (#108): with the per-amp trim every amp's chord level at its factory
    // settings lies within 1 dB of the Brit Lead '81; without it the calibrated loudness
    // differences stay.
    auto chordDb = [](RigPreset p, bool match) {
        auto rig = std::make_unique<RigManager>();
        rig->prepare(48000, 128);
        rig->setRigPreset(p);
        rig->setGain(dsp::circuits::getPresetConfig(p).gain);
        // The Solid State's GAIN sits on the second volume knob, which the plugin's per-amp
        // memory starts at the preset gain (ModelMemory factory value).
        if (p == RigPreset::SolidState85_1x10) rig->setNormalVolume(dsp::circuits::getPresetConfig(p).gain);
        rig->setOutputLevelDb(0.f);
        rig->setLevelMatch(match);
        const double f[] = {82.41, 123.47, 164.81, 246.94}; // E2 B2 E3 B3
        std::vector<float> b(128);
        double s = 0;
        int n = 0;
        for (int k = 0; k < 375; ++k) {
            for (int i = 0; i < 128; ++i) {
                double x = 0;
                for (double ff : f) x += 0.1 * std::sin(2 * std::numbers::pi * ff * double(k * 128 + i) / 48000.0);
                b[size_t(i)] = float(x);
            }
            rig->processBlock(b.data(), 128);
            if (k > 200) for (float v : b) { s += double(v) * v; ++n; }
        }
        return 10 * std::log10(s / n);
    };
    const double reference = chordDb(RigPreset::BritLeadHighGain, true);
    for (auto p : {RigPreset::Blackface65, RigPreset::Tweed59, RigPreset::BritKT66_62, RigPreset::ClassA30Chime,
                   RigPreset::BritLeadHighGain, RigPreset::Tweed58_1x8, RigPreset::ClassA15EF86,
                   RigPreset::BritEL34_69, RigPreset::Tweed57_1x12, RigPreset::Blackface65_1x10,
                   RigPreset::Blackface65_2x12, RigPreset::SolidState85_1x10, RigPreset::BritKT66_65,
                   RigPreset::BritGraphic120_72}) {
        const double on = chordDb(p, true), off = chordDb(p, false);
        std::ostringstream lm;
        lm << "amp " << int(p) << ": match on " << on << " dBFS (ref " << reference << "), off " << off
           << " dBFS, trim " << RigManager::levelMatchDb(p) << " dB";
        report(std::abs(on - reference) < 1.0 && std::abs(on - off - RigManager::levelMatchDb(p)) < 0.05,
               "level match: factory-setting level within 1 dB of the Brit Lead", lm.str());
    }

    std::cout << "OUTPUT CALIBRATION SUMMARY: " << failures << " FAILED\n";
    return failures == 0 ? 0 : 1;
}
