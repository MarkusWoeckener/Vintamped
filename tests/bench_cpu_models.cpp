// Per-model CPU regression benchmark for CI (offline, no audio device).
//
// Runs the real plugin processor, mono in / stereo out, 128-sample blocks,
// oversampling on (4x at 48 kHz, 2x at 96 kHz: the amp core runs at 192 kHz
// either way), at 48 kHz and 96 kHz, and writes block timings as
// JSON. Three kinds of scenario are measured per sample rate:
//
//   amp    every factory rig preset, no pedal (steady state)
//   chain  each of the five pedals, active, in front of the most expensive
//          amp (Tweed '59 4x10 (5F6-A), see tools/ci/cpu-baseline-windows.json)
//   events every factory rig with deterministic hard knob jumps (gain, tone
//          stack, master, sag) and preset / pedal topology switches; the worst
//          block in a short window after each event is reported per event type,
//          separately from the steady-state runs
//   hot    full drive (#66): the Bassman and the AB763 with gain/volume,
//          treble and master at maximum, alone and behind each pedal with
//          drive and level at maximum; reports p99/max and the number of
//          blocks over the deadline
//   split  the separate plugins (#139, not in the default kinds): the pedal
//          plugin alone with each pedal, and the amp plugin alone with each amp;
//          their sum compares with the "chain" runs of the full plugin
//   full_chain  (#162, not in the default kinds) four active pedals in front of every
//          amp: the most expensive pedal in slot 1, slots 2 to 4 with the next three
//
// This is NOT a realtime qualification: CI runners have no ASIO driver, share
// CPUs with other jobs and run at unknown clocks. The output is meant for
// relative comparison against a stored baseline. Each steady scenario's mean
// block time is also divided by a fixed scalar calibration workload measured
// in the same process, to reduce the effect of runner speed.
//
// Usage: bench_cpu_models <out.json> [seconds_per_run] [runs] [rates] [kinds] [amps]
//   rates: comma-separated sample rates, default "48000,96000"
//   kinds: comma-separated scenario kinds to run, default "amp,chain,events,hot"
//   amps:  comma-separated amp ids (e.g. "blackface_2x12"), default all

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
#include <sstream>
#include <string>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
using dsp::circuits::PedalType;
using dsp::circuits::RigPreset;

struct Model {
    RigPreset preset;
    const char* id;
    const char* name;
};

constexpr std::array<Model, 13> kModels = {{
    {RigPreset::Blackface65, "blackface_ab763", "Blackface '65 Reverb (AB763)"},
    {RigPreset::Tweed59, "tweed_5f6a", "Tweed '59 4x10 (5F6-A)"},
    {RigPreset::BritKT66_62, "brit_kt66_62", "Brit KT66 Tremolo '62"},
    {RigPreset::ClassA30Chime, "class_a30_tone_unit", "Class-A 30 Treble '63"},
    {RigPreset::BritLeadHighGain, "brit_lead_2204", "Brit Lead '81 (2204)"},  // preset uses the 2204 since #24
    {RigPreset::Tweed58_1x8, "tweed_5f1", "Tweed '58 1x8 (5F1)"},
    {RigPreset::ClassA15EF86, "class_a15_ef86", "Class-A 15 '60 (EF86)"},
    {RigPreset::BritEL34_69, "brit_el34_1959", "Brit EL34 '69 (1959)"},
    {RigPreset::Tweed57_1x12, "tweed_5e3", "Tweed '57 1x12 (5E3)"},
    {RigPreset::Blackface65_1x10, "blackface_1x10", "Blackface '65 1x10 (AA1164)"},
    {RigPreset::Blackface65_2x12, "blackface_2x12", "Blackface '65 2x12 (AB763)"},
    {RigPreset::SolidState85_1x10, "solid_state_25", "Solid State '85 1x10"},
    {RigPreset::BritKT66_65, "brit_kt66_65_head", "Brit KT66 '65 Head"},
}};

struct Pedal {
    PedalType type;
    const char* id;
    const char* name;
};

