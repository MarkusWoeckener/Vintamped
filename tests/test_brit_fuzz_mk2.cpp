// Brit Fuzz MkII (#114): three-transistor germanium fuzz after the Sola Sound MkII (1966).
// Every gate compares against an independent derivation: KCL of the drawn netlist with its
// own Ebers-Moll evaluation, a complex nodal analysis of the linearised netlist, or the
// typical voltages of the vero-p2p MkII value table.
#include "dsp/circuits/pedals/BritFuzzMk2.h"
#include "dsp/circuits/pedals/PotTaper.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_failed = 0, g_passed = 0;
void report(const std::string& name, bool pass, const std::string& msg) {
    (pass ? g_passed : g_failed)++;
    std::cout << (pass ? "[PASS] " : "[FAIL] ") << name << "\n       " << msg << "\n";
}

using dsp::circuits::pedals::BritFuzzMk2;
using cd = std::complex<double>;
constexpr double kPi = std::numbers::pi;
constexpr double kFs = 192000.0;

// Independent germanium PNP (injection form, I_ES = I_CS = Is): terminal currents
// ib out of the base, ic out of the collector, ie into the emitter.
struct Pnp {
    double is, hfe, br = 0.25, icbo = 2.0e-6;
    void currents(double ve, double vb, double vc, double& ie, double& ic, double& ib) const {
        const double vt = 0.026 * 1.05;
        const double aF = hfe / (hfe + 1.0), aR = br / (br + 1.0); // alpha_R 0.2
        const double iF = is * (std::exp((ve - vb) / vt) - 1.0), iR = is * (std::exp((vc - vb) / vt) - 1.0);
        ie = iF - aR * iR;
        ic = aF * iF - iR + icbo;
        ib = ie - ic;
    }
};
const Pnp kQ1{2.0e-7, 70.0}, kQ2{2.0e-7, 70.0}, kQ3{3.0e-7, 100.0};

// DC point: KCL of the drawn netlist (capacitors open) and the typical MkII voltages.
void testOperatingPoint() {
    BritFuzzMk2 p;
    const auto x = p.getDCOperatingPoint();
    const double b1 = x[0], c1 = x[1], b2 = x[2], c2 = x[3], e3 = x[4], c3 = x[5];
    double ie1, ic1, ib1, ie2, ic2, ib2, ie3, ic3, ib3;
    kQ1.currents(0.0, b1, c1, ie1, ic1, ib1);
    kQ2.currents(0.0, b2, c2, ie2, ic2, ib2);
    kQ3.currents(e3, c2, c3, ie3, ic3, ib3);
    const std::array<double, 6> kcl{
        ib1 - b1 / 100e3,                          // B1: 100k to ground
        ic1 - (c1 + 9.0) / 10e3,                   // C1: 10k to -9 V
        ib2 + (e3 - b2) / 100e3,                   // B2: 100k from E3
        ic2 + ib3 - (c2 + 9.0) / 100e3,            // C2: 100k to -9 V, Q3 base
        (b2 - e3) / 100e3 - e3 / 1e3 - ie3,        // E3: ATTACK 1k to ground
        ic3 - (c3 + 9.0) / 8670.0};                // C3: 8k2 + 470 to -9 V
    double worst = 0.0;
    for (double r : kcl) worst = std::max(worst, std::abs(r));
    // vero-p2p table, typical (negative) voltages: Q1 C 8.5, Q2 C 0.13-0.32, Q3 C 7.5-8.5, Q3 E 0.1.
    const bool table = c1 < -8.0 && c1 > -9.0 && c2 < -0.10 && c2 > -0.35 && c3 < -7.5 && c3 > -8.6 &&
                       e3 < -0.05 && e3 > -0.15 && b1 < 0.0 && b1 > -0.3;
    std::ostringstream m;
    m << std::fixed << std::setprecision(4) << "B1 " << b1 << " C1 " << c1 << " B2 " << b2 << " C2 " << c2 << " E3 " << e3
      << " C3 " << c3 << " V; worst KCL residual " << std::scientific << worst << " A";
    report("Brit Fuzz MkII: DC point satisfies the netlist and the typical MkII voltages", worst < 1e-10 && table, m.str());
}

