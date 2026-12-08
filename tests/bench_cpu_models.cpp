// Per-model CPU regression benchmark for CI (offline, no audio device).
//
// Runs every factory rig through the real plugin processor at 48 kHz / 128
// samples, mono in / stereo out, 4x oversampling (the configuration of the
// Focusrite ASIO realtime gate), and writes per-model block timings as JSON.
//
// This is NOT a realtime qualification: CI runners have no ASIO driver, share
// CPUs with other jobs and run at unknown clocks. The output is meant for
// relative comparison against a stored baseline. Each model's mean block time
// is also divided by a fixed scalar calibration workload measured in the same
// process, to reduce the effect of runner speed.
//
// Usage: bench_cpu_models <out.json> [seconds_per_run] [runs]

#include "dsp/circuits/RigEnums.h"
#include "plugin/PluginProcessor.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;

struct Model {
    dsp::circuits::RigPreset preset;
    const char* id;
    const char* name;
    int powerampOverride = -1;  // poweramp_type choice index applied after the preset
};

constexpr std::array<Model, 6> kModels = {{
    {dsp::circuits::RigPreset::Blackface65, "blackface_ab763", "Blackface Deluxe AB763"},
    {dsp::circuits::RigPreset::Tweed59, "tweed_bassman_5f6a", "Tweed Bassman 5F6-A"},
    {dsp::circuits::RigPreset::Bluesbreaker62, "bluesbreaker_1962", "Bluesbreaker 1962"},
    {dsp::circuits::RigPreset::AC30Chime, "ac30_top_boost", "AC30 Top Boost"},
    // JCM800 preset uses the 2204 (#24); the 2203 output stage is still benched.
    {dsp::circuits::RigPreset::JCM800HighGain, "jcm800_2203", "JCM800 2203",
     static_cast<int>(dsp::circuits::PowerampType::EL34_100W)},
    {dsp::circuits::RigPreset::JCM800HighGain, "jcm800_2204", "JCM800 2204"},
}};

constexpr double kSampleRate = 48000.0;
constexpr int kBlock = 128;
constexpr double kDeadlineUs = 1e6 * kBlock / kSampleRate;  // 2666.67 us

// Deterministic guitar-like test signal: plucked open-chord notes with decaying
// harmonics, cycling through normal level, hard attack and silence so that
// solver paths for small signal, overdrive and recovery are all exercised.
std::vector<float> makeInput(int numSamples) {
    std::vector<float> x(static_cast<size_t>(numSamples), 0.0f);
    const double notes[] = {82.41, 110.0, 146.83, 196.0, 246.94, 329.63};
    const int period = static_cast<int>(4.0 * kSampleRate);
    for (int n = 0; n < numSamples; ++n) {
        const int phase = n % period;
        const double t = phase / kSampleRate;
        double level = 0.0;
        if (t < 2.0) level = 0.2;        // normal playing level
        else if (t < 3.0) level = 1.0;   // hard strum
        else level = 0.0;                // silence / recovery
        if (level == 0.0) continue;
        const double tn = std::fmod(t, 1.0);  // re-pluck every second
        double s = 0.0;
        for (int k = 0; k < 6; ++k) {
            const double start = 0.012 * k;  // strum spread
            if (tn < start) continue;
            const double tt = tn - start;
            const double env = std::exp(-3.0 * tt);
            for (int h = 1; h <= 4; ++h)
                s += env / h * std::sin(2.0 * 3.14159265358979323846 * notes[k] * h * tt);
        }
        x[static_cast<size_t>(n)] = static_cast<float>(level * s / 6.0);
    }
    return x;
}

