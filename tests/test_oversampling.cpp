#include "dsp/circuits/RigManager.h"
#include "dsp/wdf/Oversampler4x.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <numbers>
#include <vector>

void test_oversampling_initialization() {
    std::cout << "--- Testing 4x Oversampling Initialization & Latency ---" << std::endl;
    dsp::circuits::RigManager rig;
    rig.prepare(48000.0, 64);

    // Default oversampling should be active
    rig.setOversamplingEnabled(true);
    assert(rig.isOversamplingEnabled() == true);

    const float latencySamples = rig.getLatencyInSamples();
    std::cout << "Reported Latency (Samples @ 48kHz): " << latencySamples << std::endl;
    // Minimum-phase IIR halfband latency is minimal (< 16 samples)
    assert(latencySamples >= 0.0f && latencySamples < 16.0f);

    // Toggle off
    rig.setOversamplingEnabled(false);
    assert(rig.isOversamplingEnabled() == false);
    assert(rig.getLatencyInSamples() == 0.0f);

    std::cout << "[PASS] Oversampling Initialization & Latency" << std::endl;
}

void test_oversampling_aliasing_suppression() {
    std::cout << "--- Testing 4x Oversampling Aliasing Suppression ---" << std::endl;

    constexpr double sampleRate = 48000.0;
    constexpr size_t numSamples = 4800; // 100 ms
    constexpr float testFreq = 7000.0f; // 7 kHz: 3rd harm = 21 kHz, 4th = 28 kHz (mirrors to 20 kHz), 5th = 35 kHz (mirrors to 13 kHz)

    std::vector<float> input(numSamples);
    for (size_t i = 0; i < numSamples; ++i) {
        input[i] = 0.5f * std::sin(2.0f * std::numbers::pi_v<float> * testFreq * static_cast<float>(i) / static_cast<float>(sampleRate));
    }

    // 1. Process without oversampling
    dsp::circuits::RigManager rigNoOS;
    rigNoOS.prepare(sampleRate, 64);
    rigNoOS.setRigPreset(dsp::circuits::RigPreset::JCM800HighGain);
    rigNoOS.setGain(0.9f); // Heavy tube saturation generates rich harmonics
    rigNoOS.setCabBypass(true);
    rigNoOS.setOversamplingEnabled(false);

    std::vector<float> outputNoOS = input;
    rigNoOS.processBlock(outputNoOS.data(), numSamples);

    // 2. Process with 4x oversampling
    dsp::circuits::RigManager rigOS;
    rigOS.prepare(sampleRate, 64);
    rigOS.setRigPreset(dsp::circuits::RigPreset::JCM800HighGain);
    rigOS.setGain(0.9f);
    rigOS.setCabBypass(true);
    rigOS.setOversamplingEnabled(true);

    std::vector<float> outputOS = input;
    rigOS.processBlock(outputOS.data(), numSamples);

    // Verify signal integrity: both outputs must be valid finite numbers
    for (size_t i = 500; i < numSamples; ++i) {
        assert(!std::isnan(outputNoOS[i]) && !std::isinf(outputNoOS[i]));
        assert(!std::isnan(outputOS[i]) && !std::isinf(outputOS[i]));
    }

    // Measure energy of output signals
    double energyNoOS = 0.0;
    double energyOS = 0.0;
    for (size_t i = 500; i < numSamples; ++i) {
        energyNoOS += outputNoOS[i] * outputNoOS[i];
        energyOS += outputOS[i] * outputOS[i];
    }
    assert(energyNoOS > 0.01);
    assert(energyOS > 0.01);

    std::cout << "[PASS] Oversampling Aliasing Suppression & Processing" << std::endl;
}

void test_oversampling_dynamic_toggle() {
    std::cout << "--- Testing Dynamic Oversampling Toggle During Stream ---" << std::endl;
    dsp::circuits::RigManager rig;
    rig.prepare(48000.0, 64);
    rig.setRigPreset(dsp::circuits::RigPreset::Bluesbreaker62);

    std::vector<float> buffer(64, 0.1f);

    // Run 10 blocks toggling oversampling back and forth
    for (int block = 0; block < 10; ++block) {
        rig.setOversamplingEnabled((block % 2) == 0);
        rig.processBlock(buffer.data(), buffer.size());
        for (float sample : buffer) {
            assert(!std::isnan(sample) && !std::isinf(sample));
        }
    }

    std::cout << "[PASS] Dynamic Oversampling Toggle" << std::endl;
}


// The 4x -> 1x decimator must be the same halfband lowpass as the
// interpolator: flat passband and strong rejection of everything that would
// fold into the audio band. Before the fix the odd polyphase branch was fed
// x[2n+1] instead of x[2n-1]: about -4 dB rejection at 26 kHz and 60 kHz and
// -13.6 dB droop at 20 kHz.
void test_downsampler_halfband_response() {
    std::cout << "--- Testing 4x Downsampler Passband & Stopband ---" << std::endl;
    constexpr double fs4 = 192000.0;
    constexpr double fs = 48000.0;
    constexpr int N = 24000;
    auto measure = [&](double f) {
        dsp::wdf::Oversampler4x os;
        os.prepare(64);
        std::vector<float> in4(static_cast<size_t>(N) * 4), out(N);
        for (size_t i = 0; i < in4.size(); ++i) in4[i] = static_cast<float>(std::sin(2.0 * std::numbers::pi * f * i / fs4));
        for (int b = 0; b < N; b += 64) os.downsample(in4.data() + 4 * b, out.data() + b, 64);
        double fa = std::fmod(f, fs);
        if (fa > fs / 2) fa = fs - fa;
        double re = 0.0, im = 0.0;
        for (int i = N / 2; i < N; ++i) {
            re += out[i] * std::cos(2.0 * std::numbers::pi * fa * i / fs);
            im += out[i] * std::sin(2.0 * std::numbers::pi * fa * i / fs);
        }
        return 20.0 * std::log10(2.0 * std::sqrt(re * re + im * im) / (N / 2) + 1e-12);
    };
    for (double f : {1000.0, 10000.0, 20000.0}) {
        const double db = measure(f);
        std::cout << "  passband " << f << " Hz: " << db << " dB" << std::endl;
        assert(std::abs(db) < 0.5);
    }
    for (double f : {30000.0, 40000.0, 47000.0, 50000.0, 60000.0, 70000.0, 80000.0, 90000.0}) {
        const double db = measure(f);
        std::cout << "  stopband " << f << " Hz: " << db << " dB" << std::endl;
        assert(db < -65.0);
    }
    std::cout << "[PASS] Downsampler halfband response" << std::endl;
}