// Small-signal response vs a complex nodal analysis of the linearised netlist.
struct Netlist {
    // Nodes: 0 J, 1 B1, 2 C1, 3 B2, 4 C2, 5 E3, 6 W (ATTACK wiper), 7 C3, 8 T (tap), 9 P, 10 L (LEVEL wiper), 11 G (grid)
    static constexpr int N = 12;
    double attack, level, rLeak = 1e6, rStop = 34000.0, cIn = 200e-12;
    std::array<double, 6> op;

    cd response(double w) const {
        std::vector<std::vector<cd>> y(N, std::vector<cd>(N + 1, 0.0));
        const cd s(0.0, w);
        auto g = [&](int a, int b, cd v) {
            if (a >= 0) y[a][a] += v;
            if (b >= 0) y[b][b] += v;
            if (a >= 0 && b >= 0) { y[a][b] -= v; y[b][a] -= v; }
        };
        auto rs = [&](int a, int b, double r) { g(a, b, 1.0 / r); };
        auto cap = [&](int a, int b, double c) { g(a, b, s * c); };
        const double gs = 1.0 / 8200.0;
        y[0][0] += gs; y[0][N] = gs; // 1 V source through the declared 8.2k
        cap(0, -1, 0.01e-6); cap(0, 1, 5e-6); rs(1, -1, 100e3);
        rs(2, -1, 10e3); cap(2, 3, 0.1e-6);
        rs(4, -1, 100e3); rs(3, 5, 100e3);
        const double ra = attack * 1000.0, rsr = (1.0 - attack) * 1000.0;
        if (rsr > 1e-9) rs(5, 6, rsr); else rs(5, 6, 1e-6);
        if (ra > 1e-9) rs(6, -1, ra); else rs(6, -1, 1e-6);
        cap(6, -1, 5e-6);
        rs(7, 8, 8200.0); rs(8, -1, 470.0); cap(8, 9, 0.01e-6);
        const double r = dsp::circuits::pedals::taper::audio(level), R = 100e3;
        rs(9, 10, std::max((1.0 - r) * R, 1e-6)); rs(10, -1, std::max(r * R, 1e-6));
        rs(10, -1, rLeak); rs(10, 11, rStop); cap(11, -1, cIn);
        // Transistors: current leaving node k into the device, linearised by finite differences.
        auto stamp = [&](const Pnp& q, int e, int b, int c) {
            const int nodes[3] = {e, b, c};
            auto volt = [&](int n) { return n < 0 ? 0.0 : (n == 1 ? op[0] : n == 2 ? op[1] : n == 3 ? op[2] : n == 4 ? op[3] : n == 5 ? op[4] : op[5]); };
            for (int t = 0; t < 3; ++t) {
                if (nodes[t] < 0) continue;
                double v[3] = {volt(e), volt(b), volt(c)}, vp[3] = {v[0], v[1], v[2]};
                const double h = 1e-7;
                vp[t] += h;
                double ie, ic, ib, ie2, ic2, ib2;
                q.currents(v[0], v[1], v[2], ie, ic, ib);
                q.currents(vp[0], vp[1], vp[2], ie2, ic2, ib2);
                const double dLeave[3] = {(ie2 - ie) / h, -(ib2 - ib) / h, -(ic2 - ic) / h};
                for (int k = 0; k < 3; ++k)
                    if (nodes[k] >= 0) y[nodes[k]][nodes[t]] += dLeave[k];
            }
        };
        stamp(kQ1, -1, 1, 2);
        stamp(kQ2, -1, 3, 4);
        stamp(kQ3, 5, 4, 7);
        for (int c = 0; c < N; ++c) { // Gauss with pivoting
            int p = c;
            for (int r2 = c + 1; r2 < N; ++r2) if (std::abs(y[r2][c]) > std::abs(y[p][c])) p = r2;
            std::swap(y[c], y[p]);
            for (int r2 = c + 1; r2 < N; ++r2) {
                const cd m = y[r2][c] / y[c][c];
                for (int k = c; k <= N; ++k) y[r2][k] -= m * y[c][k];
            }
        }
        std::vector<cd> v(N);
        for (int r2 = N - 1; r2 >= 0; --r2) {
            cd acc = y[r2][N];
            for (int k = r2 + 1; k < N; ++k) acc -= y[r2][k] * v[k];
            v[r2] = acc / y[r2][r2];
        }
        const cd lp = 1.0 / (1.0 + s / (2.0 * kPi * 15000.0)); // declared 15 kHz lowpass after the tap
        return v[11] * lp;
    }
};