constexpr std::array<Pedal, 17> kPedals = {{
    {PedalType::BritBluesOD, "brit_blues_od_pedal", "Brit Blues OD"},
    {PedalType::GreenOD9, "green_od9", "Green OD 9"},
    {PedalType::YellowAsymOD, "yellow_asym_od", "Yellow Asym OD"},
    {PedalType::RoundFuzzGe, "round_fuzz_ge", "Round Fuzz Ge"},
    {PedalType::TrebleBooster, "treble_booster", "Treble Booster"},
    {PedalType::PlusDist, "plus_dist", "Plus Dist"},
    {PedalType::BlackOpDist, "black_op_dist", "Black Op Dist"},
    {PedalType::GoldTransparentOD, "gold_od", "Gold Transparent OD"},
    {PedalType::OrangeDist, "orange_dist", "Orange Dist 1"},
    {PedalType::BritFuzzMk2, "brit_fuzz_mk2", "Brit Fuzz MkII"},
    {PedalType::SustainFuzz, "sustain_fuzz", "Sustain Fuzz"},
    {PedalType::BritDrive, "brit_drive", "Brit Drive"},
    {PedalType::OrangePhase, "orange_phase", "Orange Phase"},
    {PedalType::BlueChorus, "blue_chorus", "Blue Chorus"},
    {PedalType::AnalogEcho, "analog_echo", "Analog Echo"},
    {PedalType::RedComp, "red_comp", "Red Comp"},
    {PedalType::PhotoVibe, "photo_vibe", "Photo Vibe"},
}};

// Most expensive amp in the 0.9.20 baseline (mean ~60 % above the next one).
// Fixed rather than picked at runtime so that chain ids stay stable for the
// baseline comparison.
constexpr size_t kChainAmp = 1;  // Tweed '59 4x10 (5F6-A)

// Amps whose solver work grows most with drive level (#66): full drive runs.
constexpr std::array<size_t, 2> kHotAmps = {1, 0};  // Tweed '59 4x10 (5F6-A), Blackface AB763

// Pedals of the "full_chain" scenarios, slots 1 to 4.
constexpr std::array<PedalType, 4> kFullChain = {PedalType::SustainFuzz, PedalType::BritFuzzMk2,
                                                 PedalType::RoundFuzzGe, PedalType::OrangeDist};

constexpr int kBlock = 128;

double deadlineUs(double sampleRate) { return 1e6 * kBlock / sampleRate; }