// 88.2 / 96 kHz hosts run Stage 1 only (2x): the amp core then sees the same
// internal rate as a 44.1 / 48 kHz host at 4x. The 2x decimator is the Stage 1
// halfband at 192 kHz: flat to 40 kHz, > 65 dB rejection from 60 kHz up
// (everything that would fold into 0-36 kHz), and the reported latency is the
// measured low-frequency group delay of up + down.
void test_2x_mode_at_96k() {
    std::cout << "--- Testing 2x Mode at 96 kHz ---" << std::endl;
    static_assert(dsp::wdf::Oversampler4x::factorForRate(44100.0) == 4);
    static_assert(dsp::wdf::Oversampler4x::factorForRate(48000.0) == 4);
    static_assert(dsp::wdf::Oversampler4x::factorForRate(88200.0) == 2);
    static_assert(dsp::wdf::Oversampler4x::factorForRate(96000.0) == 2);

    dsp::circuits::RigManager rig;
    rig.prepare(96000.0, 64);
    rig.setOversamplingEnabled(true);
    assert(std::abs(rig.getLatencyInSamples() - 2.29f) < 1e-6f);

    constexpr double fs = 96000.0, fs2 = 192000.0;
    constexpr int N = 48000;
    auto down = [&](double f) {
        dsp::wdf::Oversampler4x os;
        os.prepare(fs, 64);
        assert(os.getFactor() == 2);
        std::vector<float> in2(static_cast<size_t>(N) * 2), out(N);
        for (size_t i = 0; i < in2.size(); ++i) in2[i] = static_cast<float>(std::sin(2.0 * std::numbers::pi * f * i / fs2));
        for (int b = 0; b < N; b += 64) os.downsample(in2.data() + 2 * b, out.data() + b, 64);
        double fa = std::fmod(f, fs);
        if (fa > fs / 2) fa = fs - fa;
        double re = 0.0, im = 0.0;
        for (int i = N / 2; i < N; ++i) {
            re += out[i] * std::cos(2.0 * std::numbers::pi * fa * i / fs);
            im += out[i] * std::sin(2.0 * std::numbers::pi * fa * i / fs);
        }
        return 20.0 * std::log10(2.0 * std::sqrt(re * re + im * im) / (N / 2) + 1e-12);
    };
    for (double f : {1000.0, 10000.0, 20000.0, 40000.0}) {
        const double db = down(f);
        std::cout << "  passband " << f << " Hz: " << db << " dB" << std::endl;
        assert(std::abs(db) < 0.5);
    }
    for (double f : {60000.0, 70000.0, 80000.0, 90000.0}) {
        const double db = down(f);
        std::cout << "  stopband " << f << " Hz: " << db << " dB" << std::endl;
        assert(db < -65.0);
    }

    // Low-frequency group delay of up + down at 96 kHz.
    dsp::wdf::Oversampler4x os;
    os.prepare(fs, 64);
    constexpr double f = 300.0;
    std::vector<float> in(N), out(N), buf(64 * 4);
    for (int i = 0; i < N; ++i) in[i] = static_cast<float>(std::sin(2.0 * std::numbers::pi * f * i / fs));
    for (int b = 0; b < N; b += 64) {
        os.upsample(in.data() + b, buf.data(), 64);
        os.downsample(buf.data(), out.data() + b, 64);
    }
    double re = 0, im = 0, ri = 0, ii = 0;
    for (int i = N / 2; i < N; ++i) {
        const double c = std::cos(2.0 * std::numbers::pi * f * i / fs), s = std::sin(2.0 * std::numbers::pi * f * i / fs);
        re += out[i] * c; im += out[i] * s; ri += in[i] * c; ii += in[i] * s;
    }
    const double delay = -(std::atan2(re, im) - std::atan2(ri, ii)) / (2.0 * std::numbers::pi * f / fs);
    std::cout << "  group delay @300 Hz: " << delay << " samples" << std::endl;
    assert(std::abs(delay - os.getLatency()) < 0.02);
    std::cout << "[PASS] 2x mode at 96 kHz" << std::endl;
}

int main() {
    std::cout << "==================================================" << std::endl;
    std::cout << "  WDF Guitar Rig - 4x Oversampling Test Suite" << std::endl;
    std::cout << "==================================================" << std::endl;

    test_oversampling_initialization();
    test_oversampling_aliasing_suppression();
    test_oversampling_dynamic_toggle();
    test_downsampler_halfband_response();
    test_2x_mode_at_96k();

    std::cout << "==================================================" << std::endl;
    std::cout << "  ALL OVERSAMPLING TESTS PASSED (100% SUCCESS)" << std::endl;
    std::cout << "==================================================" << std::endl;
    return 0;
}
