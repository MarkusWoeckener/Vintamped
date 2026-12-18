#pragma once

#include "TriodeKorenParameters.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <vector>

namespace dsp::wdf {

/**
 * @brief C1-continuous Koren triode law for coupled Newton solves (issue #48).
 *
 * Koren's law  Ia = 2/Kg * (Vpk/Kp * softplus(x))^Ex,  x = Kp*(1/mu + Vgk/sqrt(Kvb + Vpk^2))
 * factorises into two one-dimensional terms:
 *
 *     Ia = c * G(Vpk) * F(x),   G(v) = v^Ex,   F(x) = softplus(x)^Ex,   c = 2/(Kg*Kp^Ex).
 *
 * F and G are read from cubic Hermite tables (values and exact slopes at every node), so
 * Ia, gm and gp are continuous and smooth across nodes. The 2D bilinear Triode2DLUT is only
 * C0: its slopes jump at every grid line (1.96 V anode raster), which gave the AB763 preamp a
 * small-signal k2/k3 that oscillated with the supply voltage (up to 5 % k2 at the PI input).
 *
 * No libm call in the normal operating range (MSVC /fp:strict exp/log1p/pow are expensive
 * inside Newton loops); one sqrt and one division per call. Outside the tables (Vpk < 1 V or
 * Vpk > 640 V, x > 512; deep cutoff x < -40 with its exponential limit) the exact law is
 * evaluated, which joins the tables C1 because they hold exact values and slopes at their end nodes.
 * Relative error against the exact law: Ia below 1e-7, gm and gp below 1e-6 (gated in ab763_tests).
 */
class TriodeKorenSmooth {
public:
    explicit TriodeKorenSmooth(const TriodeKorenParameters& p = make12AX7Params()) noexcept
        : invMu_(1.0 / double(p.mu)), kp_(p.Kp), kvb_(p.Kvb), ex_(p.Ex),
          c_(2.0 / (double(p.Kg) * std::pow(double(p.Kp), double(p.Ex)))),
          t_(Tables::acquire(double(p.Ex))) {}

    /// Ia, gm = dIa/dVgk, gp = dIa/dVpk. Vpk <= 0 gives zero current and slopes.
    inline void eval(double vgk, double vpk, double& ia, double& gm, double& gp) const noexcept {
        if (!(vpk > 0.0)) { ia = gm = gp = 0.0; return; }
        const double h = 1.0 / std::sqrt(kvb_ + vpk * vpk);
        const double x = kp_ * (invMu_ + vgk * h);
        double f, df, g, dg;
        t_->evalF(x, ex_, f, df);
        t_->evalG(vpk, ex_, g, dg);
        const double cg = c_ * g, cgdf = cg * df;
        ia = cg * f;
        gm = cgdf * kp_ * h;
        // dx/dVpk = -Kp*Vgk*Vpk*h^3
        gp = c_ * dg * f - cgdf * kp_ * vgk * vpk * (h * h * h);
    }

    /// As eval, plus the cross derivative gmp = d2Ia/(dVgk dVpk) (Newton predictors, issue #51).
    inline void evalCross(double vgk, double vpk, double& ia, double& gm, double& gp, double& gmp) const noexcept {
        if (!(vpk > 0.0)) { ia = gm = gp = gmp = 0.0; return; }
        const double h = 1.0 / std::sqrt(kvb_ + vpk * vpk);
        const double h3 = h * h * h;
        const double x = kp_ * (invMu_ + vgk * h);
        double f, df, d2f, g, dg;
        t_->evalF2(x, ex_, f, df, d2f);
        t_->evalG(vpk, ex_, g, dg);
        const double cg = c_ * g, cgdf = cg * df;
        const double dxdv = -kp_ * vgk * vpk * h3;
        ia = cg * f;
        gm = cgdf * kp_ * h;
        gp = c_ * dg * f + cgdf * dxdv;
        // gm = c*kp * G(v) * F'(x) * h(v), h' = -v*h^3
        gmp = c_ * kp_ * (dg * df * h + g * d2f * dxdv * h - g * df * vpk * h3);
    }

