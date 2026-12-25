#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

namespace dsp::circuits::pedals {

/**
 * @brief Bucket-brigade delay line as a clocked system: one tick() per clock period.
 *
 * A chip with `Stages` stages holds Stages / 2 samples, so a sample leaves it Stages / 2 clock
 * periods after it was taken: delay = Stages / (2 f_cp), also while the clock moves. The two
 * outputs take turns, together they hold each sample for a whole clock period. The caller
 * samples the input filter at the clock instants and drives the output filter with the steps
 * (SteppedNetwork), so the images around the clock frequency, the fold-over of what the input
 * filter lets through and the sin(x)/x droop come out as in the circuit.
 *
 * Data (15 V Matsushita MN3000 series; MN3008 data sheet, 2048 stages of the same family):
 *  - Gain 0 dB (typical insertion loss).
 *  - Distortion 2.5 % at 1.2 Vrms, 0.5 % at 0.78 Vrms. y = x / (1 + (x / vMax)^4)^(1/4) gives
 *    2.5 % and 0.5 % there. The swing scales with the supply: 0.080 Vrms per volt here, 0.072
 *    on the 5 V successor V3205 (0.36 Vrms). Symmetric, as the bias trimmer is set for
 *    symmetric clipping.
 *  - Charge left behind in every transfer: -3 dB at 10 kHz with a 40 kHz clock, of which
 *    0.9 dB are the output hold. The rest is exp(-loss (1 - z^-1)) with loss 0.12 per 1024
 *    stages: a few samples smear into each other. The charge left behind falls with the time
 *    a transfer has, so the loss is proportional to the clock frequency. For 4096 stages at
 *    7 kHz the total is -5 dB at half the clock; Raffel and Smith (DAFx-10) measured -4 .. -6 dB.
 */
template <size_t Stages>
class BucketBrigade {
public:
    static constexpr size_t kLength = Stages / 2;
    /// Transfer loss at a clock frequency.
    [[nodiscard]] static constexpr double transferLoss(double clock) noexcept {
        return 0.12 * static_cast<double>(Stages) / 1024.0 * clock / 40.0e3;
    }
    /// Saturation level for a clock swing equal to the supply (V); 15 V: 2.5 % at 1.2 Vrms.
    [[nodiscard]] static constexpr double maxSwing(double supply) noexcept { return 2.18 * supply / 15.0; }

    explicit BucketBrigade(double supply = 9.0) noexcept : invMax_(1.0 / maxSwing(supply)) {
        setClock(40.0e3);
    }

    /// Clock frequency of the following ticks: sets the transfer loss.
    inline void setClock(double hertz) noexcept {
        if (hertz == clockHz_) return;
        clockHz_ = hertz;
        const double loss = transferLoss(hertz);
        // Poisson weights, scaled to the sum 1.
        double p = 1.0, sum = 0.0;
        for (size_t k = 0; k < kTaps; ++k) {
            taps_[k] = p;
            sum += p;
            p *= loss / static_cast<double>(k + 1);
        }
        for (auto& t : taps_) t /= sum;
    }

    void reset() noexcept {
        cells_.fill(0.0f);
        history_.fill(0.0);
        pos_ = 0;
    }

    /// Output of the tick after the next `ahead` ones (ahead < kLength).
    [[nodiscard]] inline double peek(size_t ahead) const noexcept {
        const size_t p = pos_ + ahead;
        return static_cast<double>(cells_[p < kLength ? p : p - kLength]);
    }
    /// One clock period: takes the input voltage, returns the voltage the outputs now hold.
    [[nodiscard]] inline double tick(double in) noexcept {
        const double out = static_cast<double>(cells_[pos_]);
        for (size_t k = kTaps - 1; k > 0; --k) history_[k] = history_[k - 1];
        history_[0] = saturate(in);
        double q = 0.0;
        for (size_t k = 0; k < kTaps; ++k) q += taps_[k] * history_[k];
        cells_[pos_] = static_cast<float>(q);
        if (++pos_ == kLength) pos_ = 0;
        return out;
    }

    [[nodiscard]] inline double saturate(double v) const noexcept {
        const double r = v * invMax_, r2 = r * r;
        return v / std::sqrt(std::sqrt(1.0 + r2 * r2));
    }

private:
    static constexpr size_t kTaps = 6;
    double invMax_, clockHz_ = 0.0;
    std::array<double, kTaps> taps_{}, history_{};
    std::array<float, kLength> cells_{};
    size_t pos_ = 0;
};

/**
 * @brief Linear RC network with emitter followers and one voltage source, described part by
 * part; gives the state equations of the capacitor voltages (set-up time only).
 */
template <size_t Nodes, size_t Caps>
class NetworkBuilder {
public:
    static constexpr int kGround = -1;
    static constexpr int kSource = 0;               ///< node 0 is the driving voltage source
    using Vector = std::array<double, Caps>;