double measureGain(BritFuzzMk2& p, double freq, double amp, int n) {
    double sIn = 0, cIn = 0, sOut = 0, cOut = 0;
    for (int i = 0; i < n; ++i) {
        const double ph = 2.0 * kPi * freq * i / kFs;
        const float xf = static_cast<float>(amp * std::sin(ph));
        const double y = p.processSample(xf);
        if (i >= n - n / 3) {
            sIn += xf * std::sin(ph); cIn += xf * std::cos(ph);
            sOut += y * std::sin(ph); cOut += y * std::cos(ph);
        }
    }
    return std::hypot(sOut, cOut) / std::hypot(sIn, cIn);
}

void testSmallSignal() {
    double worst = 0.0;
    std::ostringstream m;
    m << std::fixed << std::setprecision(3);
    for (double attack : {0.0, 0.5, 1.0}) {
        for (double level : {1.0, 0.5}) {
            for (double f : {100.0, 400.0, 1000.0, 3000.0, 10000.0}) {
                BritFuzzMk2 p;
                p.prepare(kFs);
                p.setAttack(static_cast<float>(attack));
                p.setLevel(static_cast<float>(level));
                p.reset();
                const double g = measureGain(p, f, 2.0e-7, 288000);
                Netlist net{attack, level};
                net.op = p.getDCOperatingPoint();
                const double wa = 2.0 * kFs * std::tan(kPi * f / kFs); // bilinear warp
                const double ref = std::abs(net.response(wa));
                const double err = std::abs(20.0 * std::log10(g / ref));
                worst = std::max(worst, err);
                if (f == 1000.0) m << "A" << attack << "/L" << level << " 1k: " << 20.0 * std::log10(g) << " dB (ref " << 20.0 * std::log10(ref) << "); ";
            }
        }
    }
    m << "worst deviation " << worst << " dB";
    report("Brit Fuzz MkII: small-signal response matches the netlist", worst < 0.1, m.str());
}

// ATTACK raises the gain; LEVEL at zero is silent.
void testControls() {
    double prev = 0.0;
    bool rising = true;
    std::ostringstream m;
    m << std::fixed << std::setprecision(1);
    for (double a : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        BritFuzzMk2 p;
        p.prepare(kFs);
        p.setAttack(static_cast<float>(a));
        p.setLevel(1.0f);
        p.reset();
        const double g = 20.0 * std::log10(measureGain(p, 1000.0, 2.0e-7, 96000));
        rising = rising && g > prev;
        prev = g;
        m << g << " ";
    }
    BritFuzzMk2 q;
    q.prepare(kFs);
    q.setAttack(1.0f);
    q.setLevel(0.0f);
    q.reset();
    double peak = 0.0;
    for (int i = 0; i < 20000; ++i) peak = std::max(peak, double(std::abs(q.processSample(static_cast<float>(0.3 * std::sin(2.0 * kPi * 220.0 * i / kFs))))));
    m << "dB at 1 kHz over ATTACK 0..1; LEVEL 0 peak " << peak;
    report("Brit Fuzz MkII: ATTACK raises the gain, LEVEL 0 is silent", rising && peak == 0.0, m.str());
}

