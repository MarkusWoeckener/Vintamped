#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace dsp::circuits::pedals {

/**
 * @brief Sustain Fuzz: four-transistor fuzz after the Electro-Harmonix Big Muff Pi, in two
 * factory versions with the same circuit and different part values.
 *
 *  - Version '77 (default): the 1976-77 "V3" as drawn by ElectroSmash ("Big Muff Pi
 *    Analysis", schematic "Big Muff Pi Version3 Schematic").
 *  - Version '73: the 1973 "Ram's Head" (unit 73#18) as traced by Kit Rae
 *    (bigmuffpage.com, "Version 2 Big Muff - Ram's Head 73#18", FS36999 NPN transistors).
 *
 * Both drawings use the same designators. 9 V supply, all voltages to ground. Signal path:
 *
 *  1. Input booster Q4: R2 and C1 into the base, R14 base to ground, R9 || C10 collector
 *     to base, R13 collector to 9 V, R22 emitter to ground.
 *  2. C4 from the Q4 collector to the SUSTAIN pot (100k linear), the track's other end
 *     to ground through R23. Wiper -> C5 -> R19 into the first clipping stage.
 *  3. Clipping stage Q3: R20 base to ground, R17 || C12 collector to base, C6 in series
 *     with the anti-parallel pair D3/D4 (1N914) collector to base, R18 to 9 V, R21 emitter.
 *  4. C13 -> R12 into the second clipping stage Q2 (R16, R15 || C11, C7 + D1/D2, R11, R10).
 *  5. Tone: the Q2 collector feeds the low-pass R8 + C8 and the high-pass C9 + R5; the
 *     TONE pot (100k linear) sits between C9/R5 (CW, treble) and R8/C8 (CCW, bass), and
 *     its wiper goes through C3 to the output booster.
 *  6. Output booster Q1: R7 from 9 V and R3 to ground on the base, R6 collector, R4
 *     emitter, C2 to the VOLUME pot (100k linear), wiper to the jack.
 *
 * Values (ElectroSmash '77 / Kit Rae '73):
 *   R2 39k/33k, C1 1u/0.1u, R14 47k/100k, R9 470k, C10 470p, R13 10k/12k, R22 100,
 *   C4 1u/0.1u, R23 1k/820, C5 100n/150n, R19 10k/7.5k, R20 100k, R17 470k, C12 470p,
 *   C6 1u/0.1u, R18 10k/12k, R21 150/100, C13 100n, R12 10k/7.5k, R16 100k, R15 470k,
 *   C11 470p, C7 1u/0.1u, R11 10k/12k, R10 150/100, C9 4n, R5 22k/33k, R8 39k/33k,
 *   C8 10n, C3 100n, R7 430k/390k, R3 100k, R6 15k/12k, R4 3.3k, C2 100n.
 *
 * Solver: the whole circuit, including the amp's input network (grid leak, stopper and
 * C_in), is one linear network of resistors and trapezoidal capacitor companions with
 * ten nonlinear ports (V_BE and V_BC of the four transistors, the two diode pairs). The
 * linear part is reduced onto those ports once per pot move (nodal matrix inverted, the
 * port, capacitor and output maps kept), so each sample solves a 10-unknown Newton
 * problem with SPICE-style junction limiting, started from the linear extrapolation of the
 * last two solutions.
 *
 * Documented assumptions:
 *  - Transistors are Ebers-Moll (transport form), Is 10 fA, reverse beta 5. Forward
 *    beta is not on either drawing: 300 for the BC239 of the '77 (middle of the B group),
 *    200 for the FS36999 (2N5133 family, data-sheet range 60 .. 1000) of the '73.
 *  - 1N914 / 1N4148 data as the other pedals (Is 2.52 nA, n 1.752).
 *  - The input is an ideal voltage source into R2 (as for the other pedals).
 *  - The bypass switch, the LED and the supply filter carry no signal and are left out.
 */
class SustainFuzz {
public:
    enum class Version { V77 = 0, V73 = 1 };

