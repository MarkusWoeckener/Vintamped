#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

namespace dsp::wdf {

/**
 * @brief C1-continuous evaluation of a 256x256 manufacturer plate-current table (issue #51).
 *
 * The GE 12AX7/12AY7 tables (Vgk -30..+6 V, Vpk 0..500 V) are the reference surfaces for the
 * Bassman/5F6-A and AC30 PI models. Bilinear interpolation of them is only C0: gm and gp jump at
 * every grid line (0.14 V grid raster, 1.96 V anode raster), which gives a small-signal k2/k3
 * that changes periodically with the operating point (same mechanism as #48 for the Koren table).
 *
 * Here the table is read with bicubic Hermite interpolation:
 *  - the stored node currents are reproduced exactly;
 *  - node slopes along each axis are monotone PCHIP slopes (Fritsch-Carlson harmonic mean of the
 *    neighbouring differences, zero at local extrema), so the curves along grid lines keep the
 *    table's monotonicity and the zero-current regions stay flat (no undershoot);
 *  - the cross slope is the mean of the central differences of the two PCHIP slope fields, set to
 *    zero next to plateaus of the table's monotone envelope (keeps gm and gp non-negative there).
 * Neighbouring cells share edge values and edge slopes, so Ia, gm and gp are continuous.
 *
 * Outside the table the edge value and edge gradient are continued linearly (same edge-continuation
 * policy as before, now joining C1); Vpk <= 0 or Vgk below the table gives zero current.
 */
class TriodeTableC1 {
public:
    static constexpr int N = 256;
    static constexpr double kVgMin = -30.0, kVgMax = 6.0, kVpMin = 0.0, kVpMax = 500.0;
    using Table = std::array<std::array<float, N>, N>;

    explicit TriodeTableC1(const Table& t) { build(t); }

    /// One shared, never-freed instance per source table (built outside the audio thread).
    static const TriodeTableC1& shared(const Table& t) {
        // Function-local statics per distinct table address are enough: there are two tables.
        static std::vector<std::pair<const Table*, std::unique_ptr<TriodeTableC1>>> all;
        static std::mutex m;
        std::lock_guard<std::mutex> lock(m);
        for (const auto& e : all) if (e.first == &t) return *e.second;
        all.emplace_back(&t, std::make_unique<TriodeTableC1>(t));
        return *all.back().second;
    }

    inline void eval(double vg, double vp, double& ia, double& gm, double& gp) const noexcept {
        double gmp;
        evalCross(vg, vp, ia, gm, gp, gmp);
    }

    inline void evalCross(double vg, double vp, double& ia, double& gm, double& gp, double& gmp) const noexcept {
        if (!(vp > 0.0) || vg < kVgMin) { ia = gm = gp = gmp = 0.0; return; }
        double u = (vg - kVgMin) * kUg, v = (vp - kVpMin) * kUp;
        const double uc = std::min(u, double(N - 1)), vc = std::min(v, double(N - 1));
        int i = static_cast<int>(uc), j = static_cast<int>(vc);
        if (i > N - 2) i = N - 2;
        if (j > N - 2) j = N - 2;
        const double t = uc - i, s = vc - j;
        // Hermite basis in t and s: value bases (a0,a1), slope bases (b0,b1) and their derivatives.
        const double t2 = t * t, t3 = t2 * t, s2 = s * s, s3 = s2 * s;
        const double a0t = 2 * t3 - 3 * t2 + 1, a1t = 3 * t2 - 2 * t3, b0t = t3 - 2 * t2 + t, b1t = t3 - t2;
        const double da0t = 6 * t2 - 6 * t, da1t = -da0t, db0t = 3 * t2 - 4 * t + 1, db1t = 3 * t2 - 2 * t;
        const double a0s = 2 * s3 - 3 * s2 + 1, a1s = 3 * s2 - 2 * s3, b0s = s3 - 2 * s2 + s, b1s = s3 - s2;
        const double da0s = 6 * s2 - 6 * s, da1s = -da0s, db0s = 3 * s2 - 4 * s + 1, db1s = 3 * s2 - 2 * s;
        const Node& n00 = node(i, j);
        const Node& n10 = node(i + 1, j);
        const Node& n01 = node(i, j + 1);
        const Node& n11 = node(i + 1, j + 1);
        // Collapse along u first: for each s-corner the value P and s-slope Q as functions of t.
        const double P0 = a0t * n00.f + a1t * n10.f + b0t * n00.fu + b1t * n10.fu;
        const double P1 = a0t * n01.f + a1t * n11.f + b0t * n01.fu + b1t * n11.fu;
        const double Q0 = a0t * n00.fv + a1t * n10.fv + b0t * n00.fuv + b1t * n10.fuv;
        const double Q1 = a0t * n01.fv + a1t * n11.fv + b0t * n01.fuv + b1t * n11.fuv;
        const double dP0 = da0t * n00.f + da1t * n10.f + db0t * n00.fu + db1t * n10.fu;
        const double dP1 = da0t * n01.f + da1t * n11.f + db0t * n01.fu + db1t * n11.fu;
        const double dQ0 = da0t * n00.fv + da1t * n10.fv + db0t * n00.fuv + db1t * n10.fuv;
        const double dQ1 = da0t * n01.fv + da1t * n11.fv + db0t * n01.fuv + db1t * n11.fuv;
        double f = a0s * P0 + a1s * P1 + b0s * Q0 + b1s * Q1;
        double fu = a0s * dP0 + a1s * dP1 + b0s * dQ0 + b1s * dQ1;
        double fv = da0s * P0 + da1s * P1 + db0s * Q0 + db1s * Q1;
        double fuv = da0s * dP0 + da1s * dP1 + db0s * dQ0 + db1s * dQ1;
        // Linear continuation beyond the upper table edges: f = F(edge) + grad F(edge) . (outside
        // distance). Its derivatives are taken of that expression, so the Jacobian stays consistent:
        // beyond one edge the edge gradient still varies along that edge (mixed term), beyond both
        // the corner gradient is constant.
        const double du = u - uc, dv = v - vc;
        if (du > 0.0 || dv > 0.0) {
            f += fu * du + fv * dv;
            if (du > 0.0 && dv > 0.0) { fuv = 0.0; }
            else if (dv > 0.0) { fu += fuv * dv; }   // f = F(u,vc) + Fv(u,vc)*dv
            else { fv += fuv * du; }                  // f = F(uc,v) + Fu(uc,v)*du
        }
        if (!(f > 0.0)) { ia = gm = gp = gmp = 0.0; return; }
        ia = f;
        gm = fu * kUg;
        gp = fv * kUp;
        gmp = fuv * kUg * kUp;
    }

