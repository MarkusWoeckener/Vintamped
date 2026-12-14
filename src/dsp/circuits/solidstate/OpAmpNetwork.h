#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace dsp::circuits::solidstate {

/**
 * @brief Linear R/C network with up to NOP ideal op-amps whose outputs clip at their rails.
 *
 * Modified nodal analysis with N unknowns: the first N - NOP are node voltages, the last
 * NOP are the op-amp output currents. Capacitors use trapezoidal companions. Each op-amp is
 * either linear (nullor: v+ = v-, output current free) or held (output voltage fixed at a
 * limit: its supply swing, or the distance its slew rate allows in one sample). The held
 * state ends when the input difference turns the op-amp back inside the limit (active-set
 * iteration). All 2^NOP system inverses are cached and rebuilt only when a resistor changes.
 *
 * Usage per sample: clear(), add injections with inject(), solve(), read v(). The caller
 * stamps resistors in its builder (rebuild()).
 */
template <int N, int NOP>
class OpAmpNetwork {
public:
    static constexpr int kNodes = N - NOP;
    static constexpr int kModes = 1 << NOP;
    static constexpr int kMaxCaps = 16;
    static constexpr int kOps = NOP > 0 ? NOP : 1;
    using Matrix = std::array<std::array<double, N>, N>;

    struct OpAmp {
        int plus = -1, minus = -1, out = -1;   // node indices, -1 = ground
        double vPos = 13.5, vNeg = -13.5;      // output swing (V)
        double slew = 3.0e6;                   // V/s
    };

    void prepare(double rate) noexcept {
        T_ = 1.0 / std::max(rate, 1000.0);
        dirty_ = true;
    }

    int addCap(int a, int b, double c) noexcept {
        caps_[nCaps_] = {a, b, c, 0.0, 0.0};
        return nCaps_++;
    }
    void setOpAmp(int k, const OpAmp& op) noexcept { ops_[k] = op; }
    OpAmp& opAmp(int k) noexcept { return ops_[k]; }

    void markDirty() noexcept { dirty_ = true; }
    [[nodiscard]] bool dirty() const noexcept { return dirty_; }

    /// @p stampResistors(G) adds the resistor conductances; capacitors and op-amps are added here.
    template <class F>
    void rebuild(F&& stampResistors) noexcept {
        Matrix base{};
        stampResistors(base);
        for (int c = 0; c < nCaps_; ++c) stamp(base, caps_[c].a, caps_[c].b, 2.0 * caps_[c].c / T_);
        for (int m = 0; m < kModes; ++m) {
            Matrix G = base;
            for (int k = 0; k < NOP; ++k) {
                const int row = kNodes + k;
                const auto& op = ops_[k];
                if (op.out >= 0) G[op.out][row] -= 1.0;      // output current enters the node
                if (m & (1 << k)) {
                    G[row][op.out] = 1.0;                     // held: v_out = limit
                } else {
                    if (op.plus >= 0) G[row][op.plus] += 1.0; // linear: v+ - v- = 0
                    if (op.minus >= 0) G[row][op.minus] -= 1.0;
                }
            }
            invert(G, inv_[m]);
        }
        dirty_ = false;
    }

    static void stamp(Matrix& G, int a, int b, double g) noexcept {
        if (a >= 0) G[a][a] += g;
        if (b >= 0) G[b][b] += g;
        if (a >= 0 && b >= 0) { G[a][b] -= g; G[b][a] -= g; }
    }

    void clear() noexcept { rhs_.fill(0.0); }
    void inject(int node, double current) noexcept { if (node >= 0) rhs_[node] += current; }

