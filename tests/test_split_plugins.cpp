// Pedal and amp as separate plugins (issue #139).
//
//  1. Amp plugin == full plugin with pedal "None": bit-identical, every amp, every input
//     jack, 48 and 96 kHz.
//  2. Pedal plugin with pedal "None" or switched off: the input, delayed by the reported
//     latency, bit-identical.
//  3. Pedal plugin -> amp plugin vs the full plugin, every pedal x every amp on its first
//     input (the reference load of the pedal plugin), factory settings, 48 kHz. Gate,
//     fixed before any tuning and never to be loosened:
//       - output level (RMS) within 0.5 dB
//       - 1/3-octave spectrum within 1.0 dB from 40 Hz to 12.5 kHz, in every band no
//         more than 40 dB below the strongest band
//     The time-domain null residual is reported, not gated (two resamplers in the chain).
//     For reference the same metrics are reported for the full plugin fed with its input
//     after one extra 4x/2x resampler round trip ("rt"): the part of the deviation that
//     any chain with a DAW insert between pedal and amp has, whatever the pedal/amp interface.
//  4. Level calibration: the pedal plugin maps 1.0 full scale to 0.35 V at its input and
//     output, as the full plugin does at the amp input.
//  5. Plugin identity: distinct names and state types; a state of one plugin type is
//     never applied to another; the parameter subsets match the full plugin.
#include "dsp/circuits/PedalRig.h"
#include "dsp/circuits/RigManager.h"
#include "plugin/PluginProcessor.h"
#include "plugin/AmpModels.h"

#include <juce_dsp/juce_dsp.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using plugin_edition::Edition;

namespace {

int g_failed = 0;
int g_passed = 0;

void report(const std::string& name, bool ok, const std::string& msg = "") {
    (ok ? g_passed : g_failed)++;
    std::printf("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", name.c_str(), msg.empty() ? "" : " - ", msg.c_str());
}

void setParam(VintampedAudioProcessor& p, const char* id, float value) {
    auto* param = p.getAPVTS().getParameter(id);
    if (param == nullptr) return;
    param->setValueNotifyingHost(param->convertTo0to1(value));
    p.flushPendingModelSwitch();
}

void prepare(VintampedAudioProcessor& p, double sr, int block) {
    p.setPlayConfigDetails(2, 2, sr, block);
    p.prepareToPlay(sr, block);
}

/// Guitar-like test signal: a plucked E chord, 0.1 full scale per note (35 mV at the jack).
std::vector<float> guitarSignal(double sr, double seconds, double pluckEvery = 0.5) {
    const size_t n = static_cast<size_t>(sr * seconds);
    std::vector<float> x(n);
    const double f[] = {82.41, 123.47, 164.81, 207.65, 246.94, 329.63};
    for (size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / sr;
        const double tp = std::fmod(t, pluckEvery);
        const double env = std::exp(-tp * 4.0);
        double v = 0.0;
        for (double fk : f) v += std::sin(2.0 * juce::MathConstants<double>::pi * fk * t);
        x[i] = static_cast<float>(0.1 * env * v);
    }
    return x;
}

/// On the heap: several instances together overflow the stack.
std::unique_ptr<VintampedAudioProcessor> makePlugin(Edition edition) {
    return std::make_unique<VintampedAudioProcessor>(edition);
}

/// Runs one block through a processor (both channels = the guitar), returns the left output.
void runBlock(VintampedAudioProcessor& p, const float* in, float* out, int n, juce::AudioBuffer<float>& buf) {
    juce::MidiBuffer midi;
    buf.setSize(2, n, false, false, true);
    buf.copyFrom(0, 0, in, n);
    buf.copyFrom(1, 0, in, n);
    p.processBlock(buf, midi);
    std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + n, out);
}