    [[nodiscard]] inline double current(double vgk, double vpk) const noexcept {
        double ia, gm, gp;
        eval(vgk, vpk, ia, gm, gp);
        return ia;
    }

    /// Reference: the same law with libm (exp/log1p/pow), for tests.
    void evalExact(double vgk, double vpk, double& ia, double& gm, double& gp) const noexcept {
        if (!(vpk > 0.0)) { ia = gm = gp = 0.0; return; }
        const double q = kvb_ + vpk * vpk, den = std::sqrt(q);
        const double x = kp_ * (invMu_ + vgk / den);
        double f, df, g, dg;
        softplusPow(x, ex_, f, df);
        power(vpk, ex_, g, dg);
        ia = c_ * g * f;
        gm = c_ * g * df * kp_ / den;
        gp = c_ * (dg * f + g * df * (-kp_ * vgk * vpk / (den * q)));
    }

private:
    // softplus(x)^ex with first and second derivative, exact (libm).
    static void softplusPow2(double x, double ex, double& f, double& df, double& d2f) noexcept {
        const double ea = std::exp(-std::abs(x));
        const double sp = std::max(x, 0.0) + std::log1p(ea);
        const double sig = x >= 0.0 ? 1.0 / (1.0 + ea) : ea / (1.0 + ea);
        if (!(sp > 0.0)) { f = df = d2f = 0.0; return; }
        const double spe = std::pow(sp, ex - 1.0);
        f = spe * sp;
        df = ex * spe * sig;
        d2f = ex * spe * (sig * (1.0 - sig) + (ex - 1.0) * sig * sig / sp);
    }
    // softplus(x)^ex and its slope, exact (libm).
    static void softplusPow(double x, double ex, double& f, double& df) noexcept {
        const double ea = std::exp(-std::abs(x));
        const double sp = std::max(x, 0.0) + std::log1p(ea);
        const double sig = x >= 0.0 ? 1.0 / (1.0 + ea) : ea / (1.0 + ea);
        if (!(sp > 0.0)) { f = df = 0.0; return; }
        const double spe = std::pow(sp, ex - 1.0);
        f = spe * sp;
        df = ex * spe * sig;
    }
    // v^ex and its slope, exact (libm).
    static void power(double v, double ex, double& g, double& dg) noexcept {
        if (!(v > 0.0)) { g = dg = 0.0; return; }
        const double pe = std::pow(v, ex - 1.0);
        g = pe * v;
        dg = ex * pe;
    }

    // Uniform cubic Hermite segment: interpolates exact value and slope at every node.
    // Stored per cell as polynomial coefficients in t = (x - x_i)/step:
    // y = c0 + t*(c1 + t*(c2 + t*c3)), with c0 = y_i, c1 = m_i, c2 = 3(y_i+1 - y_i) - 2m_i - m_i+1,
    // c3 = 2(y_i - y_i+1) + m_i + m_i+1 (m = slope*step).
    struct Segment {
        double lo = 0, invStep = 1;
        int last = 0;             // index of the last cell
        std::vector<double> c;    // 4 coefficients per cell
        template <class Fn>
        void build(double l, double h, double inv, Fn fn) {
            lo = l; invStep = inv;
            const int n = static_cast<int>(std::lround((h - l) * inv)) + 1;
            last = n - 2;
            std::vector<double> y(n), m(n);
            for (int i = 0; i < n; ++i) { double dy; fn(l + i / inv, y[i], dy); m[i] = dy / inv; }
            c.resize(4 * static_cast<size_t>(n - 1));
            for (int i = 0; i < n - 1; ++i) {
                c[4 * i] = y[i]; c[4 * i + 1] = m[i];
                c[4 * i + 2] = 3.0 * (y[i + 1] - y[i]) - 2.0 * m[i] - m[i + 1];
                c[4 * i + 3] = 2.0 * (y[i] - y[i + 1]) + m[i] + m[i + 1];
            }
        }
        // Caller guarantees lo <= x < hi.
        inline void eval(double x, double& y, double& dy) const noexcept {
            const double u = (x - lo) * invStep;
            int i = static_cast<int>(u);
            if (i > last) i = last;
            const double t = u - i;
            const double* p = c.data() + 4 * i;
            // Estrin form: shorter dependency chain than Horner (the Newton loops are latency-bound).
            const double t2 = t * t;
            y = (p[0] + t * p[1]) + t2 * (p[2] + t * p[3]);
            dy = ((p[1] + 2.0 * t * p[2]) + 3.0 * t2 * p[3]) * invStep;
        }
        inline void eval2(double x, double& y, double& dy, double& d2y) const noexcept {
            const double u = (x - lo) * invStep;
            int i = static_cast<int>(u);
            if (i > last) i = last;
            const double t = u - i;
            const double* p = c.data() + 4 * i;
            y = p[0] + t * (p[1] + t * (p[2] + t * p[3]));
            dy = (p[1] + t * (2.0 * p[2] + 3.0 * t * p[3])) * invStep;
            d2y = (2.0 * p[2] + 6.0 * t * p[3]) * invStep * invStep;
        }
    };