// Newton converges for hot inputs over the whole ATTACK range; output stays finite and bounded.
void testConvergence() {
    std::uint32_t failures = 0, retries = 0;
    double peak = 0.0;
    bool finite = true;
    long samples = 0;
    for (double a : {0.0, 0.5, 1.0}) {
        for (double amp : {0.01, 0.1, 0.5, 1.0, 2.0}) {
            for (double f : {100.0, 1000.0, 5000.0}) {
                BritFuzzMk2 p;
                p.prepare(kFs);
                p.setAttack(static_cast<float>(a));
                p.setLevel(1.0f);
                p.reset();
                for (int i = 0; i < 38400; ++i) {
                    const float y = p.processSample(static_cast<float>(amp * std::sin(2.0 * kPi * f * i / kFs)));
                    finite = finite && std::isfinite(y);
                    peak = std::max(peak, double(std::abs(y)));
                }
                samples += 38400;
                failures += p.getSolverFailures();
                retries += p.getSolverRetries();
            }
        }
    }
    std::ostringstream m;
    m << failures << " of " << samples << " solves unconverged (" << retries << " fallbacks), output peak " << peak << " V";
    // Peak bound: the 470 ohm tap can swing at most 9 V * 470 / 8670 = 0.49 V.
    report("Brit Fuzz MkII: Newton converges for 0.01-2 V at every ATTACK", failures == 0 && finite && peak < 0.5, m.str());
}

// Turning ATTACK while playing (no reset) ends in the same state as a fresh pedal at that setting.
void testAttackChangeWithoutReset() {
    double worstV = 0.0, worstDb = 0.0;
    std::ostringstream m;
    m << std::scientific << std::setprecision(2);
    for (double from : {0.5, 1.0, 0.0}) {
        for (double to : {0.0, 0.3, 1.0}) {
            if (from == to) continue;
            BritFuzzMk2 p;
            p.prepare(kFs);
            p.setLevel(1.0f);
            p.setAttack(static_cast<float>(from));
            p.reset();
            for (int i = 0; i < 19200; ++i) (void)p.processSample(static_cast<float>(0.2 * std::sin(2.0 * kPi * 220.0 * i / kFs)));
            p.setAttack(static_cast<float>(to));
            for (int i = 0; i < 576000; ++i) (void)p.processSample(0.0f); // 3 s of silence (input 5 uF settles)
            const auto x = p.getNodeVoltages(), dc = p.getDCOperatingPoint();
            for (int k = 0; k < 6; ++k) worstV = std::max(worstV, std::abs(x[k] - dc[k]));
            BritFuzzMk2 fresh;
            fresh.prepare(kFs);
            fresh.setLevel(1.0f);
            fresh.setAttack(static_cast<float>(to));
            fresh.reset();
            const double g = measureGain(p, 1000.0, 2.0e-7, 48000), gRef = measureGain(fresh, 1000.0, 2.0e-7, 48000);
            worstDb = std::max(worstDb, std::abs(20.0 * std::log10(g / gRef)));
        }
    }
    m << "worst node offset from the DC point " << worstV << " V, worst 1 kHz gain difference " << worstDb << " dB";
    report("Brit Fuzz MkII: ATTACK changes without reset settle to the fresh state", worstV < 1e-3 && worstDb < 0.05, m.str());
}

} // namespace

int main() {
    testOperatingPoint();
    testSmallSignal();
    testControls();
    testConvergence();
    testAttackChangeWithoutReset();
    std::cout << "\n" << g_passed << " passed, " << g_failed << " failed\n";
    return g_failed == 0 ? 0 : 1;
}