    SustainFuzz() noexcept { prepare(48000.0); }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        rebuild(true);
    }

    void reset() noexcept { resetToDc(); }

    inline void setSustain(float v) noexcept { setPot(sustain_, v); }
    inline void setTone(float v) noexcept { setPot(tone_, v); }
    inline void setVolume(float v) noexcept { setPot(volume_, v); }

    /// Factory version; switching re-solves the operating point (like a power cycle).
    void setVersion(Version v) noexcept {
        if (v == version_) return;
        version_ = v;
        rebuild(true);
    }

    inline void setLoadParameters(float rLeak, float rStopper = 0.0f, float cIn = 0.0f) noexcept {
        const double leak = std::max(static_cast<double>(rLeak), 1000.0);
        const double stop = std::max(static_cast<double>(rStopper), 0.0);
        const double cin = std::max(static_cast<double>(cIn), 0.0);
        if (leak == rLeak_ && stop == rStopper_ && cin == cIn_) return; // called on every pot move
        rLeak_ = leak;
        rStopper_ = stop;
        cIn_ = cin;
        dirty_ = true;
    }

    [[nodiscard]] float getSustain() const noexcept { return sustain_; }
    [[nodiscard]] float getTone() const noexcept { return tone_; }
    [[nodiscard]] float getVolume() const noexcept { return volume_; }
    [[nodiscard]] Version getVersion() const noexcept { return version_; }

    /// Thevenin resistance at the jack: R6 + upper volume track against the lower track.
    [[nodiscard]] float getOutputImpedance() const noexcept {
        const Values& p = values();
        const double v = static_cast<double>(volume_);
        const double up = (1.0 - v) * kPot + p.R6;
        const double lo = std::max(v * kPot, 1.0);
        return static_cast<float>(up * lo / (up + lo));
    }

    /// DC operating point: node voltages of base, collector and emitter of Q4, Q3, Q2, Q1.
    [[nodiscard]] std::array<double, 12> getDcPoint() const noexcept { return dcPoint_; }
    /// Samples whose Newton solve did not reach the tolerance (diagnostic).
    [[nodiscard]] long long getFailedSolves() const noexcept { return failedSolves_; }
    /// Newton iterations of the last sample (diagnostic).
    [[nodiscard]] int getLastIterations() const noexcept { return lastIterations_; }

    // Part values of one factory version (ohms, farads); shared with the tests.
    struct Values {
        double R2, C1, R14, R9, C10, R13, R22;           // input booster
        double C4, R23, C5, R19;                          // sustain
        double R20, R17, C12, C6, R18, R21;               // clipping stage 1 (Q3)
        double C13, R12, R16, R15, C11, C7, R11, R10;     // clipping stage 2 (Q2)
        double C9, R5, R8, C8, C3;                        // tone
        double R7, R3, R6, R4, C2;                        // output booster
        double betaF;                                     // transistor forward beta
    };
    static constexpr Values kV77{39e3, 1e-6, 47e3, 470e3, 470e-12, 10e3, 100.0,
                                 1e-6, 1e3, 100e-9, 10e3,
                                 100e3, 470e3, 470e-12, 1e-6, 10e3, 150.0,
                                 100e-9, 10e3, 100e3, 470e3, 470e-12, 1e-6, 10e3, 150.0,
                                 4e-9, 22e3, 39e3, 10e-9, 100e-9,
                                 430e3, 100e3, 15e3, 3.3e3, 100e-9,
                                 300.0};
    static constexpr Values kV73{33e3, 0.1e-6, 100e3, 470e3, 470e-12, 12e3, 100.0,
                                 0.1e-6, 820.0, 150e-9, 7.5e3,
                                 100e3, 470e3, 470e-12, 0.1e-6, 12e3, 100.0,
                                 100e-9, 7.5e3, 100e3, 470e3, 470e-12, 0.1e-6, 12e3, 100.0,
                                 4e-9, 33e3, 33e3, 10e-9, 100e-9,
                                 390e3, 100e3, 12e3, 3.3e3, 100e-9,
                                 200.0};
    static constexpr double kPot = 100e3, kVcc = 9.0;
    static constexpr double kIsQ = 1.0e-14, kBetaR = 5.0, kVt = 0.02585;
    static constexpr double kIsD = 2.52e-9, kNd = 1.752;

    [[nodiscard]] const Values& values() const noexcept { return version_ == Version::V73 ? kV73 : kV77; }

    [[nodiscard]] inline float processSample(float vIn) noexcept {
        if (dirty_) [[unlikely]] rebuild(false);
        const double u = static_cast<double>(vIn);

        // Port voltages without the nonlinear currents.
        // (Matrices are stored column-major so these products vectorise without reductions.)
        std::array<double, kP> p0{};
        for (int i = 0; i < kP; ++i) p0[static_cast<size_t>(i)] = pIn_[i] * u + pCc_[i];
        for (int k = 0; k < kC; ++k) {
            const double hk = h_[static_cast<size_t>(k)];
            const double* col = &ph_[static_cast<size_t>(k * kP)];
            for (int i = 0; i < kP; ++i) p0[static_cast<size_t>(i)] += col[i] * hk;
        }

        // Warm start: linear extrapolation from the last two solutions.
        std::array<double, kP> guess;
        for (int i = 0; i < kP; ++i)
            guess[static_cast<size_t>(i)] = 2.0 * x_[static_cast<size_t>(i)] - xPrev_[static_cast<size_t>(i)];
        xPrev_ = x_;
        x_ = guess;
        if (!solvePorts(p0, x_, 60)) [[unlikely]] {
            x_ = xPrev_;
            if (!solvePorts(p0, x_, 200)) {
                ++failedSolves_;
                std::array<double, kP * 2> unused{};
                evalDevices(x_, cSol_, unused, false);
            }
        }
        // Device currents at the solution: the last Newton evaluation, carried over the final
        // (sub-microvolt) step with its own derivatives.
        const std::array<double, kP>& c = cSol_;

        // Output and capacitor updates with the old histories.
        double out = oIn_ * u + oCc_;
        for (int k = 0; k < kC; ++k) out += oh_[static_cast<size_t>(k)] * h_[static_cast<size_t>(k)];
        for (int j = 0; j < kP; ++j) out += oc_[static_cast<size_t>(j)] * c[static_cast<size_t>(j)];

        std::array<double, kC> vc{};
        for (int k = 0; k < kC; ++k) vc[static_cast<size_t>(k)] = cIn_v_[k] * u + cCc_[k];
        for (int m = 0; m < kC; ++m) {
            const double hm = h_[static_cast<size_t>(m)];
            const double* col = &ch_[static_cast<size_t>(m * kC)];
            for (int k = 0; k < kC; ++k) vc[static_cast<size_t>(k)] += col[k] * hm;
        }
        for (int j = 0; j < kP; ++j) {
            const double cj = c[static_cast<size_t>(j)];
            const double* col = &cc_[static_cast<size_t>(j * kC)];
            for (int k = 0; k < kC; ++k) vc[static_cast<size_t>(k)] += col[k] * cj;
        }
        for (int k = 0; k < kC; ++k)
            h_[static_cast<size_t>(k)] = 2.0 * gc_[static_cast<size_t>(k)] * vc[static_cast<size_t>(k)] - h_[static_cast<size_t>(k)];

        if (volume_ <= 1.0e-6f) [[unlikely]] return 0.0f;
        return static_cast<float>(out);
    }

    // Node indices (shared with the tests' netlist). kGnd = -1, kVccNode = -2.
    enum Node : int {
        nA = 0, nB4, nC4, nE4, nST, nSW, nSB, nX3, nB3, nC3, nE3, nD3, nX2, nB2, nC2, nE2, nD2,
        nTT, nTB, nTW, nB1, nC1, nE1, nVT, nJ, nG, kN
    };
    static constexpr int kGnd = -1, kVccNode = -2;
    static constexpr int kC = 14; // capacitors (13 in the pedal + the amp's C_in)
    static constexpr int kP = 10; // nonlinear ports
    static constexpr int kW = 12; // padded row length of the Newton system