// ---------------------------------------------------------------------------------
// 1. Amp plugin vs full plugin with no pedal
// ---------------------------------------------------------------------------------
void testAmpPluginBitIdentical() {
    for (double sr : {48000.0, 96000.0}) {
        constexpr int kBlock = 128;
        const auto fullOwner = makePlugin(Edition::Full);
        auto& full = *fullOwner;
        const auto ampOwner = makePlugin(Edition::Amp);
        auto& amp = *ampOwner;
        prepare(full, sr, kBlock);
        prepare(amp, sr, kBlock);
        setParam(full, "pedal_type", 0.0f);
        const auto x = guitarSignal(sr, 0.25);
        const int segment = static_cast<int>(x.size()) / kBlock * kBlock;
        std::vector<float> a(static_cast<size_t>(segment)), b(static_cast<size_t>(segment));
        juce::AudioBuffer<float> buf;
        int mismatches = 0, cases = 0;
        std::string first;
        for (int rig = 0; rig < plugin_amp::kNumAmps; ++rig) {
            for (auto* p : {&full, &amp}) setParam(*p, "rig_preset", static_cast<float>(rig));
            const auto preset = plugin_amp::ampFromIndex(rig);
            // Input jacks: the generic selector, plus the amps with their own input switch.
            std::vector<std::pair<const char*, int>> inputs;
            for (int j = 0; j < 5; ++j) inputs.push_back({"amp_input", j});
            if (preset == dsp::circuits::RigPreset::ClassA30Chime)
                for (int j = 0; j < 5; ++j) inputs.push_back({"classa30_input", j});
            if (preset == dsp::circuits::RigPreset::ClassA15EF86)
                for (int j = 0; j < 3; ++j) inputs.push_back({"classa15_input", j});
            if (preset == dsp::circuits::RigPreset::BritLeadHighGain)
                for (int j = 0; j < 2; ++j) inputs.push_back({"brit_lead_input", j});
            for (const auto& [id, value] : inputs) {
                for (auto* p : {&full, &amp}) setParam(*p, id, static_cast<float>(value));
                for (int o = 0; o < segment; o += kBlock) {
                    runBlock(full, x.data() + o, a.data() + o, kBlock, buf);
                    runBlock(amp, x.data() + o, b.data() + o, kBlock, buf);
                }
                ++cases;
                if (!std::equal(a.begin(), a.end(), b.begin())) {
                    ++mismatches;
                    if (first.empty()) first = "amp " + std::to_string(rig) + " " + id + "=" + std::to_string(value);
                }
            }
            for (auto* p : {&full, &amp}) { setParam(*p, "amp_input", 0.0f); setParam(*p, "classa30_input", 0.0f); setParam(*p, "classa15_input", 0.0f); setParam(*p, "brit_lead_input", 0.0f); }
        }
        report("Amp plugin == full plugin without pedal, bit-identical @" + std::to_string(int(sr)) + " Hz",
               mismatches == 0, std::to_string(cases) + " amp/input cases" + (first.empty() ? "" : ", first mismatch: " + first));
    }
}

// ---------------------------------------------------------------------------------
// 2. Pedal plugin pass-through
// ---------------------------------------------------------------------------------
void testPedalPluginPassThrough() {
    for (double sr : {48000.0, 96000.0}) {
        for (bool oversampling : {true, false}) {
            constexpr int kBlock = 100; // not a multiple of the 16-sample control raster
            const auto pedalsOwner = makePlugin(Edition::Pedals);
            auto& pedals = *pedalsOwner;
            setParam(pedals, "oversampling_enabled", oversampling ? 1.0f : 0.0f);
            prepare(pedals, sr, kBlock);
            const int latency = pedals.getLatencySamples();
            const auto x = guitarSignal(sr, 0.1);
            juce::AudioBuffer<float> buf;
            bool ok = true;
            std::string what;
            // Pedal None, then a pedal switched off by its footswitch.
            for (int pass = 0; pass < 2 && ok; ++pass) {
                if (pass == 1) { setParam(pedals, "pedal_type", 2.0f); setParam(pedals, "pedal_bypass", 1.0f); }
                std::vector<float> y(x.size());
                const int total = static_cast<int>(x.size()) / kBlock * kBlock;
                for (int o = 0; o < total; o += kBlock) runBlock(pedals, x.data() + o, y.data() + o, kBlock, buf);
                // pass 0 starts with an empty delay line; pass 1 continues the stream
                for (int i = latency; i < total && ok; ++i)
                    if (y[static_cast<size_t>(i)] != x[static_cast<size_t>(i - latency)]) { ok = false; what = (pass == 0 ? "None" : "bypassed") + std::string(" at sample ") + std::to_string(i); }
            }
            report("Pedal plugin off/None = input delayed by " + std::to_string(latency) + " samples, bit-identical @" +
                   std::to_string(int(sr)) + (oversampling ? " Hz" : " Hz, oversampling off"), ok, what);
        }
    }
}