    /// Solves this sample, then advances the capacitor states.
    void solve() noexcept {
        for (int c = 0; c < nCaps_; ++c) {
            const auto& cp = caps_[c];
            const double J = 2.0 * cp.c / T_ * cp.v + cp.i;
            if (cp.a >= 0) rhs_[cp.a] += J;
            if (cp.b >= 0) rhs_[cp.b] -= J;
        }
        double hi[kOps], lo[kOps];
        for (int k = 0; k < NOP; ++k) {
            const auto& op = ops_[k];
            const double step = op.slew * T_;
            hi[k] = std::min(op.vPos, std::max(prevOut_[k] + step, op.vNeg));
            lo[k] = std::max(op.vNeg, std::min(prevOut_[k] - step, op.vPos));
        }
        for (int iter = 0; iter < 2 * NOP + 2; ++iter) {
            std::array<double, N> b = rhs_;
            int mode = 0;
            for (int k = 0; k < NOP; ++k) {
                if (state_[k] != 0) {
                    mode |= 1 << k;
                    b[kNodes + k] = state_[k] > 0 ? hi[k] : lo[k];
                }
            }
            const auto& R = inv_[mode];
            for (int r = 0; r < N; ++r) {
                double s = 0.0;
                for (int c = 0; c < N; ++c) s += R[r][c] * b[c];
                v_[r] = s;
            }
            bool changed = false;
            for (int k = 0; k < NOP; ++k) {
                const auto& op = ops_[k];
                const double out = node(op.out);
                const double diff = node(op.plus) - node(op.minus);
                int next = state_[k];
                if (state_[k] == 0) {
                    if (out > hi[k]) next = 1;
                    else if (out < lo[k]) next = -1;
                } else if ((state_[k] > 0 && diff < 0.0) || (state_[k] < 0 && diff > 0.0)) {
                    next = 0;
                }
                if (next != state_[k]) { state_[k] = next; changed = true; }
            }
            if (!changed) break;
        }
        for (int c = 0; c < nCaps_; ++c) {
            auto& cp = caps_[c];
            const double vc = node(cp.a) - node(cp.b);
            cp.i = 2.0 * cp.c / T_ * (vc - cp.v) - cp.i;
            cp.v = vc;
        }
        for (int k = 0; k < NOP; ++k) prevOut_[k] = node(ops_[k].out);
    }

    [[nodiscard]] double node(int n) const noexcept { return n < 0 ? 0.0 : v_[n]; }
    [[nodiscard]] int state(int k) const noexcept { return state_[k]; }

    /// Sets every capacitor to its DC voltage for node voltages @p v (no current).
    template <class Arr>
    void setCapVoltages(const Arr& v) noexcept {
        auto nv = [&](int n) { return n < 0 ? 0.0 : v[n]; };
        for (int c = 0; c < nCaps_; ++c) { caps_[c].v = nv(caps_[c].a) - nv(caps_[c].b); caps_[c].i = 0.0; }
        for (int n = 0; n < N; ++n) v_[n] = v[n];
        for (int k = 0; k < NOP; ++k) { prevOut_[k] = node(ops_[k].out); state_[k] = 0; }
    }

    void reset() noexcept {
        for (int c = 0; c < nCaps_; ++c) { caps_[c].v = 0.0; caps_[c].i = 0.0; }
        v_.fill(0.0);
        for (int k = 0; k < NOP; ++k) { prevOut_[k] = 0.0; state_[k] = 0; }
    }

private:
    struct Cap { int a, b; double c, v, i; };

    static void invert(Matrix A, Matrix& out) noexcept {
        Matrix I{};
        for (int i = 0; i < N; ++i) I[i][i] = 1.0;
        for (int col = 0; col < N; ++col) {
            int piv = col;
            double best = std::abs(A[col][col]);
            for (int r = col + 1; r < N; ++r) {
                if (std::abs(A[r][col]) > best) { best = std::abs(A[r][col]); piv = r; }
            }
            if (best < 1.0e-300) continue;
            std::swap(A[col], A[piv]);
            std::swap(I[col], I[piv]);
            const double d = 1.0 / A[col][col];
            for (int c = 0; c < N; ++c) { A[col][c] *= d; I[col][c] *= d; }
            for (int r = 0; r < N; ++r) {
                if (r == col) continue;
                const double f = A[r][col];
                if (f == 0.0) continue;
                for (int c = 0; c < N; ++c) { A[r][c] -= f * A[col][c]; I[r][c] -= f * I[col][c]; }
            }
        }
        out = I;
    }

    double T_ = 1.0 / 192000.0;
    std::array<Cap, kMaxCaps> caps_{};
    int nCaps_ = 0;
    std::array<OpAmp, kOps> ops_{};
    std::array<int, kOps> state_{};
    std::array<double, kOps> prevOut_{};
    std::array<Matrix, kModes> inv_{};
    std::array<double, N> rhs_{}, v_{};
    bool dirty_ = true;
};

} // namespace dsp::circuits::solidstate