// Fixed scalar double-precision workload used to normalise for runner speed.
double calibrationMs() {
    double best = 1e300;
    for (int rep = 0; rep < 5; ++rep) {
        const auto t0 = Clock::now();
        volatile double sink = 0.0;
        double a = 0.5, b = 1.0;
        for (int i = 0; i < 4'000'000; ++i) {
            a = a * 1.0000001 + std::sqrt(b) * 1e-9;
            b = std::exp(-a * 1e-3) + 0.5;
        }
        sink = a + b;
        (void)sink;
        const auto t1 = Clock::now();
        best = std::min(best, std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    return best;
}

void setParam(WDFGuitarRigAudioProcessor& p, const char* id, float value) {
    if (auto* param = p.getAPVTS().getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(value));
}

struct RunStats {
    double meanUs = 0, p99Us = 0, maxUs = 0;
    bool finite = true;
};

RunStats runOnce(const Model& m, const std::vector<float>& input) {
    auto proc = std::make_unique<WDFGuitarRigAudioProcessor>();
    proc->setPlayConfigDetails(1, 2, kSampleRate, kBlock);
    proc->prepareToPlay(kSampleRate, kBlock);
    setParam(*proc, "rig_preset", static_cast<float>(static_cast<int>(m.preset)));
    setParam(*proc, "oversampling_enabled", 1.0f);

    juce::AudioBuffer<float> buffer(2, kBlock);
    juce::MidiBuffer midi;
    const int numBlocks = static_cast<int>(input.size()) / kBlock;

    auto feed = [&](int b) {
        buffer.copyFrom(0, 0, input.data() + static_cast<size_t>(b) * kBlock, kBlock);
        buffer.clear(1, 0, kBlock);
    };

    // Warm-up: settle preset change, parameter smoothing and supply start-up.
    for (int b = 0; b < 400; ++b) {
        feed(b % numBlocks);
        proc->processBlock(buffer, midi);
        if (b == 0 && m.powerampOverride >= 0) {
            // The preset's defaults are applied in the first block; switch to a
            // Custom rig with the same settings and the requested output stage.
            setParam(*proc, "rig_preset", static_cast<float>(static_cast<int>(dsp::circuits::RigPreset::Custom)));
            setParam(*proc, "poweramp_type", static_cast<float>(m.powerampOverride));
        }
    }

    std::vector<double> us;
    us.reserve(static_cast<size_t>(numBlocks));
    RunStats s;
    for (int b = 0; b < numBlocks; ++b) {
        feed(b);
        const auto t0 = Clock::now();
        proc->processBlock(buffer, midi);
        const auto t1 = Clock::now();
        us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < kBlock; ++i)
                if (!std::isfinite(buffer.getSample(ch, i))) s.finite = false;
    }
    proc->releaseResources();

    s.meanUs = std::accumulate(us.begin(), us.end(), 0.0) / static_cast<double>(us.size());
    std::sort(us.begin(), us.end());
    s.p99Us = us[static_cast<size_t>(0.99 * static_cast<double>(us.size() - 1))];
    s.maxUs = us.back();
    return s;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "usage: bench_cpu_models <out.json> [seconds_per_run] [runs]\n";
        return 2;
    }
    const std::string outPath = argv[1];
    const double seconds = argc > 2 ? std::stod(argv[2]) : 8.0;
    const int runs = argc > 3 ? std::stoi(argv[3]) : 3;

    const juce::ScopedJuceInitialiser_GUI juceInit;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    const auto input = makeInput(static_cast<int>(seconds * kSampleRate) / kBlock * kBlock);
    const double calib = calibrationMs();
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "calibration_ms " << calib << "\n";

    std::ofstream out(outPath);
    out << std::setprecision(6) << "{\n  \"config\": {\"sample_rate\": 48000, \"block\": 128, "
        << "\"oversampling\": 4, \"seconds_per_run\": " << seconds << ", \"runs\": " << runs
        << ", \"deadline_us\": " << kDeadlineUs << "},\n"
        << "  \"calibration_ms\": " << calib << ",\n  \"models\": {\n";

    bool allFinite = true;
    for (size_t i = 0; i < kModels.size(); ++i) {
        const auto& m = kModels[i];
        RunStats best;
        best.meanUs = 1e300;
        bool finite = true;
        // Keep the fastest run: noise from other tenants only ever adds time.
        for (int r = 0; r < runs; ++r) {
            const auto s = runOnce(m, input);
            finite = finite && s.finite;
            if (s.meanUs < best.meanUs) best = s;
        }
        allFinite = allFinite && finite;
        const double normalized = best.meanUs / calib;
        std::cout << std::left << std::setw(26) << m.name << std::right
                  << " mean " << std::setw(8) << best.meanUs << " us"
                  << "  p99 " << std::setw(8) << best.p99Us << " us"
                  << "  max " << std::setw(9) << best.maxUs << " us"
                  << "  load " << std::setw(6) << 100.0 * best.meanUs / kDeadlineUs << " %"
                  << "  normalized " << normalized << (finite ? "" : "  NON-FINITE OUTPUT") << "\n";
        out << "    \"" << m.id << "\": {\"name\": \"" << m.name << "\", \"mean_us\": " << best.meanUs
            << ", \"p99_us\": " << best.p99Us << ", \"max_us\": " << best.maxUs
            << ", \"normalized_mean\": " << normalized << ", \"finite\": " << (finite ? "true" : "false")
            << "}" << (i + 1 < kModels.size() ? "," : "") << "\n";
    }
    out << "  }\n}\n";
    return allFinite ? 0 : 1;
}