private:
    static void setPotValue(float& target, float v, bool& dirty) noexcept {
        const float c = std::clamp(v, 0.0f, 1.0f);
        if (c == target) return;
        target = c;
        dirty = true;
    }
    inline void setPot(float& target, float v) noexcept { setPotValue(target, v, dirty_); }

    struct Net {
        std::array<double, kN * kN> g{};
        std::array<double, kN> sIn{}, sCc{};
        std::array<int, kC> ca{}, cb{};
        std::array<double, kC> gc{};
    };

    static void addG(Net& n, int a, int b, double g) noexcept {
        auto at = [&](int r, int c) -> double& { return n.g[static_cast<size_t>(r * kN + c)]; };
        if (b == kVccNode) {
            at(a, a) += g;
            n.sCc[static_cast<size_t>(a)] += g; // times Vcc
            return;
        }
        if (a >= 0) at(a, a) += g;
        if (b >= 0) at(b, b) += g;
        if (a >= 0 && b >= 0) { at(a, b) -= g; at(b, a) -= g; }
    }

    /// Nodal network of the linear part; capOpen = DC (capacitors removed).
    void buildNet(Net& n, bool capOpen) const noexcept {
        const Values& p = values();
        const double K = 2.0 * sampleRate_;
        const double s = static_cast<double>(sustain_), t = static_cast<double>(tone_);
        const double v = static_cast<double>(volume_);
        auto r = [](double ohms) { return 1.0 / std::max(ohms, 1.0); };
        for (int i = 0; i < kN; ++i) n.g[static_cast<size_t>(i * kN + i)] += 1.0e-12; // gmin

        // Input booster Q4.
        addG(n, nA, kGnd, 0.0);
        n.g[static_cast<size_t>(nA * kN + nA)] += r(p.R2);
        n.sIn[nA] += r(p.R2);
        addG(n, nB4, kGnd, r(p.R14));
        addG(n, nC4, nB4, r(p.R9));
        addG(n, nC4, kVccNode, r(p.R13));
        addG(n, nE4, kGnd, r(p.R22));
        // Sustain.
        addG(n, nST, nSW, r((1.0 - s) * kPot));
        addG(n, nSW, nSB, r(s * kPot));
        addG(n, nSB, kGnd, r(p.R23));
        addG(n, nX3, nB3, r(p.R19));
        // Clipping stage Q3.
        addG(n, nB3, kGnd, r(p.R20));
        addG(n, nC3, nB3, r(p.R17));
        addG(n, nC3, kVccNode, r(p.R18));
        addG(n, nE3, kGnd, r(p.R21));
        addG(n, nX2, nB2, r(p.R12));
        // Clipping stage Q2.
        addG(n, nB2, kGnd, r(p.R16));
        addG(n, nC2, nB2, r(p.R15));
        addG(n, nC2, kVccNode, r(p.R11));
        addG(n, nE2, kGnd, r(p.R10));
        // Tone.
        addG(n, nTT, kGnd, r(p.R5));
        addG(n, nC2, nTB, r(p.R8));
        addG(n, nTT, nTW, r((1.0 - t) * kPot));
        addG(n, nTW, nTB, r(t * kPot));
        // Output booster Q1.
        addG(n, nB1, kVccNode, r(p.R7));
        addG(n, nB1, kGnd, r(p.R3));
        addG(n, nC1, kVccNode, r(p.R6));
        addG(n, nE1, kGnd, r(p.R4));
        // Volume, jack, amp input network.
        addG(n, nVT, nJ, r((1.0 - v) * kPot));
        addG(n, nJ, kGnd, r(v * kPot));
        addG(n, nJ, kGnd, r(rLeak_));
        addG(n, nJ, nG, r(rStopper_));

        // Capacitors.
        const std::array<std::array<int, 2>, kC> nodes{{{nA, nB4}, {nC4, nB4}, {nC4, nST}, {nSW, nX3},
                                                        {nC3, nB3}, {nB3, nD3}, {nC3, nX2}, {nC2, nB2},
                                                        {nB2, nD2}, {nC2, nTT}, {nTB, kGnd}, {nTW, nB1},
                                                        {nC1, nVT}, {nG, kGnd}}};
        const std::array<double, kC> caps{p.C1, p.C10, p.C4, p.C5, p.C12, p.C6, p.C13, p.C11,
                                          p.C7, p.C9, p.C8, p.C3, p.C2, cIn_};
        for (int k = 0; k < kC; ++k) {
            n.ca[static_cast<size_t>(k)] = nodes[static_cast<size_t>(k)][0];
            n.cb[static_cast<size_t>(k)] = nodes[static_cast<size_t>(k)][1];
            const double gc = capOpen ? 0.0 : K * caps[static_cast<size_t>(k)];
            n.gc[static_cast<size_t>(k)] = gc;
            addG(n, n.ca[static_cast<size_t>(k)], n.cb[static_cast<size_t>(k)], gc);
        }
    }

    // Port definitions: BJT q has ports 2q (V_BE) and 2q+1 (V_BC), currents I_B and I_C.
    // Diode pair d has port 8+d (anode side - cathode side), current from anode to cathode.
    static constexpr std::array<std::array<int, 3>, 4> kBjt{{{nB4, nC4, nE4}, {nB3, nC3, nE3},
                                                             {nB2, nC2, nE2}, {nB1, nC1, nE1}}};
    static constexpr std::array<std::array<int, 2>, 2> kDiode{{{nD3, nC3}, {nD2, nC2}}};

    /// Injection of port current j into the node vector (adds coef * column j to col).
    static void injection(int j, std::array<double, kN>& col) noexcept {
        col.fill(0.0);
        if (j < 8) {
            const auto& q = kBjt[static_cast<size_t>(j / 2)];
            const int into = (j % 2 == 0) ? q[0] : q[1];
            col[static_cast<size_t>(into)] -= 1.0;
            col[static_cast<size_t>(q[2])] += 1.0;
        } else {
            const auto& d = kDiode[static_cast<size_t>(j - 8)];
            col[static_cast<size_t>(d[0])] -= 1.0;
            col[static_cast<size_t>(d[1])] += 1.0;
        }
    }
    /// Port voltage j from node voltages.
    static double portOf(int j, const double* v) noexcept {
        if (j < 8) {
            const auto& q = kBjt[static_cast<size_t>(j / 2)];
            return v[q[0]] - ((j % 2 == 0) ? v[q[2]] : v[q[1]]);
        }
        const auto& d = kDiode[static_cast<size_t>(j - 8)];
        return v[d[0]] - v[d[1]];
    }

    /// Gauss-Jordan inverse with partial pivoting (in place on a copy).
    template <int M>
    static void invert(std::array<double, M * M> a, std::array<double, M * M>& r) noexcept {
        r.fill(0.0);
        for (int i = 0; i < M; ++i) r[static_cast<size_t>(i * M + i)] = 1.0;
        for (int c = 0; c < M; ++c) {
            int piv = c;
            for (int k = c + 1; k < M; ++k)
                if (std::abs(a[static_cast<size_t>(k * M + c)]) > std::abs(a[static_cast<size_t>(piv * M + c)])) piv = k;
            if (piv != c)
                for (int k = 0; k < M; ++k) {
                    std::swap(a[static_cast<size_t>(c * M + k)], a[static_cast<size_t>(piv * M + k)]);
                    std::swap(r[static_cast<size_t>(c * M + k)], r[static_cast<size_t>(piv * M + k)]);
                }
            const double inv = 1.0 / a[static_cast<size_t>(c * M + c)];
            for (int k = 0; k < M; ++k) {
                a[static_cast<size_t>(c * M + k)] *= inv;
                r[static_cast<size_t>(c * M + k)] *= inv;
            }
            for (int rr = 0; rr < M; ++rr) {
                if (rr == c) continue;
                const double f = a[static_cast<size_t>(rr * M + c)];
                if (f == 0.0) continue;
                for (int k = 0; k < M; ++k) {
                    a[static_cast<size_t>(rr * M + k)] -= f * a[static_cast<size_t>(c * M + k)];
                    r[static_cast<size_t>(rr * M + k)] -= f * r[static_cast<size_t>(c * M + k)];
                }
            }
        }
    }

    /// Reduced maps of one network: node responses to input, Vcc, histories and port currents.
    struct Reduced {
        std::array<double, kN> zIn{}, zCc{};
        std::array<double, kN * kC> zH{};
        std::array<double, kN * kP> zQ{};
    };
    static void reduce(const Net& n, Reduced& out) noexcept {
        std::array<double, kN * kN> z{};
        invert<kN>(n.g, z);
        auto Z = [&](int r, int c) { return z[static_cast<size_t>(r * kN + c)]; };
        for (int r = 0; r < kN; ++r) {
            double si = 0.0, sc = 0.0;
            for (int c = 0; c < kN; ++c) {
                si += Z(r, c) * n.sIn[static_cast<size_t>(c)];
                sc += Z(r, c) * n.sCc[static_cast<size_t>(c)];
            }
            out.zIn[static_cast<size_t>(r)] = si;
            out.zCc[static_cast<size_t>(r)] = sc * kVcc;
            for (int k = 0; k < kC; ++k) { // history source: +h into a, -h into b
                const int a = n.ca[static_cast<size_t>(k)], b = n.cb[static_cast<size_t>(k)];
                out.zH[static_cast<size_t>(r * kC + k)] = (a >= 0 ? Z(r, a) : 0.0) - (b >= 0 ? Z(r, b) : 0.0);
            }
            std::array<double, kN> col{};
            for (int j = 0; j < kP; ++j) {
                injection(j, col);
                double s = 0.0;
                for (int c = 0; c < kN; ++c) s += Z(r, c) * col[static_cast<size_t>(c)];
                out.zQ[static_cast<size_t>(r * kP + j)] = s;
            }
        }
    }

    /// Rebuild the per-sample maps after a pot, load or version change.
    void rebuild(bool resolveDc) noexcept {
        dirty_ = false;
        Net net;
        buildNet(net, false);
        Reduced red;
        reduce(net, red);
        std::array<double, kN> col{};
        for (int k = 0; k < kC; ++k) gc_[static_cast<size_t>(k)] = net.gc[static_cast<size_t>(k)];
        // Port maps.
        for (int i = 0; i < kP; ++i) {
            double vIn[kN], vCc[kN];
            for (int r = 0; r < kN; ++r) { vIn[r] = red.zIn[static_cast<size_t>(r)]; vCc[r] = red.zCc[static_cast<size_t>(r)]; }
            pIn_[i] = portOf(i, vIn);
            pCc_[i] = portOf(i, vCc);
            double tmp[kN];
            for (int k = 0; k < kC; ++k) {
                for (int r = 0; r < kN; ++r) tmp[r] = red.zH[static_cast<size_t>(r * kC + k)];
                ph_[static_cast<size_t>(k * kP + i)] = portOf(i, tmp);
            }
            for (int j = 0; j < kP; ++j) {
                for (int r = 0; r < kN; ++r) tmp[r] = red.zQ[static_cast<size_t>(r * kP + j)];
                kk_[static_cast<size_t>(j * kP + i)] = portOf(i, tmp);
            }
        }
        // Capacitor voltage maps.
        auto diff = [&](int a, int b, auto&& f) { return (a >= 0 ? f(a) : 0.0) - (b >= 0 ? f(b) : 0.0); };
        for (int k = 0; k < kC; ++k) {
            const int a = net.ca[static_cast<size_t>(k)], b = net.cb[static_cast<size_t>(k)];
            cIn_v_[k] = diff(a, b, [&](int r) { return red.zIn[static_cast<size_t>(r)]; });
            cCc_[k] = diff(a, b, [&](int r) { return red.zCc[static_cast<size_t>(r)]; });
            for (int m = 0; m < kC; ++m)
                ch_[static_cast<size_t>(m * kC + k)] = diff(a, b, [&](int r) { return red.zH[static_cast<size_t>(r * kC + m)]; });
            for (int j = 0; j < kP; ++j)
                cc_[static_cast<size_t>(j * kC + k)] = diff(a, b, [&](int r) { return red.zQ[static_cast<size_t>(r * kP + j)]; });
        }
        // Output: grid node when the amp has an input capacitance, else the jack.
        const int o = cIn_ >= 1.0e-13 ? nG : nJ;
        oIn_ = red.zIn[static_cast<size_t>(o)];
        oCc_ = red.zCc[static_cast<size_t>(o)];
        for (int k = 0; k < kC; ++k) oh_[static_cast<size_t>(k)] = red.zH[static_cast<size_t>(o * kC + k)];
        for (int j = 0; j < kP; ++j) oc_[static_cast<size_t>(j)] = red.zQ[static_cast<size_t>(o * kP + j)];
        (void)col;
        if (resolveDc) resetToDc();
    }

    /// DC operating point (capacitors open), then capacitor histories for zero current.
    void resetToDc() noexcept {
        Net net;
        buildNet(net, true);
        Reduced red;
        reduce(net, red);
        std::array<double, kP> p0{};
        std::array<double, kP * kP> k0{};
        for (int i = 0; i < kP; ++i) {
            double vCc[kN], tmp[kN];
            for (int r = 0; r < kN; ++r) vCc[r] = red.zCc[static_cast<size_t>(r)];
            p0[static_cast<size_t>(i)] = portOf(i, vCc);
            for (int j = 0; j < kP; ++j) {
                for (int r = 0; r < kN; ++r) tmp[r] = red.zQ[static_cast<size_t>(r * kP + j)];
                k0[static_cast<size_t>(j * kP + i)] = portOf(i, tmp);
            }
        }
        std::array<double, kP> x{};
        for (int q = 0; q < 4; ++q) { x[static_cast<size_t>(2 * q)] = 0.6; x[static_cast<size_t>(2 * q + 1)] = -3.0; }
        const auto saved = kk_;
        kk_ = k0;
        (void)solvePorts(p0, x, 400);
        kk_ = saved;
        std::array<double, kP> c{};
        std::array<double, kP * 2> dummy{};
        evalDevices(x, c, dummy, false);
        std::array<double, kN> v{};
        for (int r = 0; r < kN; ++r) {
            double s = red.zCc[static_cast<size_t>(r)];
            for (int j = 0; j < kP; ++j) s += red.zQ[static_cast<size_t>(r * kP + j)] * c[static_cast<size_t>(j)];
            v[static_cast<size_t>(r)] = s;
        }
        // Transient histories: i = gc * v - h = 0.
        Net tnet;
        buildNet(tnet, false);
        for (int k = 0; k < kC; ++k) {
            const int a = tnet.ca[static_cast<size_t>(k)], b = tnet.cb[static_cast<size_t>(k)];
            const double vk = (a >= 0 ? v[static_cast<size_t>(a)] : 0.0) - (b >= 0 ? v[static_cast<size_t>(b)] : 0.0);
            h_[static_cast<size_t>(k)] = tnet.gc[static_cast<size_t>(k)] * vk;
        }
        x_ = x;
        cSol_ = c;
        xPrev_ = x;
        for (int q = 0; q < 4; ++q)
            for (int t = 0; t < 3; ++t)
                dcPoint_[static_cast<size_t>(q * 3 + t)] = v[static_cast<size_t>(kBjt[static_cast<size_t>(q)][static_cast<size_t>(t)])];
    }

    /// Device currents (and their 2x2 / 1x1 derivative blocks) at the port voltages x.
    void evalDevices(const std::array<double, kP>& x, std::array<double, kP>& c,
                     std::array<double, kP * 2>& d, bool withDerivs) const noexcept {
        const double betaF = values().betaF;
        const double kr = 1.0 + 1.0 / kBetaR;
        // Junction exponentials below -0.4 V (BJT) / -0.6 V (diode) are under 2e-7 / 2e-6 and
        // are taken as zero (current error below 1e-20 A / 5e-15 A).
        constexpr double invVt = 1.0 / kVt;
        for (int q = 0; q < 4; ++q) {
            const double vbe = std::min(x[static_cast<size_t>(2 * q)], 1.5);
            const double vbc = std::min(x[static_cast<size_t>(2 * q + 1)], 1.5);
            const double eF = vbe > -0.4 ? std::exp(vbe * invVt) : 0.0;
            const double eR = vbc > -0.4 ? std::exp(vbc * invVt) : 0.0;
            const double iF = kIsQ * (eF - 1.0), iR = kIsQ * (eR - 1.0);
            c[static_cast<size_t>(2 * q)] = iF / betaF + iR / kBetaR;   // I_B
            c[static_cast<size_t>(2 * q + 1)] = iF - iR * kr;           // I_C
            if (withDerivs) {
                const double gF = kIsQ * eF * invVt, gR = kIsQ * eR * invVt;
                // d[2*row + col]: rows I_B, I_C; cols V_BE, V_BC
                d[static_cast<size_t>(4 * q + 0)] = gF / betaF;
                d[static_cast<size_t>(4 * q + 1)] = gR / kBetaR;
                d[static_cast<size_t>(4 * q + 2)] = gF;
                d[static_cast<size_t>(4 * q + 3)] = -gR * kr;
            }
        }
        constexpr double invNvt = 1.0 / (kNd * kVt);
        for (int k = 0; k < 2; ++k) {
            const double vd = std::clamp(x[static_cast<size_t>(8 + k)], -1.5, 1.5);
            const double ep = vd > -0.6 ? std::exp(vd * invNvt) : 0.0;
            const double em = vd < 0.6 ? std::exp(-vd * invNvt) : 0.0;
            c[static_cast<size_t>(8 + k)] = kIsD * (ep - em);
            if (withDerivs) d[static_cast<size_t>(16 + k)] = kIsD * (ep + em) * invNvt;
        }
    }

    /// SPICE pnjlim: limits the growth of a forward-biased junction voltage.
    static double limitJunction(double vNew, double vOld, double vt, double vCrit) noexcept {
        if (vNew > vCrit && std::abs(vNew - vOld) > 2.0 * vt) {
            if (vOld > 0.0) {
                const double arg = 1.0 + (vNew - vOld) / vt;
                return arg > 0.0 ? vOld + vt * std::log(arg) : vCrit;
            }
            return vt * std::log(vNew / vt);
        }
        return vNew;
    }

    /// Newton on x = p0 + K c(x) with SPICE junction limiting; true on convergence.
    bool solvePorts(const std::array<double, kP>& p0, std::array<double, kP>& x, int maxIt) noexcept {
        const double vCritQ = kVt * std::log(kVt / (std::sqrt(2.0) * kIsQ));
        const double nvt = kNd * kVt;
        const double vCritD = nvt * std::log(nvt / (std::sqrt(2.0) * kIsD));
        std::array<double, kP> c{};
        std::array<double, kP * 2> d{};
        alignas(32) double kd[kP][kP]; // kd[a][i]: column act[a] of K dc/dx
        double m[kP][kP];              // LU of the reduced Jacobian
        std::array<int, kP> luAct{};
        int luNa = -1;
        bool haveLu = false;
        double lastStep = 1.0e300;
        for (int it = 0; it < maxIt; ++it) {
            evalDevices(x, c, d, true);
            // Residual F = x - p0 - K c; K stored column-major: K(i, j) = kk_[j * kP + i].
            std::array<double, kP> f{};
            for (int i = 0; i < kP; ++i) f[static_cast<size_t>(i)] = x[static_cast<size_t>(i)] - p0[static_cast<size_t>(i)];
            for (int j = 0; j < kP; ++j) {
                const double cj = c[static_cast<size_t>(j)];
                const double* col = &kk_[static_cast<size_t>(j * kP)];
                for (int i = 0; i < kP; ++i) f[static_cast<size_t>(i)] -= col[i] * cj;
            }
            // dc/dx per port column (block diagonal): rows I_B / I_C of the same transistor.
            // A blocked junction (exponential taken as zero) has a zero column, so its row of
            // J = I - K dc/dx is the unit row: the system splits exactly into the conducting
            // ports (solved by elimination) and the blocked ones (back-substituted).
            std::array<int, kP> act{};
            int na = 0;
            for (int q = 0; q < 4; ++q) {
                if (d[static_cast<size_t>(4 * q + 0)] != 0.0) act[static_cast<size_t>(na++)] = 2 * q;
                if (d[static_cast<size_t>(4 * q + 1)] != 0.0) act[static_cast<size_t>(na++)] = 2 * q + 1;
            }
            if (d[16] != 0.0) act[static_cast<size_t>(na++)] = 8;
            if (d[17] != 0.0) act[static_cast<size_t>(na++)] = 9;
            // (K dc/dx)(i, j) for conducting column j: K(i, row I_B) * d(I_B)/dx_j + K(i, row I_C) * d(I_C)/dx_j.
            auto kdCol = [&](int j, double* out) noexcept {
                if (j < 8) {
                    const int q = j / 2, col = j % 2;
                    const double db = d[static_cast<size_t>(4 * q + col)], dcc = d[static_cast<size_t>(4 * q + 2 + col)];
                    const double* kb = &kk_[static_cast<size_t>((2 * q) * kP)];
                    const double* kc = &kk_[static_cast<size_t>((2 * q + 1) * kP)];
                    for (int i = 0; i < kP; ++i) out[i] = kb[i] * db + kc[i] * dcc;
                } else {
                    const double dd = d[static_cast<size_t>(8 + j)];
                    const double* kj = &kk_[static_cast<size_t>(j * kP)];
                    for (int i = 0; i < kP; ++i) out[i] = kj[i] * dd;
                }
            };
            // Once the steps are small (below 0.1 mV), the factored Jacobian of the previous
            // iteration is reused (chord step): it changes by O(step) only, so the iteration
            // still contracts by about four orders of magnitude per step.
            const bool reuse = haveLu && na == luNa && act == luAct && lastStep < 1.0e-4;
            if (!reuse) {
                for (int a = 0; a < na; ++a) kdCol(act[static_cast<size_t>(a)], kd[a]);
                for (int r = 0; r < na; ++r) {
                    const int i = act[static_cast<size_t>(r)];
                    for (int a = 0; a < na; ++a) m[r][a] = (r == a ? 1.0 : 0.0) - kd[a][i];
                }
                // Elimination without pivoting: J has a dominant diagonal (each port's own
                // device current lowers its own voltage), so no row swaps are needed. The
                // multipliers are kept below the diagonal for the chord steps.
                for (int col = 0; col < na; ++col) {
                    const double inv = 1.0 / m[col][col];
                    for (int r = col + 1; r < na; ++r) {
                        const double fct = m[r][col] * inv;
                        for (int k = col + 1; k < na; ++k) m[r][k] -= fct * m[col][k];
                        m[r][col] = fct;
                    }
                }
                haveLu = true;
                luNa = na;
                luAct = act;
            }
            // Reduced system on the conducting ports: J_aa dx_a = F_a.
            double dxa[kP];
            for (int r = 0; r < na; ++r) {
                double sum = f[static_cast<size_t>(act[static_cast<size_t>(r)])];
                for (int k = 0; k < r; ++k) sum -= m[r][k] * dxa[k];
                dxa[r] = sum;
            }
            for (int r = na - 1; r >= 0; --r) {
                double sum = dxa[r];
                for (int k = r + 1; k < na; ++k) sum -= m[r][k] * dxa[k];
                dxa[r] = sum / m[r][r];
            }
            // Blocked ports: dx_i = F_i + sum_a (K dc/dx)(i, a) dx_a.
            std::array<double, kP> dx = f;
            for (int a = 0; a < na; ++a) {
                const double da = dxa[a];
                for (int i = 0; i < kP; ++i) dx[static_cast<size_t>(i)] += kd[a][i] * da;
            }
            for (int a = 0; a < na; ++a) dx[static_cast<size_t>(act[static_cast<size_t>(a)])] = dxa[a];

            double step = 0.0;
            std::array<double, kP> moved{};
            for (int i = 0; i < kP; ++i) {
                const double old = x[static_cast<size_t>(i)];
                double nw = old - dx[static_cast<size_t>(i)];
                if (i < 8) {
                    nw = limitJunction(nw, old, kVt, vCritQ);
                } else { // symmetric pair: limit both polarities
                    nw = nw >= 0.0 ? limitJunction(nw, old, nvt, vCritD) : -limitJunction(-nw, -old, nvt, vCritD);
                }
                step = std::max(step, std::abs(nw - old));
                moved[static_cast<size_t>(i)] = nw - old;
                x[static_cast<size_t>(i)] = nw;
            }
            lastIterations_ = it + 1;
            lastStep = step;
            // Converged when the step is below 1 uV: Newton converges quadratically, so the
            // error left after that step is of order 1e-10 V.
            if (step < 1.0e-6) {
                for (int q = 0; q < 4; ++q) {
                    const double mb = moved[static_cast<size_t>(2 * q)], mc = moved[static_cast<size_t>(2 * q + 1)];
                    cSol_[static_cast<size_t>(2 * q)] = c[static_cast<size_t>(2 * q)] + d[static_cast<size_t>(4 * q)] * mb + d[static_cast<size_t>(4 * q + 1)] * mc;
                    cSol_[static_cast<size_t>(2 * q + 1)] = c[static_cast<size_t>(2 * q + 1)] + d[static_cast<size_t>(4 * q + 2)] * mb + d[static_cast<size_t>(4 * q + 3)] * mc;
                }
                cSol_[8] = c[8] + d[16] * moved[8];
                cSol_[9] = c[9] + d[17] * moved[9];
                return true;
            }
        }
        return false;
    }

    double sampleRate_ = 48000.0;
    float sustain_ = 0.5f, tone_ = 0.5f, volume_ = 0.5f;
    Version version_ = Version::V77;
    double rLeak_ = 1.0e6, rStopper_ = 0.0, cIn_ = 0.0;
    bool dirty_ = true;

    std::array<double, kC> gc_{}, h_{};
    std::array<double, kP> x_{}, xPrev_{}, cSol_{};
    double pIn_[kP]{}, pCc_[kP]{};
    std::array<double, kP * kC> ph_{};
    std::array<double, kP * kP> kk_{};
    double cIn_v_[kC]{}, cCc_[kC]{};
    std::array<double, kC * kC> ch_{};
    std::array<double, kC * kP> cc_{};
    double oIn_ = 0.0, oCc_ = 0.0;
    std::array<double, kC> oh_{};
    std::array<double, kP> oc_{};
    std::array<double, 12> dcPoint_{};
    long long failedSolves_ = 0;
    int lastIterations_ = 0;
};

} // namespace dsp::circuits::pedals