    void resistor(int a, int b, double r) noexcept { conductance(a, b, 1.0 / r); }
    void capacitor(int a, int b, double c) noexcept { caps_[numCaps_++] = {a, b, c}; }
    /// Emitter follower (collector at the supply): transconductance and current gain.
    void follower(int base, int emitter, double gm, double hfe) noexcept {
        conductance(base, emitter, gm / hfe);
        if (emitter >= 0) {
            add(emitter, base, -gm);
            add(emitter, emitter, gm);
        }
    }

    /// dx/dt = A x + B u, voltage of `node` = C x + D u.
    void solve(int node, std::array<Vector, Caps>& A, Vector& B, Vector& C, double& D) const noexcept {
        for (size_t k = 0; k <= Caps; ++k) {
            const auto x = excite(k);               // k == Caps: the source, else capacitor k
            const double v = x[static_cast<size_t>(node)];
            if (k < Caps) C[k] = v; else D = v;
            for (size_t j = 0; j < Caps; ++j) {
                const double slope = x[Nodes + 1 + j] / caps_[j].c;
                if (k < Caps) A[j][k] = slope; else B[j] = slope;
            }
        }
    }

private:
    static constexpr size_t kSize = Nodes + 1 + Caps;
    struct Capacitor { int a = kGround, b = kGround; double c = 1.0; };
    using Matrix = std::array<std::array<double, kSize + 1>, kSize>;

    void add(int r, int c, double g) noexcept {
        if (r >= 0 && c >= 0) g_[static_cast<size_t>(r)][static_cast<size_t>(c)] += g;
    }
    void conductance(int a, int b, double g) noexcept {
        add(a, a, g); add(b, b, g); add(a, b, -g); add(b, a, -g);
    }
    /// Node voltages and source currents with one source at 1 V and all others at 0 V.
    [[nodiscard]] std::array<double, kSize> excite(size_t which) const noexcept {
        Matrix m{};
        for (size_t r = 0; r < Nodes; ++r) for (size_t c = 0; c < Nodes; ++c) m[r][c] = g_[r][c];
        auto source = [&m](size_t row, int a, int b, double v) {
            if (a >= 0) m[row][static_cast<size_t>(a)] = m[static_cast<size_t>(a)][row] = 1.0;
            if (b >= 0) m[row][static_cast<size_t>(b)] = m[static_cast<size_t>(b)][row] = -1.0;
            m[row][kSize] = v;
        };
        source(Nodes, kSource, kGround, which == Caps ? 1.0 : 0.0);
        for (size_t k = 0; k < Caps; ++k) source(Nodes + 1 + k, caps_[k].a, caps_[k].b, which == k ? 1.0 : 0.0);
        for (size_t i = 0; i < kSize; ++i) {
            size_t p = i;
            for (size_t r = i + 1; r < kSize; ++r) if (std::abs(m[r][i]) > std::abs(m[p][i])) p = r;
            std::swap(m[i], m[p]);
            for (size_t r = 0; r < kSize; ++r) {
                if (r == i || m[r][i] == 0.0) continue;
                const double q = m[r][i] / m[i][i];
                for (size_t c = i; c <= kSize; ++c) m[r][c] -= q * m[i][c];
            }
        }
        std::array<double, kSize> x{};
        for (size_t i = 0; i < kSize; ++i) x[i] = m[i][kSize] / m[i][i];
        return x;
    }

    std::array<std::array<double, Nodes>, Nodes> g_{};
    std::array<Capacitor, Caps> caps_{};
    size_t numCaps_ = 0;
};

/**
 * @brief Exact solution of a linear network between two samples, for the two sides of a
 * clocked delay line:
 *
 *  - sampled side: advanceRamp() moves on with an input that is linear between the samples;
 *    at() then gives the output at any instant in between (cubic through values and slopes).
 *  - driven side: advanceHeld() moves on with a constant input; every step of the input adds
 *    step(). The time of a step is not rounded to the sample grid.
 */
template <size_t N>
class SteppedNetwork {
public:
    using Vector = std::array<double, N>;

    template <size_t Nodes>
    void prepare(double sampleRate, const NetworkBuilder<Nodes, N>& net, int outputNode) noexcept {
        std::array<Vector, N> A{};
        Vector B{};
        net.solve(outputNode, A, B, c_, d_);
        const double T = 1.0 / sampleRate;
        T_ = T;
        for (size_t k = 0; k < N; ++k) {
            slopeC_[k] = 0.0;
            for (size_t j = 0; j < N; ++j) slopeC_[k] += c_[j] * A[j][k];
        }
        slopeD_ = 0.0;
        for (size_t j = 0; j < N; ++j) slopeD_ += c_[j] * B[j];
        // exp of [A B 0; 0 0 1; 0 0 0] T: the last columns integrate a held and a ramp input.
        for (size_t i = 0; i <= kIntervals; ++i) {
            const double t = T * static_cast<double>(i) / static_cast<double>(kIntervals);
            Augmented m{};
            for (size_t r = 0; r < N; ++r) {
                for (size_t c = 0; c < N; ++c) m[r][c] = A[r][c] * t;
                m[r][N] = B[r] * t;
            }
            m[N][N + 1] = 1.0;
            const auto e = exponential(m);
            for (size_t r = 0; r < N; ++r) {
                value_[i][r] = e[r][N];
                double s = B[r];
                for (size_t c = 0; c < N; ++c) s += A[r][c] * e[c][N];
                slope_[i][r] = s * T / static_cast<double>(kIntervals);
                if (i == kIntervals) {
                    for (size_t c = 0; c < N; ++c) phi_[r][c] = e[r][c];
                    held_[r] = e[r][N];
                    ramp_[r] = e[r][N + 1];
                }
            }
        }
        reset();
    }