// ---------------------------------------------------------------------------------
// 3. Pedal plugin -> amp plugin vs full plugin
// ---------------------------------------------------------------------------------
struct Spectrum { std::vector<double> bandsDb; double rmsDb = -300.0; };

Spectrum analyse(const float* x, size_t n, double sr) {
    constexpr int kOrder = 15;
    constexpr int kSize = 1 << kOrder;
    std::vector<float> data(static_cast<size_t>(2 * kSize), 0.0f);
    const size_t len = std::min<size_t>(n, kSize);
    double energy = 0.0;
    for (size_t i = 0; i < len; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * juce::MathConstants<double>::pi * static_cast<double>(i) / static_cast<double>(len - 1));
        data[i] = static_cast<float>(x[n - len + i] * w);
        energy += static_cast<double>(x[n - len + i]) * x[n - len + i];
    }
    juce::dsp::FFT fft(kOrder);
    fft.performFrequencyOnlyForwardTransform(data.data());
    Spectrum s;
    s.rmsDb = 10.0 * std::log10(energy / static_cast<double>(len) + 1e-30);
    // Centres 40 Hz .. 12.5 kHz (nominal base-2 third octaves around 1 kHz).
    for (int k = -14; k <= 11; ++k) {
        const double fc = 1000.0 * std::pow(2.0, k / 3.0);
        const double lo = fc / std::pow(2.0, 1.0 / 6.0), hi = fc * std::pow(2.0, 1.0 / 6.0);
        double e = 0.0;
        for (int bin = 1; bin < kSize / 2; ++bin) {
            const double f = bin * sr / kSize;
            if (f >= lo && f < hi) e += static_cast<double>(data[static_cast<size_t>(bin)]) * data[static_cast<size_t>(bin)];
        }
        s.bandsDb.push_back(10.0 * std::log10(e + 1e-30));
    }
    return s;
}