    struct Tables {
        double ex = 0;
        Segment fFine, fCoarse, gFine, gCoarse;
        static constexpr double kXLo = -40.0, kXMid = 32.0, kXHi = 512.0;
        static constexpr double kVLo = 1.0, kVMid = 32.0, kVHi = 640.0;

        explicit Tables(double e) : ex(e) {
            auto f = [e](double x, double& y, double& dy) { softplusPow(x, e, y, dy); };
            auto g = [e](double v, double& y, double& dy) { power(v, e, y, dy); };
            fFine.build(kXLo, kXMid, 32.0, f);     // exponential tail: step 1/32
            fCoarse.build(kXMid, kXHi, 2.0, f);    // ~x^Ex: step 1/2
            gFine.build(kVLo, kVMid, 16.0, g);
            gCoarse.build(kVMid, kVHi, 1.0, g);
        }
        inline void evalF(double x, double e, double& y, double& dy) const noexcept {
            if (x >= kXLo && x < kXMid) [[likely]] { fFine.eval(x, y, dy); return; }
            if (x >= kXMid && x < kXHi) { fCoarse.eval(x, y, dy); return; }
            if (x < kXLo) { y = std::exp(e * x); dy = e * y; return; }   // ln(1 + exp x) = exp x to double precision
            softplusPow(x, e, y, dy);
        }
        inline void evalF2(double x, double e, double& y, double& dy, double& d2y) const noexcept {
            if (x >= kXLo && x < kXMid) [[likely]] { fFine.eval2(x, y, dy, d2y); return; }
            if (x >= kXMid && x < kXHi) { fCoarse.eval2(x, y, dy, d2y); return; }
            if (x < kXLo) { y = std::exp(e * x); dy = e * y; d2y = e * dy; return; }
            softplusPow2(x, e, y, dy, d2y);
        }
        inline void evalG(double v, double e, double& y, double& dy) const noexcept {
            if (v >= kVMid && v < kVHi) [[likely]] { gCoarse.eval(v, y, dy); return; }
            if (v >= kVLo && v < kVMid) { gFine.eval(v, y, dy); return; }
            power(v, e, y, dy);
        }

        // One shared, never-freed table set per exponent (built outside the audio thread).
        static const Tables* acquire(double e) {
            static std::mutex m;
            static std::vector<std::unique_ptr<Tables>> all;
            std::lock_guard<std::mutex> lock(m);
            for (const auto& t : all) if (t->ex == e) return t.get();
            all.push_back(std::make_unique<Tables>(e));
            return all.back().get();
        }
    };

    double invMu_, kp_, kvb_, ex_, c_;
    const Tables* t_;
};

}  // namespace dsp::wdf
