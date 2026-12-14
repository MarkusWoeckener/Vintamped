// Solid State '85 1x10 (factory drawing "SCHEMATIC-SIDEKICK-25-REVERB", June 1985), issue #133.
//
// References, all independent of the processing path:
//  1. Preamp (input, IC1a with VOLUME / GAIN, IC2a EQ) against a separate small-signal AC
//     solve of the drawing's netlist (complex nodal analysis, ideal op-amps): O2 / input at
//     50 Hz .. 8 kHz for several pot settings within 0.5 dB.
//  2. Power amplifier: closed-loop gain 1 + R44 / R37 = 48 (33.6 dB) at 1 kHz within 0.3 dB;
//     C21 / R37 corner (34 Hz): gain at 34 Hz 3 dB +/- 1 dB below the 1 kHz gain.
//  3. Op-amp clipping: at full GAIN and VOLUME a 100 mV input drives IC1a into its
//     +/-13.5 V swing; the clipper node D stays below 0.9 V (two silicon diodes).
//  4. Supply: at idle the rails sit below the winding peak minus the diode (+/-27.4 V) by the
//     drop of the idle load (~80 mA: zener feeds, LED, output stage idle) through the source
//     resistance, at most 2 V, and symmetric within 0.3 V; they sag under full drive.
//  5. Output power into an 8-ohm resistor, 440 Hz, clean preamp: fundamental power at 5 % THD
//     between 22 and 28 W (rated 25 W; the source resistance of the supply is fitted to it).
//  6. Reverb: with REVERB up a tone burst leaves a tail at the speaker after the input stops;
//     with REVERB at zero or the pedal closed the wet return into R69 stays below 1 mV (the
//     return is measured directly, so the decay of the dry path's own resonators, e.g. the
//     31 Hz bass gyrator, does not count).
//  7. MASTER raises the level monotonically; PRESENCE raises 5 kHz relative to 500 Hz.
//  8. Rate independence: small-signal gain at 96 and 192 kHz within 0.2 dB.
//  9. GAIN law: GAIN is a reverse-audio 10k rheostat in series with R7 100 in the IC1a
//     feedback tap, so the stage gain (~ 1 + 20k / (100 + R9)) rises evenly in dB over the
//     rotation: every 10 % step adds between 1 and 5 dB (an audio track instead leaves the
//     first two thirds nearly dead and puts > 10 dB into the last step).
// 10. Reverb level: small signal, REVERB at 10 returns a tail within 3 dB of the dry level
//     (the fitted pan sensitivity, docs/solid-state-25-reference.md); REVERB 5 lies 3 to 15 dB
//     below that.
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "dsp/circuits/SolidState25Amplifier.h"
#include "dsp/circuits/pedals/PotTaper.h"

using dsp::circuits::SolidState25Amplifier;
using Amp = SolidState25Amplifier;