void testPedalIntoAmpMatchesFull() {
    constexpr double sr = 48000.0;
    constexpr int kBlock = 128;
    constexpr double kLevelGateDb = 0.5, kBandGateDb = 1.0, kBandFloorDb = 40.0;
    const auto x = guitarSignal(sr, 1.5);
    const int total = static_cast<int>(x.size()) / kBlock * kBlock;
    std::vector<float> xRt(x.size(), 0.0f);
    {
        dsp::wdf::Oversampler4x os;
        os.prepare(sr, kBlock);
        for (int o = 0; o < total; o += kBlock) {
            auto& up = os.getOversampledBuffer(kBlock);
            os.upsample(x.data() + o, up.data(), kBlock);
            os.downsample(up.data(), xRt.data() + o, kBlock);
        }
    }
    std::vector<float> yRt(static_cast<size_t>(total));
    const size_t warm = static_cast<size_t>(0.5 * sr);
    juce::AudioBuffer<float> buf;
    std::vector<float> yFull(static_cast<size_t>(total)), ySplit(static_cast<size_t>(total)), mid(static_cast<size_t>(kBlock));
    int fails = 0, pairs = 0;
    double worstLevel = 0.0, worstBand = 0.0;
    std::string worstPair;
    std::printf("    amp pedal  dLevel[dB]  maxBand[dB]  null[dB]   rt: dLevel  maxBand\n");
    for (int rig = 0; rig < plugin_amp::kNumAmps; ++rig) {
        const auto fullOwner = makePlugin(Edition::Full);
        auto& full = *fullOwner;
        const auto pedalsOwner = makePlugin(Edition::Pedals);
        auto& pedals = *pedalsOwner;
        const auto ampOwner = makePlugin(Edition::Amp);
        auto& amp = *ampOwner;
        const auto fullRtOwner = makePlugin(Edition::Full);
        auto& fullRt = *fullRtOwner;
        for (auto* p : {&full, &pedals, &amp, &fullRt}) prepare(*p, sr, kBlock);
        for (auto* p : {&full, &amp, &fullRt}) setParam(*p, "rig_preset", static_cast<float>(rig));
        for (int pedal = 1; pedal <= static_cast<int>(dsp::circuits::PedalType::SustainFuzz); ++pedal) {
            for (auto* p : {&full, &pedals, &fullRt}) setParam(*p, "pedal_type", static_cast<float>(pedal));
            for (int o = 0; o < total; o += kBlock) {
                runBlock(full, x.data() + o, yFull.data() + o, kBlock, buf);
                runBlock(fullRt, xRt.data() + o, yRt.data() + o, kBlock, buf);
                runBlock(pedals, x.data() + o, mid.data(), kBlock, buf);
                runBlock(amp, mid.data(), ySplit.data() + o, kBlock, buf);
            }
            const size_t n = static_cast<size_t>(total) - warm;
            const auto sf = analyse(yFull.data() + warm, n, sr);
            const auto ss = analyse(ySplit.data() + warm, n, sr);
            const auto sr2 = analyse(yRt.data() + warm, n, sr);
            const double dLevel = ss.rmsDb - sf.rmsDb;
            const double dLevelRt = sr2.rmsDb - sf.rmsDb;
            const double peak = *std::max_element(sf.bandsDb.begin(), sf.bandsDb.end());
            double maxBand = 0.0, maxBandRt = 0.0;
            for (size_t b = 0; b < sf.bandsDb.size(); ++b)
                if (sf.bandsDb[b] > peak - kBandFloorDb) {
                    maxBand = std::max(maxBand, std::abs(ss.bandsDb[b] - sf.bandsDb[b]));
                    maxBandRt = std::max(maxBandRt, std::abs(sr2.bandsDb[b] - sf.bandsDb[b]));
                }
            // Time-domain null after the pedal plugin's latency (report only).
            const int lat = pedals.getLatencySamples();
            double e = 0.0, r = 0.0;
            for (size_t i = warm; i + static_cast<size_t>(lat) < static_cast<size_t>(total); ++i) {
                const double d = ySplit[i + static_cast<size_t>(lat)] - yFull[i];
                e += static_cast<double>(yFull[i]) * yFull[i];
                r += d * d;
            }
            const double nullDb = 10.0 * std::log10(r / (e + 1e-30) + 1e-30);
            const bool ok = std::abs(dLevel) <= kLevelGateDb && maxBand <= kBandGateDb;
            std::printf("    %3d %5d  %+9.3f  %10.3f  %8.1f   %+9.3f  %7.3f%s\n", rig, pedal, dLevel, maxBand, nullDb,
                        dLevelRt, maxBandRt, ok ? "" : "  <-- over gate");
            ++pairs;
            if (!ok) ++fails;
            if (std::abs(dLevel) > std::abs(worstLevel)) worstLevel = dLevel;
            if (maxBand > worstBand) { worstBand = maxBand; worstPair = "amp " + std::to_string(rig) + " pedal " + std::to_string(pedal); }
        }
    }
    char msg[200];
    std::snprintf(msg, sizeof msg, "%d pairs, %d over gate; worst level %+.3f dB, worst band %.3f dB (%s)", pairs, fails, worstLevel, worstBand, worstPair.c_str());
    report("Pedal plugin -> amp plugin matches the full plugin (level 0.5 dB, 1/3 octave 1.0 dB)", fails == 0, msg);
}