    /// Ia only. Same operations, in the same order, as the value path of evalCross(), so the
    /// result is bit-identical to evalCross()'s ia; the derivative terms are formed only where
    /// the linear edge continuation needs them. Residual-only Newton trials call this.
    [[nodiscard]] inline double current(double vg, double vp) const noexcept {
        if (!(vp > 0.0) || vg < kVgMin) return 0.0;
        double u = (vg - kVgMin) * kUg, v = (vp - kVpMin) * kUp;
        const double uc = std::min(u, double(N - 1)), vc = std::min(v, double(N - 1));
        int i = static_cast<int>(uc), j = static_cast<int>(vc);
        if (i > N - 2) i = N - 2;
        if (j > N - 2) j = N - 2;
        const double t = uc - i, s = vc - j;
        const double t2 = t * t, t3 = t2 * t, s2 = s * s, s3 = s2 * s;
        const double a0t = 2 * t3 - 3 * t2 + 1, a1t = 3 * t2 - 2 * t3, b0t = t3 - 2 * t2 + t, b1t = t3 - t2;
        const double a0s = 2 * s3 - 3 * s2 + 1, a1s = 3 * s2 - 2 * s3, b0s = s3 - 2 * s2 + s, b1s = s3 - s2;
        const Node& n00 = node(i, j);
        const Node& n10 = node(i + 1, j);
        const Node& n01 = node(i, j + 1);
        const Node& n11 = node(i + 1, j + 1);
        const double P0 = a0t * n00.f + a1t * n10.f + b0t * n00.fu + b1t * n10.fu;
        const double P1 = a0t * n01.f + a1t * n11.f + b0t * n01.fu + b1t * n11.fu;
        const double Q0 = a0t * n00.fv + a1t * n10.fv + b0t * n00.fuv + b1t * n10.fuv;
        const double Q1 = a0t * n01.fv + a1t * n11.fv + b0t * n01.fuv + b1t * n11.fuv;
        double f = a0s * P0 + a1s * P1 + b0s * Q0 + b1s * Q1;
        const double du = u - uc, dv = v - vc;
        if (du > 0.0 || dv > 0.0) [[unlikely]] {
            const double da0t = 6 * t2 - 6 * t, da1t = -da0t, db0t = 3 * t2 - 4 * t + 1, db1t = 3 * t2 - 2 * t;
            const double da0s = 6 * s2 - 6 * s, da1s = -da0s, db0s = 3 * s2 - 4 * s + 1, db1s = 3 * s2 - 2 * s;
            const double dP0 = da0t * n00.f + da1t * n10.f + db0t * n00.fu + db1t * n10.fu;
            const double dP1 = da0t * n01.f + da1t * n11.f + db0t * n01.fu + db1t * n11.fu;
            const double dQ0 = da0t * n00.fv + da1t * n10.fv + db0t * n00.fuv + db1t * n10.fuv;
            const double dQ1 = da0t * n01.fv + da1t * n11.fv + db0t * n01.fuv + db1t * n11.fuv;
            const double fu = a0s * dP0 + a1s * dP1 + b0s * dQ0 + b1s * dQ1;
            const double fv = da0s * P0 + da1s * P1 + db0s * Q0 + db1s * Q1;
            f += fu * du + fv * dv;
        }
        return f > 0.0 ? f : 0.0;
    }