namespace {
int failures = 0;

void report(const std::string& name, bool ok, const std::string& detail) {
    std::printf("[%s] %s: %s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.c_str());
    if (!ok) ++failures;
}

std::string fmt(const char* f, double a, double b = 0.0, double c = 0.0, double d = 0.0) {
    char buf[256];
    std::snprintf(buf, sizeof buf, f, a, b, c, d);
    return buf;
}

struct Settings { double volume = 0.5, gain = 0.5, bass = 0.5, middle = 0.5, treble = 0.5,
                  presence = 0.5, master = 0.5, reverb = 0.0; bool pedal = true; };

std::unique_ptr<Amp> makeAmp(double rate, const Settings& s, double re = 8.0) {
    auto a = std::make_unique<Amp>();
    a->prepare(rate);
    a->setVolume(s.volume); a->setGain(s.gain); a->setBass(s.bass); a->setMiddle(s.middle);
    a->setTreble(s.treble); a->setPresence(s.presence); a->setMaster(s.master);
    a->setReverb(s.reverb); a->setReverbPedal(s.pedal); a->setSpeakerLoad(re, 0.0);
    for (int i = 0; i < static_cast<int>(0.1 * rate); ++i) (void)a->processSample(0.0f, 0.0f);
    return a;
}

/// Complex amplitude of @p probe relative to the input sine, after settling.
template <class Probe>
std::complex<double> response(Amp& a, double rate, double f, double amp, Probe probe) {
    const int settle = static_cast<int>(rate * 0.25), periods = std::max(4, static_cast<int>(f * 0.1));
    const int n = static_cast<int>(std::lround(periods * rate / f));
    for (int i = 0; i < settle; ++i) (void)a.processSample(static_cast<float>(amp * std::sin(2 * std::numbers::pi * f * i / rate)), 0.0f);
    std::complex<double> acc{};
    for (int i = settle; i < settle + n; ++i) {
        const double ph = 2 * std::numbers::pi * f * i / rate;
        (void)a.processSample(static_cast<float>(amp * std::sin(ph)), 0.0f);
        acc += probe() * std::complex<double>(std::sin(ph), std::cos(ph));
    }
    return acc * (2.0 / n) / amp;
}

// ---- Independent AC solve of the preamp netlist (ideal op-amps, MNA, complex) ----
std::complex<double> preampAc(double f, const Settings& s) {
    using C = std::complex<double>;
    using pedals_audio = double (*)(double);
    pedals_audio audio = dsp::circuits::pedals::taper::audio;
    // "RA" on the drawing: reverse audio, share from the knob-0 lug = 1 - audio(1 - x).
    auto rA = [&](double x) { return 1.0 - audio(1.0 - x); };
    enum { IN, N1, O1, T, A7, B9, L8, D6, E6, X, P2, M2, O2, WB, GB1, GB2, WM, GM1, GM2, WT, T20, J1, J2, NN };
    std::array<std::array<C, NN>, NN> G{};
    std::array<C, NN> b{};
    const C jw(0.0, 2 * std::numbers::pi * f);
    auto y = [&](int a, int c, C g) {
        if (a >= 0) G[a][a] += g;
        if (c >= 0) G[c][c] += g;
        if (a >= 0 && c >= 0) { G[a][c] -= g; G[c][a] -= g; }
    };
    auto r = [&](int a, int c, double R) { y(a, c, 1.0 / std::max(R, 1.0)); };
    auto cap = [&](int a, int c, double Cv) { y(a, c, jw * Cv); };
    r(IN, -1, 16.5e3); r(IN, -1, 470e3); cap(IN, -1, 10e-12); b[IN] = 1.0 / 16.5e3;
    cap(N1, O1, 33e-12); r(N1, T, 10e3); r(T, O1, 10e3); r(T, A7, 100); cap(A7, B9, 4.7e-6);
    r(B9, -1, 10e3 * (1.0 - rA(s.gain)));
    r(N1, D6, 3.3e3); cap(D6, L8, 10e-6);
    const double vol = rA(s.volume);
    r(L8, -1, 10e3 * (1.0 - vol)); r(X, -1, 10e3 * vol);
    cap(O1, E6, 10e-6); r(E6, X, 1e3); r(X, P2, 6.8e3);
    r(M2, O2, 6.8e3); cap(M2, O2, 1e-9);
    const double bb = rA(s.bass), tt = rA(s.treble), mm = s.middle;
    r(P2, WB, 50e3 * bb); r(WB, M2, 50e3 * (1 - bb));
    r(P2, WM, 50e3 * mm); r(WM, M2, 50e3 * (1 - mm));
    r(P2, WT, 50e3 * tt); r(WT, M2, 50e3 * (1 - tt));
    cap(WB, GB1, 10e-6); cap(GB1, GB2, 0.1e-6); r(GB2, -1, 27e3);
    G[GB1][GB1] += 1.0 / 1e3; G[GB1][GB2] -= 1.0 / 1e3;
    cap(WM, GM1, 0.15e-6); cap(GM1, GM2, 0.047e-6); r(GM2, -1, 33e3);
    G[GM1][GM1] += 1.0 / 1e3; G[GM1][GM2] -= 1.0 / 1e3;
    cap(WT, T20, 0.068e-6); r(T20, -1, 820);
    G[O1][J1] -= 1.0; G[J1][IN] += 1.0; G[J1][N1] -= 1.0;
    G[O2][J2] -= 1.0; G[J2][P2] += 1.0; G[J2][M2] -= 1.0;
    // Gaussian elimination
    for (int c = 0; c < NN; ++c) {
        int p = c;
        for (int rr = c + 1; rr < NN; ++rr) if (std::abs(G[rr][c]) > std::abs(G[p][c])) p = rr;
        std::swap(G[c], G[p]); std::swap(b[c], b[p]);
        for (int rr = 0; rr < NN; ++rr) {
            if (rr == c) continue;
            const C k = G[rr][c] / G[c][c];
            if (k == C{}) continue;
            for (int cc = c; cc < NN; ++cc) G[rr][cc] -= k * G[c][cc];
            b[rr] -= k * b[c];
        }
    }
    return b[O2] / G[O2][O2];
}

double db(double x) { return 20.0 * std::log10(std::max(x, 1e-30)); }

double thdAndPower(Amp& a, double rate, double f, double amp, double re, double& power) {
    const int settle = static_cast<int>(rate * 0.3);
    const int periods = static_cast<int>(f * 0.2);
    const int n = static_cast<int>(std::lround(periods * rate / f));
    for (int i = 0; i < settle; ++i) (void)a.processSample(static_cast<float>(amp * std::sin(2 * std::numbers::pi * f * i / rate)), 0.0f);
    std::complex<double> acc{};
    double sq = 0.0;
    for (int i = settle; i < settle + n; ++i) {
        const double ph = 2 * std::numbers::pi * f * i / rate;
        const double y = a.processSample(static_cast<float>(amp * std::sin(ph)), 0.0f);
        acc += y * std::complex<double>(std::sin(ph), std::cos(ph));
        sq += y * y;
    }
    const double fund = std::abs(acc) * 2.0 / n / std::numbers::sqrt2;
    const double rms = std::sqrt(sq / n);
    power = fund * fund / re;
    return std::sqrt(std::max(rms * rms - fund * fund, 0.0)) / fund;
}
} // namespace

int main() {
    constexpr double fs = 192000.0;

    // 1. Preamp against the AC netlist solve.
    {
        const Settings cases[] = {
            {0.5, 0.5, 0.5, 0.5, 0.5}, {1.0, 0.0, 0.5, 0.5, 0.5}, {0.3, 1.0, 0.5, 0.5, 0.5},
            {0.7, 0.3, 1.0, 0.0, 1.0}, {0.7, 0.3, 0.0, 1.0, 0.0}, {0.5, 0.6, 0.2, 0.8, 0.4}};
        double worst = 0.0;
        for (const auto& s : cases) {
            for (double f : {50.0, 150.0, 400.0, 1000.0, 3000.0, 8000.0}) {
                auto a = makeAmp(fs, s);
                const double g = std::abs(response(*a, fs, f, 1.0e-4, [&] { return a->preNode(Amp::A_O2); }));
                const double ref = std::abs(preampAc(f, s));
                worst = std::max(worst, std::abs(db(g) - db(ref)));
            }
        }
        report("preamp vs netlist AC solve", worst < 0.5, fmt("worst deviation %.3f dB over 6 settings x 6 frequencies", worst));
    }

    // 2. Power amplifier closed-loop gain.
    {
        Settings s; s.volume = 0.5; s.gain = 0.0; s.master = 1.0;
        auto a = makeAmp(fs, s);
        auto gainAt = [&](double f) {
            auto out = response(*a, fs, f, 1.0e-3, [&] { return a->getOutput(); });
            auto in = response(*a, fs, f, 1.0e-3, [&] { return a->getPowerAmpInput(); });
            return std::abs(out) / std::abs(in);
        };
        const double g1k = db(gainAt(1000.0)), g34 = db(gainAt(34.0));
        report("power amp gain 1 kHz", std::abs(g1k - db(48.0)) < 0.3, fmt("%.2f dB (drawing 1 + 47k/1k = %.2f dB)", g1k, db(48.0)));
        report("power amp C21 corner", std::abs((g1k - g34) - 3.0) < 1.0, fmt("34 Hz is %.2f dB below 1 kHz", g1k - g34));
    }

    // 3. Op-amp clipping.
    {
        Settings s; s.volume = 1.0; s.gain = 1.0;
        auto a = makeAmp(fs, s);
        double o1 = 0.0, d = 0.0;
        for (int i = 0; i < static_cast<int>(fs * 0.2); ++i) {
            (void)a->processSample(static_cast<float>(0.1 * std::sin(2 * std::numbers::pi * 220.0 * i / fs)), 0.0f);
            o1 = std::max(o1, std::abs(a->preNode(Amp::A_O1)));
            d = std::max(d, std::abs(a->getClipperVoltage()));
        }
        report("IC1a clips at its swing", std::abs(o1 - Amp::kSwing) < 0.01, fmt("peak %.3f V", o1));
        report("clipper diodes", d > 0.5 && d < 0.9, fmt("node D peak %.3f V", d));
    }

    // 4. Supply.
    {
        auto a = makeAmp(fs, Settings{});
        const auto& sp = a->getSupply();
        const double idle = sp.positiveRail(), idleNeg = sp.negativeRail();
        const double peak = sp.peakEmf() - sp.getParameters().diodeDrop;
        report("idle rails", idle < peak && idle > peak - 2.0 && std::abs(idle + idleNeg) < 0.3,
               fmt("+%.2f / %.2f V (winding peak less diode %.2f V)", idle, idleNeg, peak));
        Settings s; s.volume = 1.0; s.gain = 1.0; s.master = 1.0;
        auto b = makeAmp(fs, s);
        double low = 1e9;
        for (int i = 0; i < static_cast<int>(fs * 0.5); ++i) {
            (void)b->processSample(static_cast<float>(0.3 * std::sin(2 * std::numbers::pi * 110.0 * i / fs)), 0.0f);
            low = std::min(low, b->getSupply().positiveRail());
        }
        report("rails sag at full drive", low < idle - 2.0, fmt("positive rail down to %.2f V", low));
    }

    // 5. Output power at 5 % THD.
    {
        Settings s; s.volume = 1.0; s.gain = 0.0; s.master = 1.0;
        double lo = 0.005, hi = 1.0, power = 0.0;
        for (int it = 0; it < 22; ++it) {
            const double mid = std::sqrt(lo * hi);
            auto a = makeAmp(fs, s);
            double p = 0.0;
            if (thdAndPower(*a, fs, 440.0, mid, 8.0, p) > 0.05) hi = mid; else { lo = mid; power = p; }
        }
        report("output power at 5 % THD", power > 22.0 && power < 28.0, fmt("%.1f W into 8 ohm (rated 25 W)", power));
    }

    // 6. Reverb tail.
    {
        // Speaker tail peak and peak of the wet return (the R69 end of C38, which carries
        // only the reverb path) after the burst.
        struct Tail { double speaker, ret; };
        auto tail = [&](double reverb, bool pedal) {
            Settings s; s.reverb = reverb; s.pedal = pedal; s.volume = 0.3; s.gain = 0.0; s.master = 0.6; // clean
            auto a = makeAmp(fs, s);
            for (int i = 0; i < static_cast<int>(fs * 0.3); ++i)
                (void)a->processSample(static_cast<float>(0.1 * std::sin(2 * std::numbers::pi * 440.0 * i / fs)), 0.0f);
            Tail t{0.0, 0.0};
            for (int i = 0; i < static_cast<int>(fs * 0.4); ++i) {
                const double y = a->processSample(0.0f, 0.0f);
                if (i > static_cast<int>(fs * 0.05)) {
                    t.speaker = std::max(t.speaker, std::abs(y));
                    t.ret = std::max(t.ret, std::abs(a->getReturnVoltage()));
                }
            }
            return t;
        };
        const Tail on = tail(1.0, true), off = tail(0.0, true), pedal = tail(1.0, false);
        report("reverb tail", on.speaker > 0.05 && off.ret < 1e-3 && pedal.ret < 1e-3,
               fmt("speaker tail peak %.3f V on; wet return %.3f V on, %.2g V at REVERB 0, %.2g V with the pedal closed",
                   on.speaker, on.ret, off.ret, pedal.ret));
    }

    // 7. MASTER and PRESENCE.
    {
        double prev = -1e9; bool mono = true;
        for (double m : {0.1, 0.3, 0.5, 0.7, 0.9}) {
            Settings s; s.master = m; s.gain = 0.0;
            auto a = makeAmp(fs, s);
            const double g = db(std::abs(response(*a, fs, 1000.0, 1e-3, [&] { return a->getOutput(); })));
            mono = mono && g > prev + 1.0;
            prev = g;
        }
        report("MASTER raises the level", mono, fmt("level at 0.9: %.1f dB", prev));
        auto tilt = [&](double p) {
            Settings s; s.presence = p; s.gain = 0.0;
            auto a = makeAmp(fs, s);
            const double h = std::abs(response(*a, fs, 5000.0, 1e-3, [&] { return a->getPresenceOutput(); }));
            auto b = makeAmp(fs, s);
            const double l = std::abs(response(*b, fs, 500.0, 1e-3, [&] { return b->getPresenceOutput(); }));
            return db(h / l);
        };
        const double t0 = tilt(0.0), t1 = tilt(1.0);
        report("PRESENCE lifts the top", t1 - t0 > 6.0, fmt("5 kHz / 500 Hz: %.1f dB at 0, %.1f dB at 10", t0, t1));
    }

    // 8. Rate independence.
    {
        Settings s;
        auto a = makeAmp(fs, s);
        auto b = makeAmp(96000.0, s);
        const double ga = db(std::abs(response(*a, fs, 1000.0, 1e-3, [&] { return a->getOutput(); })));
        const double gb = db(std::abs(response(*b, 96000.0, 1000.0, 1e-3, [&] { return b->getOutput(); })));
        report("rate independence", std::abs(ga - gb) < 0.2, fmt("1 kHz gain %.2f dB at 192 kHz, %.2f dB at 96 kHz", ga, gb));
    }


    // 9. GAIN law.
    {
        std::vector<double> g;
        for (int k = 0; k <= 10; ++k) {
            Settings s; s.gain = 0.1 * k; s.volume = 0.5;
            auto a = makeAmp(fs, s);
            g.push_back(db(std::abs(response(*a, fs, 1000.0, 1e-4, [&] { return a->preNode(2); }))));
        }
        bool even = true; double lo = 1e9, hi = -1e9;
        for (int k = 1; k <= 10; ++k) {
            const double d = g[size_t(k)] - g[size_t(k - 1)];
            even = even && d > 1.0 && d < 5.0;
            lo = std::min(lo, d); hi = std::max(hi, d);
        }
        report("GAIN rises evenly", even, fmt("IC1a gain %.1f .. %.1f dB, 10 %% steps %.1f .. %.1f dB", g.front(), g.back(), lo, hi));
    }

    // 10. Reverb level against the dry signal.
    {
        auto level = [&](double reverb) {
            Settings s; s.reverb = reverb; s.gain = 0.0; s.volume = 0.3; s.master = 0.3;
            auto a = makeAmp(fs, s);
            const int burst = static_cast<int>(fs * 0.3);
            double dry = 0.0, wet = 0.0; int nd = 0, nw = 0;
            for (int i = 0; i < burst; ++i) {
                const double y = a->processSample(static_cast<float>(0.01 * std::sin(2 * std::numbers::pi * 440.0 * i / fs)), 0.0f);
                if (i > burst / 3) { dry += y * y; ++nd; }
            }
            for (int i = 0; i < static_cast<int>(fs * 0.5); ++i) {
                const double y = a->processSample(0.0f, 0.0f);
                if (i > static_cast<int>(fs * 0.05)) { wet += y * y; ++nw; }
            }
            return 10.0 * std::log10((wet / nw) / (dry / nd));
        };
        const double full = level(1.0), half = level(0.5);
        report("reverb level", std::abs(full) < 3.0 && full - half > 3.0 && full - half < 15.0,
               fmt("tail / dry: %.1f dB at REVERB 10, %.1f dB at 5", full, half));
    }

    std::printf("\n%s (%d failure%s)\n", failures == 0 ? "ALL PASS" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