// ---------------------------------------------------------------------------------
// 4. Level calibration
// ---------------------------------------------------------------------------------
void testCalibration() {
    static_assert(dsp::circuits::PedalBoard::kVoltsPerFullScale == 0.35f, "1.0 full scale = 0.35 V at the jack");
    // A clean pedal (Brit Blues OD at low drive) driven through the pedal plugin and
    // through the same circuit fed directly in volts at the oversampled rate: the
    // plugin output times 0.35 V must be the circuit's output voltage across the load.
    constexpr double sr = 48000.0;
    dsp::circuits::PedalRig rig;
    rig.prepare(sr, 128);
    rig.setPedalType(dsp::circuits::PedalType::BritBluesOD);
    rig.setPedalDrive(0.0f); rig.setPedalTone(0.5f); rig.setPedalLevel(0.5f);
    dsp::circuits::PedalBoard board;
    board.prepare(sr * 4);
    board.setTypeRaw(dsp::circuits::PedalType::BritBluesOD);
    board.applyDrive(0.0f); board.applyTone(0.5f); board.applyLevel(0.5f);
    board.setLoad(dsp::circuits::PedalRig::kReferenceLoadOhms, 0.0f, 0.0f);
    const double divider = dsp::circuits::PedalRig::kReferenceLoadOhms / (board.getOutputImpedance() + dsp::circuits::PedalRig::kReferenceLoadOhms);
    const double f = 440.0, amp = 0.02; // 7 mV
    const int n = 48000;
    std::vector<float> x(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) x[static_cast<size_t>(i)] = static_cast<float>(amp * std::sin(2.0 * juce::MathConstants<double>::pi * f * i / sr));
    std::vector<float> y = x;
    rig.processBlock(y.data(), y.size());
    double ePlugin = 0.0, eDirect = 0.0;
    for (int i = 0; i < n; ++i) {
        if (i >= n / 2) ePlugin += static_cast<double>(y[static_cast<size_t>(i)]) * y[static_cast<size_t>(i)] * 0.35 * 0.35;
    }
    for (int i = 0; i < n * 4; ++i) {
        const double v = amp * 0.35 * std::sin(2.0 * juce::MathConstants<double>::pi * f * i / (sr * 4));
        const double out = divider * board.processSample(static_cast<float>(v));
        if (i >= n * 2) eDirect += out * out / 4.0;
    }
    const double dDb = 10.0 * std::log10(ePlugin / eDirect);
    char msg[120];
    std::snprintf(msg, sizeof msg, "plugin vs volts-domain circuit: %+.4f dB", dDb);
    report("Pedal plugin level calibration (1.0 FS = 0.35 V at input and output)", std::abs(dDb) < 0.05, msg);
}