    void reset() noexcept {
        x_.fill(0.0);
        y0_ = y1_ = dy0_ = dy1_ = 0.0;
    }

    [[nodiscard]] double output(double u) const noexcept { return dot(c_, x_) + d_ * u; }

    inline void advanceRamp(double u0, double u1) noexcept {
        y0_ = output(u0);
        dy0_ = T_ * (dot(slopeC_, x_) + slopeD_ * u0) + d_ * (u1 - u0);
        advance(u0, u1 - u0);
        y1_ = output(u1);
        dy1_ = T_ * (dot(slopeC_, x_) + slopeD_ * u1) + d_ * (u1 - u0);
    }
    /// Output of the last advanceRamp() interval at the fraction f of the sample.
    [[nodiscard]] inline double at(double f) const noexcept {
        const double g = 1.0 - f;
        return g * g * ((1.0 + 2.0 * f) * y0_ + f * dy0_) + f * f * ((3.0 - 2.0 * f) * y1_ - g * dy1_);
    }

    inline void advanceHeld(double u) noexcept { advance(u, 0.0); }
    /// The input rose by `delta` when the fraction `left` of the sample was still to come.
    inline void step(double delta, double left) noexcept {
        const double p = std::clamp(left, 0.0, 1.0) * static_cast<double>(kIntervals);
        const size_t i = std::min(static_cast<size_t>(p), kIntervals - 1);
        const double f = p - static_cast<double>(i), g = 1.0 - f;
        const double a = delta * g * g * (1.0 + 2.0 * f), da = delta * g * g * f;
        const double b = delta * f * f * (3.0 - 2.0 * f), db = -delta * f * f * g;
        for (size_t k = 0; k < N; ++k)
            x_[k] += a * value_[i][k] + da * slope_[i][k] + b * value_[i + 1][k] + db * slope_[i + 1][k];
    }

private:
    static constexpr size_t kIntervals = 16;
    using Augmented = std::array<std::array<double, N + 2>, N + 2>;

    [[nodiscard]] static inline double dot(const Vector& a, const Vector& b) noexcept {
        double s = 0.0;
        for (size_t k = 0; k < N; ++k) s += a[k] * b[k];
        return s;
    }
    inline void advance(double u, double rise) noexcept {
        Vector n{};
        for (size_t c = 0; c < N; ++c) for (size_t r = 0; r < N; ++r) n[r] += phi_[r][c] * x_[c];
        for (size_t r = 0; r < N; ++r) x_[r] = n[r] + held_[r] * u + ramp_[r] * rise;
    }
    /// Taylor series with scaling and squaring.
    [[nodiscard]] static Augmented exponential(Augmented m) noexcept {
        double norm = 0.0;
        for (const auto& row : m) { double s = 0.0; for (double v : row) s += std::abs(v); norm = std::max(norm, s); }
        int squarings = 0;
        for (; norm > 0.25; norm *= 0.5) ++squarings;
        const double scale = std::ldexp(1.0, -squarings);
        for (auto& row : m) for (double& v : row) v *= scale;
        Augmented sum{}, term{};
        for (size_t i = 0; i < N + 2; ++i) sum[i][i] = term[i][i] = 1.0;
        for (int k = 1; k <= 12; ++k) {
            term = product(term, m);
            for (size_t r = 0; r < N + 2; ++r) for (size_t c = 0; c < N + 2; ++c) {
                term[r][c] /= k;
                sum[r][c] += term[r][c];
            }
        }
        for (int k = 0; k < squarings; ++k) sum = product(sum, sum);
        return sum;
    }
    [[nodiscard]] static Augmented product(const Augmented& a, const Augmented& b) noexcept {
        Augmented p{};
        for (size_t r = 0; r < N + 2; ++r) for (size_t k = 0; k < N + 2; ++k) for (size_t c = 0; c < N + 2; ++c) p[r][c] += a[r][k] * b[k][c];
        return p;
    }

    double T_ = 1.0 / 48000.0, d_ = 0.0, slopeD_ = 0.0;
    Vector c_{}, slopeC_{}, held_{}, ramp_{}, x_{};
    std::array<Vector, N> phi_{};
    std::array<Vector, kIntervals + 1> value_{}, slope_{};
    double y0_ = 0.0, y1_ = 0.0, dy0_ = 0.0, dy1_ = 0.0;
};

} // namespace dsp::circuits::pedals
