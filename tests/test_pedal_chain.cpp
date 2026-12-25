// Pedal chain (issue #162): four pedal slots in series in front of the amp.
//
//  1. One pedal alone gives the same samples in every slot and position; empty and
//     switched-off true-bypass slots around it change nothing.
//  2. Output network of every pedal (pedals::OutputPort): its open-circuit voltage behind
//     pedals::SourcePort into a resistor equals the pedal's own solution with that load.
//  3. A fuzz follows its source: behind a buffered pedal, behind a switched-off buffered
//     pedal and straight at the guitar the small-signal level obeys the voltage divider of
//     source and input resistance.
//  4. High-impedance inputs load the pedal in front of them by their input resistance.
//  5. The order of the pedals is the signal order; the order index covers all 24.
//  6. Switching, bypassing and reordering leave no step in the output.
#include "dsp/circuits/PedalRig.h"
#include "dsp/circuits/RigManager.h"

#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace dsp::circuits;

namespace {

int g_failed = 0, g_passed = 0;
constexpr double kRate = 192000.0;
constexpr double kPi = 3.14159265358979323846;

void report(const std::string& name, bool ok, const std::string& msg = "") {
    (ok ? g_passed : g_failed)++;
    std::printf("  [%s] %s%s%s\n", ok ? "PASS" : "FAIL", name.c_str(), msg.empty() ? "" : " - ", msg.c_str());
}
std::string text(const char* format, auto... args) {
    char b[240];
    std::snprintf(b, sizeof b, format, args...);
    return b;
}

constexpr int kLastPedal = static_cast<int>(PedalType::PhotoVibe);
PedalType pedal(int i) { return static_cast<PedalType>(i); }

std::unique_ptr<PedalChain> makeChain() {
    auto c = std::make_unique<PedalChain>();
    c->prepare(kRate);
    c->prepareSmoothing(kRate / 4, 0.020);
    c->reset();
    return c;
}
void setSlot(PedalChain& c, int slot, PedalType t, float drive, float tone, float level) {
    c.setType(slot, t);
    c.setDrive(slot, drive);
    c.setTone(slot, tone);
    c.setLevel(slot, level);
}
float guitar(int i) {
    const double t = i / kRate;
    return static_cast<float>(0.05 * std::exp(-8.0 * std::fmod(t, 0.1)) *
                              (std::sin(2 * kPi * 110 * t) + 0.6 * std::sin(2 * kPi * 331 * t) + 0.3 * std::sin(2 * kPi * 1490 * t)));
}
/// Fundamental of the output for a sine input, after settling.
std::complex<double> response(const std::function<float(float)>& f, double hz, double amplitude) {
    const int settle = static_cast<int>(kRate * 0.15);
    const int n = static_cast<int>(std::lround(std::ceil(0.1 * hz) * kRate / hz));
    std::complex<double> sum = 0.0;
    for (int i = 0; i < settle + n; ++i) {
        const double phase = 2 * kPi * hz * i / kRate;
        const double y = f(static_cast<float>(amplitude * std::sin(phase)));
        if (i >= settle) sum += y * std::polar(1.0, -phase);
    }
    return sum * 2.0 / (n * amplitude);
}
double db(double ratio) { return 20.0 * std::log10(ratio); }

void testOnePedalInEverySlot() {
    int cases = 0, bad = 0;
    for (int p = 1; p <= kLastPedal; ++p) {
        PedalBoard alone;
        alone.prepare(kRate);
        alone.setTypeRaw(pedal(p));
        alone.applyDrive(0.6f); alone.applyTone(0.4f); alone.applyLevel(0.7f);
        alone.setLoad(1.0e6f, 68000.0f, 2.0e-10f);
        alone.reset();
        std::vector<float> ref(6000);
        for (int i = 0; i < 6000; ++i) ref[static_cast<size_t>(i)] = alone.processSample(guitar(i));
        for (int slot = 0; slot < PedalChain::kSlots; ++slot) {
            const auto c = makeChain();
            c->setAmpLoad(1.0e6f, 68000.0f, 2.0e-10f);
            setSlot(*c, slot, pedal(p), 0.6f, 0.4f, 0.7f);
            // A switched-off true-bypass pedal in another slot is a wire.
            c->setType((slot + 1) % 4, PedalType::SustainFuzz);
            c->setBypass((slot + 1) % 4, true);
            c->setOrder(slot * 7);
            c->reset();
            bool same = true;
            for (int i = 0; i < 6000; ++i) same &= c->processSample(guitar(i)) == ref[static_cast<size_t>(i)];
            ++cases;
            if (!same) ++bad;
        }
    }
    report("One pedal gives the same samples in every slot and position", bad == 0, text("%d cases, %d differ", cases, bad));

    const auto c = makeChain();
    bool same = true;
    for (int i = 0; i < 4; ++i) { c->setType(i, PedalType::GreenOD9); c->setBypass(i, true); }
    for (int i = 0; i < 2000; ++i) same &= c->processSample(guitar(i)) == guitar(i);
    report("With every pedal switched off the amp gets the guitar",
           same && !c->isActive() && c->getOutputImpedance() == PedalBoard::kGuitarSourceOhms);
}

void testOutputPorts() {
    for (int p = 1; p <= kLastPedal; ++p) {
        double worst = 0.0;
        for (const float level : {0.35f, 0.8f}) for (const float ohms : {5000.0f, 60000.0f}) {
            PedalBoard open, loaded;
            for (auto* b : {&open, &loaded}) {
                b->prepare(kRate);
                b->setTypeRaw(pedal(p));
                b->applyDrive(0.3f); b->applyTone(0.5f); b->applyLevel(level);
                b->setLoad(b == &open ? 1.0e9f : ohms, 0.0f, 0.0f);
                b->reset();
            }
            pedals::SourcePort port;
            port.set(open.getOutputPort(), kRate);
            // A pedal without its own load network: the resistor divider it documents.
            const double divider = PedalBoard::loadsItsOutput(pedal(p)) ? 1.0 : ohms / (ohms + static_cast<double>(loaded.getOutputImpedance()));
            double err = 0.0, ref = 0.0;
            for (int i = 0; i < 20000; ++i) {
                const float x = guitar(i) * 0.2f;
                const double i_in = port.effective(open.processSample(x)) / (port.r() + ohms);
                port.commit(i_in);
                const double want = divider * loaded.processSample(x);
                if (i > 2000) { err += (i_in * ohms - want) * (i_in * ohms - want); ref += want * want; }
            }
            worst = std::max(worst, std::sqrt(err / ref));
        }
        // Plus Dist: the diodes at the OUTPUT pot are taken as the source (documented), so its
        // loaded voltage is not a linear divider; only reported.
        const bool gated = pedal(p) != PedalType::PlusDist;
        // Photo Vibe: the current its mixer draws from the preamp also passes the collector of Q3 and
        // comes back through the moving phase stages. No fixed network has that part (documented).
        const double limit = pedal(p) == PedalType::PhotoVibe ? 0.005 : 0.002;
        report("Output network of pedal " + std::to_string(p) + (gated ? "" : " (reported only)"), !gated || worst < limit,
               text("deviation from the pedal's own loaded solution %.4f %%", 100.0 * worst));
    }
}

void testFuzzFollowsItsSource() {
    // The pedal in front is a known linear source: gain of the fuzz per volt at its open jack.
    struct Case { const char* name; double ohms; };
    for (const PedalType fuzz : {PedalType::RoundFuzzGe, PedalType::BritFuzzMk2, PedalType::TrebleBooster}) {
        auto gain = [fuzz](const pedals::OutputPort& source) {
            PedalBoard b;
            b.prepare(kRate);
            b.setTypeRaw(fuzz);
            b.applyDrive(0.5f); b.applyLevel(0.7f);
            b.setSource(&source);
            b.reset();
            return response([&b](float v) { return b.processSample(v); }, 1000.0, 2.0e-5);
        };
        const auto g1 = gain({1000.0, 0.0, 1.0e12}), g2 = gain({20000.0, 0.0, 1.0e12}), g3 = gain({60000.0, 0.0, 1.0e12});
        // g = G / (Zin + R): Zin from two sources predicts the third.
        const auto zIn = (20000.0 * g2 - 1000.0 * g1) / (g1 - g2);
        const auto predicted = g1 * (zIn + 1000.0) / (zIn + 60000.0);
        const double error = std::abs(g3 - predicted) / std::abs(predicted);
        report("Pedal " + std::to_string(static_cast<int>(fuzz)) + ": the source resistance divides with the input",
               error < 0.01 && zIn.real() > 500.0, text("input %.1f kohm, prediction for 60 k off by %.3f %%", std::abs(zIn) / 1000.0, 100.0 * error));

        // Behind a switched-off pedal: a buffer drives the fuzz, a true bypass leaves the guitar.
        auto chainGain = [fuzz](PedalType first) {
            const auto c = makeChain();
            c->setType(0, first);
            c->setBypass(0, true);
            setSlot(*c, 1, fuzz, 0.5f, 0.5f, 0.7f);
            c->setAmpLoad(1.0e6f, 34000.0f, 2.0e-10f);
            c->reset();
            return std::abs(response([&c](float v) { return c->processSample(v); }, 1000.0, 2.0e-5));
        };
        const double direct = chainGain(PedalType::None), wire = chainGain(PedalType::SustainFuzz), buffered = chainGain(PedalType::GreenOD9);
        const double guitarOhms = fuzz == PedalType::TrebleBooster ? 0.0 : 8200.0;
        const double expected = std::abs(zIn + guitarOhms) / std::abs(zIn + 470.0);
        report("Pedal " + std::to_string(static_cast<int>(fuzz)) + ": hotter behind a buffer than at the guitar, unchanged behind a true bypass",
               wire == direct && std::abs(db(buffered / direct) - db(expected)) < 0.1,
               text("buffer %+.2f dB, divider predicts %+.2f dB", db(buffered / direct), db(expected)));
    }
}

void testInputLoads() {
    // A volume pot (Round Fuzz at half volume, about 119 kohm) into each high-impedance input.
    for (int p = 1; p <= kLastPedal; ++p) {
        PedalBoard next;
        next.prepare(kRate);
        next.setTypeRaw(pedal(p));
        if (next.solvesItsSource()) continue;
        const auto load = next.getInputLoad();
        const auto c = makeChain();
        setSlot(*c, 0, PedalType::BritBluesOD, 0.2f, 0.5f, 0.6f);
        setSlot(*c, 1, pedal(p), 0.0f, 0.5f, 0.5f);
        c->reset();
        PedalBoard first, second;
        for (auto* b : {&first, &second}) b->prepare(kRate);
        first.setTypeRaw(PedalType::BritBluesOD);
        first.applyDrive(0.2f); first.applyTone(0.5f); first.applyLevel(0.6f);
        second.setTypeRaw(pedal(p));
        second.applyDrive(0.0f); second.applyTone(0.5f); second.applyLevel(0.5f);
        c->setAmpLoad(1.0e6f, 34000.0f, 2.0e-10f);
        first.reset(); second.reset();
        const double r = static_cast<double>(first.getOutputImpedance());
        const std::complex<double> y(1.0 / static_cast<double>(load.r), 2 * kPi * 1000.0 * static_cast<double>(load.c));
        const double expected = std::abs(1.0 / (1.0 + r * y));
        const double chain = std::abs(response([&c](float v) { return c->processSample(v); }, 1000.0, 1.0e-4));
        const double unloaded = std::abs(response([&](float v) { return second.processSample(first.processSample(v)); }, 1000.0, 1.0e-4));
        report("Input of pedal " + std::to_string(p) + " loads the pedal in front", std::abs(db(chain / unloaded) - db(expected)) < 0.05,
               text("%+.3f dB, divider %+.3f dB", db(chain / unloaded), db(expected)));
    }
}

void testOrder() {
    std::set<pedal_order::Order> orders;
    bool roundTrip = true;
    for (int i = 0; i < pedal_order::kCount; ++i) {
        orders.insert(pedal_order::fromIndex(i));
        roundTrip &= pedal_order::toIndex(pedal_order::fromIndex(i)) == i;
    }
    report("The order index covers every permutation once", orders.size() == 24 && roundTrip);
    report("Moving a pedal keeps the order of the others",
           pedal_order::moved({0, 1, 2, 3}, 0, 2) == pedal_order::Order{1, 2, 0, 3} && pedal_order::moved({0, 1, 2, 3}, 3, 1) == pedal_order::Order{0, 3, 1, 2});

    // Slots 0/1 swapped by the order = the pedals entered the other way round.
    const auto a = makeChain(), b = makeChain();
    setSlot(*a, 0, PedalType::GreenOD9, 0.6f, 0.5f, 0.6f);
    setSlot(*a, 1, PedalType::RoundFuzzGe, 0.6f, 0.5f, 0.6f);
    a->setOrder(pedal_order::toIndex({1, 0, 2, 3}));
    setSlot(*b, 0, PedalType::RoundFuzzGe, 0.6f, 0.5f, 0.6f);
    setSlot(*b, 1, PedalType::GreenOD9, 0.6f, 0.5f, 0.6f);
    const auto c = makeChain();
    setSlot(*c, 0, PedalType::GreenOD9, 0.6f, 0.5f, 0.6f);
    setSlot(*c, 1, PedalType::RoundFuzzGe, 0.6f, 0.5f, 0.6f);
    for (auto* x : {a.get(), b.get(), c.get()}) x->reset();
    bool same = true, differs = false;
    for (int i = 0; i < 20000; ++i) {
        const float ya = a->processSample(guitar(i)), yb = b->processSample(guitar(i)), yc = c->processSample(guitar(i));
        same &= ya == yb;
        differs |= std::abs(ya - yc) > 0.01f;
    }
    report("The order is the signal order", same && differs);
}

void testSwitchingLeavesNoStep() {
    const auto c = makeChain();
    setSlot(*c, 0, PedalType::GreenOD9, 0.7f, 0.5f, 0.9f);
    setSlot(*c, 1, PedalType::BlackOpDist, 0.5f, 0.5f, 0.8f);
    setSlot(*c, 2, PedalType::BritFuzzMk2, 0.5f, 0.5f, 0.8f);
    c->reset();
    float last = 0.0f, steady = 0.0f, atSwitch = 0.0f;
    int pos = 0;
    auto run = [&](int n, float& worst) {
        for (int i = 0; i < n; ++i, ++pos) {
            const float y = c->processSample(static_cast<float>(0.05 * std::sin(2 * kPi * 110.0 * pos / kRate)));
            worst = std::max(worst, std::abs(y - last));
            last = y;
        }
    };
    float warm = 0.0f;
    run(40000, warm);
    // The largest step between neighbouring samples in every wiring, away from the switches.
    int switches = 0;
    for (int k = 0; k < 60; ++k) {
        if (k % 3 == 0) c->setOrder((k * 5) % 24);
        else if (k % 3 == 1) c->setBypass(k % 4, !c->slot(k % 4).isBypassed());
        else c->setType(3, k % 2 == 0 ? PedalType::YellowAsymOD : PedalType::None);
        ++switches;
        run(1, atSwitch);
        run(3000 + 17 * k, steady);
    }
    report("Switching, bypassing and reordering leave no step", atSwitch <= steady,
           text("%d switches: largest step %.4f V, inside the signal %.4f V", switches, static_cast<double>(atSwitch), static_cast<double>(steady)));
}

void testRigAndPedalPluginUseTheChain() {
    // Three pedals in the pedal plugin and in front of the amp: finite, and different from one.
    auto rig = std::make_unique<RigManager>();
    rig->setRigPreset(RigPreset::Tweed59);
    rig->prepare(48000.0, 128);
    auto run = [&rig](bool all) {
        rig->setPedalType(PedalType::GreenOD9, 0);
        rig->setPedalType(all ? PedalType::BritBluesOD : PedalType::None, 1);
        rig->setPedalType(all ? PedalType::RoundFuzzGe : PedalType::None, 2);
        rig->reset();
        double e = 0.0;
        std::vector<float> y(128);
        for (int b = 0; b < 60; ++b) {
            for (int i = 0; i < 128; ++i) y[static_cast<size_t>(i)] = guitar(4 * (b * 128 + i));
            rig->processBlock(y.data(), y.size());
            for (const float v : y) e += static_cast<double>(v) * static_cast<double>(v);
        }
        return e;
    };
    const double one = run(false), three = run(true);
    report("The amp plays the chain", std::isfinite(three) && three > 0.0 && std::abs(three - one) > 0.01 * one);
}

} // namespace

int main() {
    std::printf("Pedal chain (issue #162)\n");
    testOnePedalInEverySlot();
    testOutputPorts();
    testFuzzFollowsItsSource();
    testInputLoads();
    testOrder();
    testSwitchingLeavesNoStep();
    testRigAndPedalPluginUseTheChain();
    std::printf("%d passed, %d failed\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