// ---------------------------------------------------------------------------------
// 5. Identity, parameters and state
// ---------------------------------------------------------------------------------
void testIdentityAndState() {
    const auto fullOwner = makePlugin(Edition::Full);
    auto& full = *fullOwner;
    const auto pedalsOwner = makePlugin(Edition::Pedals);
    auto& pedals = *pedalsOwner;
    const auto ampOwner = makePlugin(Edition::Amp);
    auto& amp = *ampOwner;
    report("Plugin names distinct", full.getName() == "Vintamped" && pedals.getName() == "Vintamped Pedals" && amp.getName() == "Vintamped Amp");

    // Parameter subsets: same IDs, ranges and defaults as the full plugin; together complete.
    bool subsetOk = true;
    int fullCount = 0, splitCount = 0;
    for (auto* p : full.getParameters()) {
        auto* fp = dynamic_cast<juce::RangedAudioParameter*>(p);
        ++fullCount;
        const auto id = fp->getParameterID();
        bool inSplit = false;
        for (auto* split : {&pedals, &amp}) {
            if (auto* sp = split->getAPVTS().getParameter(id)) {
                inSplit = true;
                ++splitCount;
                if (sp->getDefaultValue() != fp->getDefaultValue() || sp->getNumSteps() != fp->getNumSteps() ||
                    sp->getNormalisableRange().start != fp->getNormalisableRange().start ||
                    sp->getNormalisableRange().end != fp->getNormalisableRange().end) subsetOk = false;
            }
        }
        if (!inSplit) subsetOk = false;
    }
    // oversampling_enabled is in both split plugins.
    report("Split plugins carry the full plugin's parameters (same IDs, ranges, defaults)",
           subsetOk && splitCount == fullCount + 1,
           std::to_string(fullCount) + " full, " + std::to_string(splitCount) + " in pedal + amp");
    report("Pedal plugin has no amp parameters", pedals.getAPVTS().getParameter("rig_preset") == nullptr &&
           pedals.getAPVTS().getParameter("output_db") == nullptr && pedals.getAPVTS().getParameter("pedal_drive") != nullptr);
    report("Amp plugin has no pedal parameters", amp.getAPVTS().getParameter("pedal_type") == nullptr &&
           amp.getAPVTS().getParameter("pedal_bypass") == nullptr && amp.getAPVTS().getParameter("gain") != nullptr);

    // States of one type never load into another.
    setParam(full, "rig_preset", 4.0f);
    setParam(full, "pedal_type", 5.0f);
    juce::MemoryBlock fullState;
    full.getStateInformation(fullState);
    amp.setStateInformation(fullState.getData(), static_cast<int>(fullState.getSize()));
    pedals.setStateInformation(fullState.getData(), static_cast<int>(fullState.getSize()));
    report("Full-plugin state is not applied to the split plugins",
           amp.getAPVTS().getRawParameterValue("rig_preset")->load() == 0.0f &&
           pedals.getAPVTS().getRawParameterValue("pedal_type")->load() == 0.0f);

    // Each split plugin restores its own state, including per-model memory.
    setParam(pedals, "pedal_type", 2.0f);
    setParam(pedals, "pedal_drive", 0.77f);
    setParam(pedals, "pedal_type", 3.0f);
    setParam(pedals, "pedal_drive", 0.21f);
    juce::MemoryBlock pedalState;
    pedals.getStateInformation(pedalState);
    const auto pedals2Owner = makePlugin(Edition::Pedals);
    auto& pedals2 = *pedals2Owner;
    pedals2.setStateInformation(pedalState.getData(), static_cast<int>(pedalState.getSize()));
    float remembered = -1.0f;
    const bool rememberedOk = pedals2.getModelMemory().rememberedPedalValue(2, "pedal_drive", remembered);
    report("Pedal plugin restores its state and per-pedal memory",
           pedals2.getAPVTS().getRawParameterValue("pedal_type")->load() == 3.0f &&
           std::abs(pedals2.getAPVTS().getRawParameterValue("pedal_drive")->load() - 0.21f) < 1e-4f &&
           rememberedOk && std::abs(remembered - 0.77f) < 1e-4f);

    setParam(amp, "rig_preset", 1.0f);
    setParam(amp, "gain", 0.66f);
    setParam(amp, "rig_preset", 4.0f);
    setParam(amp, "gain", 0.12f);
    juce::MemoryBlock ampState;
    amp.getStateInformation(ampState);
    const auto amp2Owner = makePlugin(Edition::Amp);
    auto& amp2 = *amp2Owner;
    amp2.setStateInformation(ampState.getData(), static_cast<int>(ampState.getSize()));
    const bool ampRemembered = amp2.getModelMemory().rememberedAmpValue(1, "gain", remembered);
    report("Amp plugin restores its state and per-amp memory",
           amp2.getAPVTS().getRawParameterValue("rig_preset")->load() == 4.0f &&
           std::abs(amp2.getAPVTS().getRawParameterValue("gain")->load() - 0.12f) < 1e-4f &&
           ampRemembered && std::abs(remembered - 0.66f) < 1e-4f);

    // The full plugin still loads its own state (old projects keep working).
    const auto full2Owner = makePlugin(Edition::Full);
    auto& full2 = *full2Owner;
    full2.setStateInformation(fullState.getData(), static_cast<int>(fullState.getSize()));
    report("Full plugin still restores its own state",
           full2.getAPVTS().getRawParameterValue("rig_preset")->load() == 4.0f &&
           full2.getAPVTS().getRawParameterValue("pedal_type")->load() == 5.0f);
}

} // namespace

// Two executables from this file: split_plugins_tests (checks 1, 2, 4, 5) and, with
// SPLIT_PLUGINS_MATRIX, split_plugins_matrix_tests (check 3, the pedal x amp matrix).
int main() {
    const juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::printf("Split pedal / amp plugins (issue #139)\n");
#ifdef SPLIT_PLUGINS_MATRIX
    testPedalIntoAmpMatchesFull();
#else
    testIdentityAndState();
    testCalibration();
    testPedalPluginPassThrough();
    testAmpPluginBitIdentical();
#endif
    std::printf("\n%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