    /// Stored node value (for tests: exact reproduction at the nodes).
    [[nodiscard]] double nodeValue(int i, int j) const noexcept { return node(i, j).f; }

    static constexpr double kUg = double(N - 1) / (kVgMax - kVgMin);
    static constexpr double kUp = double(N - 1) / (kVpMax - kVpMin);

private:
    struct Node { double f, fu, fv, fuv; };   // value and slopes in index units
    std::vector<Node> nodes_;

    inline const Node& node(int i, int j) const noexcept { return nodes_[static_cast<size_t>(i) * N + j]; }

    // Monotone PCHIP node slope on a uniform grid (Fritsch-Carlson, harmonic mean).
    static double pchip(double dl, double dr) noexcept {
        if (dl * dr <= 0.0) return 0.0;
        return 2.0 * dl * dr / (dl + dr);
    }
    static double edgeSlope(double d0, double d1) noexcept {
        // Three-point one-sided estimate, limited like PCHIP's end condition.
        double m = 0.5 * (3.0 * d0 - d1);
        if (m * d0 <= 0.0) m = 0.0;
        else if (d0 * d1 <= 0.0 && std::abs(m) > std::abs(3.0 * d0)) m = 3.0 * d0;
        return m;
    }

    void build(const Table& t) {
        nodes_.assign(static_cast<size_t>(N) * N, Node{0, 0, 0, 0});
        auto at = [&](int i, int j) { return double(t[i][j]); };
        for (int i = 0; i < N; ++i)
            for (int j = 0; j < N; ++j) {
                Node& n = nodes_[static_cast<size_t>(i) * N + j];
                n.f = at(i, j);
                if (i == 0) n.fu = edgeSlope(at(1, j) - at(0, j), at(2, j) - at(1, j));
                else if (i == N - 1) n.fu = edgeSlope(at(N - 1, j) - at(N - 2, j), at(N - 2, j) - at(N - 3, j));
                else n.fu = pchip(at(i, j) - at(i - 1, j), at(i + 1, j) - at(i, j));
                if (j == 0) n.fv = edgeSlope(at(i, 1) - at(i, 0), at(i, 2) - at(i, 1));
                else if (j == N - 1) n.fv = edgeSlope(at(i, N - 1) - at(i, N - 2), at(i, N - 2) - at(i, N - 3));
                else n.fv = pchip(at(i, j) - at(i, j - 1), at(i, j + 1) - at(i, j));
            }
        // Cross slope: mean of d(fu)/dv and d(fv)/du (central inside, one-sided at the edges).
        auto fuAt = [&](int i, int j) { return nodes_[static_cast<size_t>(i) * N + j].fu; };
        auto fvAt = [&](int i, int j) { return nodes_[static_cast<size_t>(i) * N + j].fv; };
        std::vector<double> cross(static_cast<size_t>(N) * N);
        for (int i = 0; i < N; ++i)
            for (int j = 0; j < N; ++j) {
                const int jl = std::max(j - 1, 0), jr = std::min(j + 1, N - 1);
                const int il = std::max(i - 1, 0), ir = std::min(i + 1, N - 1);
                const double a = (fuAt(i, jr) - fuAt(i, jl)) / double(jr - jl);
                const double b = (fvAt(ir, j) - fvAt(il, j)) / double(ir - il);
                // On plateaus of the monotone envelope (a zero PCHIP slope at or next to the node) a
                // cross slope would bend the patch below the flat neighbour: keep it flat there.
                bool flat = false;
                for (int ii = il; ii <= ir; ++ii)
                    for (int jj = jl; jj <= jr; ++jj) flat = flat || fuAt(ii, jj) == 0.0 || fvAt(ii, jj) == 0.0;
                cross[static_cast<size_t>(i) * N + j] = flat ? 0.0 : 0.5 * (a + b);
            }
        for (size_t k = 0; k < cross.size(); ++k) nodes_[k].fuv = cross[k];
    }
};

}  // namespace dsp::wdf