// Deterministic guitar-like test signal: plucked open-chord notes with decaying
// harmonics, cycling through normal level, hard attack and silence so that
// solver paths for small signal, overdrive and recovery are all exercised.
std::vector<float> makeInput(double sampleRate, int numSamples) {
    std::vector<float> x(static_cast<size_t>(numSamples), 0.0f);
    const double notes[] = {82.41, 110.0, 146.83, 196.0, 246.94, 329.63};
    const int period = static_cast<int>(4.0 * sampleRate);
    for (int n = 0; n < numSamples; ++n) {
        const int phase = n % period;
        const double t = phase / sampleRate;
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

void setParam(VintampedAudioProcessor& p, const char* id, float value) {
    if (auto* param = p.getAPVTS().getParameter(id))
        param->setValueNotifyingHost(param->convertTo0to1(value));
}

// --- Event scenarios --------------------------------------------------------

enum EventType { Gain, ToneStack, Master, Sag, PresetSwitch, PedalSwitch, kNumEventTypes };

constexpr std::array<const char*, kNumEventTypes> kEventIds = {
    "gain_jump", "tonestack_jump", "master_jump", "sag_jump", "preset_switch", "pedal_switch"};

constexpr double kEventSpacingSec = 0.25;  // > window, so events do not overlap
constexpr double kEventWindowSec = 0.050;  // covers the 20 ms parameter ramps

// One cycle of event slots. Pedal and preset switches come in pairs (in/out,
// away/back), so that every other event acts on the model under test with its
// own preset defaults and no pedal.
enum Slot { SGain, STone, SMaster, SSag, SPedalIn, SPedalOut, SPresetAway, SPresetBack, kNumSlots };

constexpr std::array<EventType, kNumSlots> kSlotType = {
    Gain, ToneStack, Master, Sag, PedalSwitch, PedalSwitch, PresetSwitch, PresetSwitch};

// One pedal is switched in per cycle, so five cycles cover all five pedals.
constexpr int kEventCycles = static_cast<int>(kPedals.size());

// Applies slot `slot` in cycle `k` for model `modelIndex`. Knob jumps go to the
// end stops (1 in even cycles, 0 in odd ones). The pedal switched in cycles
// through all five pedals. The preset switch goes to the next factory preset
// and back. Fully deterministic.
void applyEvent(VintampedAudioProcessor& p, size_t modelIndex, Slot slot, int k) {
    const float v = (k % 2 == 0) ? 1.0f : 0.0f;
    switch (slot) {
        case SGain:
            setParam(p, "gain", v);
            setParam(p, "volume_normal", v);
            break;
        case STone:
            for (const char* id : {"bass", "middle", "treble", "presence"}) setParam(p, id, v);
            break;
        case SMaster: setParam(p, "master", v); break;
        case SSag: setParam(p, "sag_amount", v); break;
        case SPedalIn:
            setParam(p, "pedal_type",
                     static_cast<float>(static_cast<int>(kPedals[static_cast<size_t>(k) % kPedals.size()].type)));
            break;
        case SPedalOut: setParam(p, "pedal_type", static_cast<float>(static_cast<int>(PedalType::None))); break;
        case SPresetAway:
            setParam(p, "rig_preset",
                     static_cast<float>(static_cast<int>(kModels[(modelIndex + 1) % kModels.size()].preset)));
            break;
        case SPresetBack:
            setParam(p, "rig_preset", static_cast<float>(static_cast<int>(kModels[modelIndex].preset)));
            break;
        default: break;
    }
}

// --- One measured run -------------------------------------------------------

struct Scenario {
    std::string id;     // e.g. "48k/chain/ts9"
    std::string name;   // human readable
    std::string kind;   // "amp", "chain" or "events"
    size_t model = 0;
    int pedal = -1;     // index into kPedals, -1 = none
    double sampleRate = 48000.0;
    plugin_edition::Edition edition = plugin_edition::Edition::Full;
};

struct RunStats {
    double meanUs = 0, p99Us = 0, maxUs = 0;
    std::array<double, kNumEventTypes> eventMaxUs{};
    std::array<int, kNumEventTypes> eventCount{};
    int overDeadline = 0;  // blocks over the deadline
    bool finite = true;
};

RunStats runOnce(const Scenario& sc, const std::vector<float>& input) {
    const double sr = sc.sampleRate;
    auto proc = std::make_unique<VintampedAudioProcessor>(sc.edition);
    proc->setPlayConfigDetails(1, 2, sr, kBlock);
    proc->prepareToPlay(sr, kBlock);
    setParam(*proc, "rig_preset", static_cast<float>(static_cast<int>(kModels[sc.model].preset)));
    setParam(*proc, "oversampling_enabled", 1.0f);

    juce::AudioBuffer<float> buffer(2, kBlock);
    juce::MidiBuffer midi;
    const int inputBlocks = static_cast<int>(input.size()) / kBlock;
    const bool events = sc.kind == "events";
    const int spacing = static_cast<int>(std::lround(kEventSpacingSec * sr / kBlock));
    const int window = static_cast<int>(std::ceil(kEventWindowSec * sr / kBlock));
    // Event runs last at least kEventCycles full slot cycles, so that every
    // pedal is switched in once whatever seconds_per_run is (input loops).
    const int numBlocks = events ? std::max(inputBlocks, (kEventCycles * kNumSlots + 1) * spacing) : inputBlocks;

    auto feed = [&](int b) {
        buffer.copyFrom(0, 0, input.data() + static_cast<size_t>(b) * kBlock, kBlock);
        buffer.clear(1, 0, kBlock);
    };

    // The amp's factory controls were set by the rig_preset change above (message
    // thread); an amp change no longer touches the pedal (issue #67).
    feed(0);
    proc->processBlock(buffer, midi);
    if (sc.kind == "hot")
        for (const char* id : {"gain", "volume_normal", "treble", "treble_normal", "master"}) setParam(*proc, id, 1.0f);
    if (sc.pedal >= 0) {
        setParam(*proc, "pedal_type",
                 static_cast<float>(static_cast<int>(kPedals[static_cast<size_t>(sc.pedal)].type)));
        setParam(*proc, "pedal_bypass", 0.0f);
        if (sc.kind == "hot") {
            setParam(*proc, "pedal_drive", 1.0f);
            setParam(*proc, "pedal_level", 1.0f);
        }
    }

    if (sc.kind == "full_chain")
        for (size_t k = 0; k < kFullChain.size(); ++k)
            setParam(*proc, ("pedal" + (k == 0 ? std::string() : std::to_string(k + 1)) + "_type").c_str(),
                     static_cast<float>(static_cast<int>(kFullChain[k])));

    // Warm-up (~1.07 s at any rate): settle preset change, parameter smoothing
    // and supply start-up.
    const int warmupBlocks = static_cast<int>(std::ceil(400.0 * sr / 48000.0));
    for (int b = 1; b < warmupBlocks; ++b) {
        feed(b % inputBlocks);
        proc->processBlock(buffer, midi);
    }

    std::vector<double> us;
    us.reserve(static_cast<size_t>(numBlocks));
    RunStats s;
    int eventIndex = 0;
    EventType current = Gain;
    int sinceEvent = window;  // outside any window
    for (int b = 0; b < numBlocks; ++b) {
        if (events && b > 0 && b % spacing == 0) {
            const auto slot = static_cast<Slot>(eventIndex % kNumSlots);
            current = kSlotType[slot];
            applyEvent(*proc, sc.model, slot, eventIndex / kNumSlots);
            ++s.eventCount[current];
            ++eventIndex;
            sinceEvent = 0;
        }
        feed(b % inputBlocks);
        const auto t0 = Clock::now();
        proc->processBlock(buffer, midi);
        const auto t1 = Clock::now();
        const double t = std::chrono::duration<double, std::micro>(t1 - t0).count();
        us.push_back(t);
        if (t > deadlineUs(sr)) ++s.overDeadline;
        if (events && sinceEvent < window) {
            s.eventMaxUs[current] = std::max(s.eventMaxUs[current], t);
            ++sinceEvent;
        }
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

std::string rateTag(double sr) {
    std::ostringstream o;
    o << static_cast<int>(std::lround(sr / 1000.0)) << "k";
    return o.str();
}

std::string jsonEscape(const std::string& s) {
    std::string r;
    for (char c : s) {
        if (c == '"' || c == '\\') r += '\\';
        r += c;
    }
    return r;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "usage: bench_cpu_models <out.json> [seconds_per_run] [runs] [rates] [kinds] [amps]\n";
        return 2;
    }
    const std::string outPath = argv[1];
    const double seconds = argc > 2 ? std::stod(argv[2]) : 8.0;
    const int runs = argc > 3 ? std::stoi(argv[3]) : 3;
    std::vector<double> rates;
    {
        std::stringstream ss(argc > 4 ? argv[4] : "48000,96000");
        std::string item;
        while (std::getline(ss, item, ','))
            if (!item.empty()) rates.push_back(std::stod(item));
    }

    std::vector<std::string> kinds;
    {
        std::stringstream ss(argc > 5 ? argv[5] : "amp,chain,events,hot");
        std::string item;
        while (std::getline(ss, item, ','))
            if (!item.empty()) kinds.push_back(item);
    }
    const auto wanted = [&](const char* kind) { return std::find(kinds.begin(), kinds.end(), kind) != kinds.end(); };
    std::vector<std::string> amps;
    {
        std::stringstream ss(argc > 6 ? argv[6] : "");
        std::string item;
        while (std::getline(ss, item, ','))
            if (!item.empty()) amps.push_back(item);
    }
    for (const auto& id : amps)
        if (std::none_of(kModels.begin(), kModels.end(), [&](const Model& m) { return id == m.id; })) {
            std::cerr << "unknown amp: " << id << "\n";
            return 2;
        }
    using plugin_edition::Edition;

    const juce::ScopedJuceInitialiser_GUI juceInit;
    juce::MessageManager::getInstance()->setCurrentThreadAsMessageThread();

    std::vector<Scenario> scenarios;
    for (double sr : rates) {
        const auto tag = rateTag(sr);
        if (wanted("amp"))
            for (size_t i = 0; i < kModels.size(); ++i)
                scenarios.push_back({tag + "/amp/" + kModels[i].id, kModels[i].name, "amp", i, -1, sr});
        if (wanted("chain"))
            for (size_t p = 0; p < kPedals.size(); ++p)
                scenarios.push_back({tag + "/chain/" + kPedals[p].id,
                                     std::string(kPedals[p].name) + " > " + kModels[kChainAmp].name, "chain",
                                     kChainAmp, static_cast<int>(p), sr});
        if (wanted("full_chain"))
            for (size_t i = 0; i < kModels.size(); ++i)
                scenarios.push_back({tag + "/full_chain/" + kModels[i].id, std::string("four pedals > ") + kModels[i].name,
                                     "full_chain", i, -1, sr});
        if (wanted("events"))
            for (size_t i = 0; i < kModels.size(); ++i)
                scenarios.push_back({tag + "/events/" + kModels[i].id, kModels[i].name, "events", i, -1, sr});
        if (wanted("split")) {
            for (size_t p = 0; p < kPedals.size(); ++p)
                scenarios.push_back({tag + "/pedal_plugin/" + kPedals[p].id, std::string(kPedals[p].name) + " (pedal plugin)",
                                     "split", 0, static_cast<int>(p), sr, Edition::Pedals});
            for (size_t i = 0; i < kModels.size(); ++i)
                scenarios.push_back({tag + "/amp_plugin/" + kModels[i].id, kModels[i].name + std::string(" (amp plugin)"),
                                     "split", i, -1, sr, Edition::Amp});
        }
        if (wanted("hot"))
            for (size_t i : kHotAmps)
                for (int p = -1; p < static_cast<int>(kPedals.size()); ++p) {
                    const std::string pid = p < 0 ? "no_pedal" : kPedals[static_cast<size_t>(p)].id;
                    const std::string pname = p < 0 ? "no pedal" : kPedals[static_cast<size_t>(p)].name;
                    scenarios.push_back({tag + "/hot/" + kModels[i].id + "/" + pid,
                                         pname + " max > " + kModels[i].name + " max", "hot", i, p, sr});
                }
    }

    if (!amps.empty())
        std::erase_if(scenarios, [&](const Scenario& sc) {
            return std::find(amps.begin(), amps.end(), kModels[sc.model].id) == amps.end();
        });

    const double calib = calibrationMs();
    std::cout << std::fixed << std::setprecision(2);
    std::cout << "calibration_ms " << calib << "\n";

    std::ostringstream steadyJson, eventsJson, ratesJson;
    steadyJson << std::setprecision(6);
    eventsJson << std::setprecision(6);
    bool firstSteady = true, firstEvents = true;
    for (size_t r = 0; r < rates.size(); ++r)
        ratesJson << (r ? ", " : "") << "\"" << rateTag(rates[r]) << "\": {\"sample_rate\": " << rates[r]
                  << ", \"deadline_us\": " << std::setprecision(6) << deadlineUs(rates[r])
                  << ", \"oversampling\": " << dsp::wdf::Oversampler4x::factorForRate(rates[r]) << "}";

    bool allFinite = true;
    std::vector<float> input;
    double inputRate = 0.0;
    for (const auto& sc : scenarios) {
        if (sc.sampleRate != inputRate) {
            input = makeInput(sc.sampleRate, static_cast<int>(seconds * sc.sampleRate) / kBlock * kBlock);
            inputRate = sc.sampleRate;
        }
        const double deadline = deadlineUs(sc.sampleRate);
        // Steady: keep the fastest run (noise from other tenants only ever
        // adds time). Events: keep the smallest per-type maximum, same reason.
        RunStats best;
        best.meanUs = 1e300;
        std::array<double, kNumEventTypes> eventMax;
        eventMax.fill(1e300);
        std::array<int, kNumEventTypes> eventCount{};
        bool finite = true;
        for (int r = 0; r < runs; ++r) {
            const auto s = runOnce(sc, input);
            finite = finite && s.finite;
            if (s.meanUs < best.meanUs) best = s;
            for (int e = 0; e < kNumEventTypes; ++e) eventMax[e] = std::min(eventMax[e], s.eventMaxUs[e]);
            eventCount = s.eventCount;
        }
        allFinite = allFinite && finite;
        const char* nf = finite ? "" : "  NON-FINITE OUTPUT";

        if (sc.kind == "events") {
            std::cout << std::left << std::setw(34) << sc.id << std::right;
            for (int e = 0; e < kNumEventTypes; ++e)
                std::cout << "  " << kEventIds[e] << " " << eventMax[e];
            std::cout << " us" << nf << "\n";
            eventsJson << (firstEvents ? "" : ",\n") << "    \"" << sc.id << "\": {\"name\": \""
                       << jsonEscape(sc.name) << "\", \"sample_rate\": " << sc.sampleRate
                       << ", \"deadline_us\": " << deadline << ", \"max_us\": {";
            for (int e = 0; e < kNumEventTypes; ++e)
                eventsJson << (e ? ", " : "") << "\"" << kEventIds[e] << "\": " << eventMax[e];
            eventsJson << "}, \"count\": {";
            for (int e = 0; e < kNumEventTypes; ++e)
                eventsJson << (e ? ", " : "") << "\"" << kEventIds[e] << "\": " << eventCount[e];
            eventsJson << "}, \"finite\": " << (finite ? "true" : "false") << "}";
            firstEvents = false;
        } else {
            const double normalized = best.meanUs / calib;
            std::cout << std::left << std::setw(34) << sc.id << std::right
                      << " mean " << std::setw(8) << best.meanUs << " us"
                      << "  p99 " << std::setw(8) << best.p99Us << " us"
                      << "  max " << std::setw(9) << best.maxUs << " us"
                      << "  load " << std::setw(6) << 100.0 * best.meanUs / deadline << " %"
                      << "  over " << best.overDeadline
                      << "  normalized " << normalized << nf << "\n";
            steadyJson << (firstSteady ? "" : ",\n") << "    \"" << sc.id << "\": {\"name\": \""
                       << jsonEscape(sc.name) << "\", \"kind\": \"" << sc.kind
                       << "\", \"sample_rate\": " << sc.sampleRate << ", \"deadline_us\": " << deadline
                       << ", \"mean_us\": " << best.meanUs << ", \"p99_us\": " << best.p99Us
                       << ", \"max_us\": " << best.maxUs << ", \"over_deadline\": " << best.overDeadline
                       << ", \"blocks\": " << static_cast<int>(input.size()) / kBlock
                       << ", \"normalized_mean\": " << normalized
                       << ", \"finite\": " << (finite ? "true" : "false") << "}";
            firstSteady = false;
        }
        std::cout.flush();
    }

    std::ofstream out(outPath);
    out << std::setprecision(6) << "{\n  \"config\": {\"block\": " << kBlock
        << ", \"seconds_per_run\": " << seconds
        << ", \"runs\": " << runs << ", \"event_spacing_s\": " << kEventSpacingSec
        << ", \"event_window_s\": " << kEventWindowSec << ", \"rates\": {" << ratesJson.str() << "}},\n"
        << "  \"calibration_ms\": " << calib << ",\n"
        << "  \"steady\": {\n" << steadyJson.str() << "\n  },\n"
        << "  \"events\": {\n" << eventsJson.str() << "\n  }\n}\n";
    return allFinite ? 0 : 1;
}
