#pragma once

#include "Double4.h"
#include "WDFNode.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::wdf {

/**
 * @brief Base class for 1-Port Non-Linear Root Elements in WDF.
 */
class Nonlinear1Port : public WDFNode {
public:
    virtual ~Nonlinear1Port() = default;

    /**
     * @brief Set upstream port resistance R (and G = 1/R) adapted from linear subtree.
     */
    inline void setPortResistance(float resistance) noexcept {
        setR(resistance);
    }
};

/**
 * @brief Antiparallel Diode Pair (e.g. 1N4148 / TS9 clipping stage) as a WDF Root Element.
 * 
 * Physical I-V relation:
 *   i(v) = 2 * Is * sinh(v / (eta * Vt))
 * 
 * WDF root port equations:
 *   v = (a + b) / 2
 *   i = (a - b) / (2 * R)
 *   v + R * i = a  =>  v + 2 * R * Is * sinh(v / (eta * Vt)) - a = 0
 *   b = 2 * v - a
 * 
 * Solved via fast asymptotically initialized Newton-Raphson iteration.
 */
class DiodePair : public Nonlinear1Port {
public:
    /**
     * @param Is Saturation current (default: 2.52e-9 A for 1N4148)
     * @param eta Ideality factor (default: 1.752 for 1N4148)
     * @param Vt Thermal voltage (default: 25.85 mV at room temp)
     */
    explicit DiodePair(float Is = 2.52e-9f, float eta = 1.752f, float Vt = 0.02585f) noexcept
        : Is_(Is), eta_(eta), Vt_(Vt) {
        updateConstants();
    }

    inline void setParameters(float Is, float eta, float Vt = 0.02585f) noexcept {
        Is_ = std::max(Is, 1.0e-15f);
        eta_ = std::max(eta, 0.1f);
        Vt_ = std::max(Vt, 1.0e-3f);
        updateConstants();
    }

    [[nodiscard]] inline float getIs() const noexcept { return Is_; }
    [[nodiscard]] inline float getEta() const noexcept { return eta_; }
    [[nodiscard]] inline float getVt() const noexcept { return Vt_; }

    void prepare([[maybe_unused]] double sampleRate) noexcept override {
        updateConstants();
    }

    void reset() noexcept override {
        WDFNode::reset();
        v_ = 0.0f;
    }

    /**
     * @brief Incident wave from linear sub-tree into the non-linear root.
     * Computes the non-linear port voltage v via Newton-Raphson and determines reflected wave b.
     */
    void incident(float aVal) noexcept override {
        a = aVal;
        v_ = solveVoltage(aVal);
        b = 2.0f * v_ - a;
    }

    /**
     * @brief Reflected wave from the diode pair back into the linear sub-tree.
     */
    float reflected() noexcept override {
        return b;
    }

    /**
     * @brief Analytical current calculation i(v) = 2 * Is * sinh(v / (eta * Vt))
     */
    [[nodiscard]] inline float calculateCurrent(float voltage) const noexcept {
        const float arg = std::clamp(voltage * invEtaVt_, -40.0f, 40.0f);
        return twoIs_ * std::sinh(arg);
    }

    /**
     * @brief Direct voltage solver for incident wave 'a' with given port resistance 'R'.
     */
    [[nodiscard]] inline float solveVoltage(float aVal) const noexcept {
        if (std::abs(aVal) < 1.0e-9f) {
            return 0.0f;
        }

        // Asymptotic initial estimate using asinh to guarantee instant convergence
        const float signA = (aVal >= 0.0f) ? 1.0f : -1.0f;
        const float absA = std::abs(aVal);
        const float g0 = twoIs_ * invEtaVt_;

        const float v0_small = absA / (1.0f + R * g0);
        const float v0_large = (eta_ * Vt_) * std::asinh(absA / (R * twoIs_ + 1.0e-12f));
        float v = signA * std::min(v0_small, v0_large);

        // 4-5 unrolled Newton-Raphson iterations
        for (int iter = 0; iter < 5; ++iter) {
            const float arg = std::clamp(v * invEtaVt_, -40.0f, 40.0f);
            const float s = std::sinh(arg);
            const float c = std::cosh(arg);

            // f(v) = v + 2 * R * Is * sinh(v / (eta * Vt)) - a
            const float f = v + R * twoIs_ * s - aVal;

            // f'(v) = 1 + (2 * R * Is / (eta * Vt)) * cosh(v / (eta * Vt))
            const float fPrime = 1.0f + R * twoIs_ * invEtaVt_ * c;

            const float step = f / fPrime;
            v -= step;

            if (std::abs(step) < 1.0e-7f) {
                break;
            }
        }

        return v;
    }

private:
    inline void updateConstants() noexcept {
        twoIs_ = 2.0f * Is_;
        invEtaVt_ = 1.0f / (eta_ * Vt_);
    }

    float Is_ = 2.52e-9f;
    float eta_ = 1.752f;
    float Vt_ = 0.02585f;
    float twoIs_ = 5.04e-9f;
    float invEtaVt_ = 1.0f / (1.752f * 0.02585f);
    float v_ = 0.0f;
};

/**
 * @brief Multi-Diode Clipper with configurable forward and reverse diode counts (Nf, Nr).
 * 
 * Supports:
 *   - Symmetric 1+1 (TS9: Nf=1, Nr=1 -> ~0.6V)
 *   - Symmetric 2+2 (Bluesbreaker: Nf=2, Nr=2 -> ~1.2V)
 *   - Asymmetric 2+1 (SD-1: Nf=2, Nr=1 -> +1.2V / -0.6V for even harmonics k2)
 * 
 * Physical I-V relation:
 *   i(v) = Is * (exp(v / (Nf * eta * Vt)) - exp(-v / (Nr * eta * Vt)))
 * 
 * WDF root port equations:
 *   v + R * i(v) - a = 0
 *   b = 2 * v - a
 */
class DiodeClipper : public Nonlinear1Port {
public:
    explicit DiodeClipper(int numForward = 1, int numReverse = 1,
                          float Is = 2.52e-9f, float eta = 1.752f, float Vt = 0.02585f) noexcept
        : numForward_(std::max(1, numForward)), numReverse_(std::max(1, numReverse)),
          Is_(Is), eta_(eta), Vt_(Vt) {
        updateConstants();
    }

    inline void setDiodeConfiguration(int numForward, int numReverse) noexcept {
        numForward_ = std::max(1, numForward);
        numReverse_ = std::max(1, numReverse);
        updateConstants();
    }

    inline void setParameters(float Is, float eta, float Vt = 0.02585f) noexcept {
        Is_ = std::max(Is, 1.0e-15f);
        eta_ = std::max(eta, 0.1f);
        Vt_ = std::max(Vt, 1.0e-3f);
        updateConstants();
    }

    [[nodiscard]] inline int getNumForward() const noexcept { return numForward_; }
    [[nodiscard]] inline int getNumReverse() const noexcept { return numReverse_; }
    [[nodiscard]] inline float getIs() const noexcept { return Is_; }
    [[nodiscard]] inline float getEta() const noexcept { return eta_; }
    [[nodiscard]] inline float getVt() const noexcept { return Vt_; }

    void prepare([[maybe_unused]] double sampleRate) noexcept override {
        updateConstants();
    }

    void reset() noexcept override {
        WDFNode::reset();
        v_ = 0.0f;
        lastA_ = lastV_ = lastSlope_ = 0.0;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
        v_ = solveVoltage(aVal);
        b = 2.0f * v_ - a;
    }

    float reflected() noexcept override {
        return b;
    }

    [[nodiscard]] inline float calculateCurrent(float voltage) const noexcept {
        const float argF = std::clamp(voltage * invNfEtaVt_, -40.0f, 40.0f);
        const float argR = std::clamp(-voltage * invNrEtaVt_, -40.0f, 40.0f);
        return Is_ * (std::exp(argF) - std::exp(argR));
    }

    [[nodiscard]] inline float solveVoltage(float aVal) const noexcept {
        if (std::abs(aVal) < 1.0e-9f) {
            return 0.0f;
        }

        float v = startEstimate(aVal);

        // 4-5 Newton-Raphson iterations
        for (int iter = 0; iter < 5; ++iter) {
            const float argF = std::clamp(v * invNfEtaVt_, -40.0f, 40.0f);
            const float argR = std::clamp(-v * invNrEtaVt_, -40.0f, 40.0f);
            const float expF = std::exp(argF);
            const float expR = std::exp(argR);

            // f(v) = v + R * Is * (exp(v/(Nf*eta*Vt)) - exp(-v/(Nr*eta*Vt))) - a
            const float f = v + R * Is_ * (expF - expR) - aVal;

            // f'(v) = 1 + R * Is * (invNfEtaVt * expF + invNrEtaVt * expR)
            const float fPrime = 1.0f + R * Is_ * (invNfEtaVt_ * expF + invNrEtaVt_ * expR);

            const float step = f / fPrime;
            v -= step;

            if (std::abs(step) < 1.0e-7f) {
                break;
            }
        }

        return v;
    }

    /// Port voltage for the incident value a, in double precision. Starts from the tangent at
    /// the previous solution, so it is meant for one port followed from sample to sample.
    [[nodiscard]] inline double solveNext(double aVal) noexcept {
        const double kF = invNfEtaVt_, kR = invNrEtaVt_;
        const double rIs = static_cast<double>(R) * static_cast<double>(Is_);
        if (std::abs(aVal) < 1.0e-9) { // silence: the pair is its small-signal conductance
            lastSlope_ = 1.0 / (1.0 + rIs * (kF + kR));
            lastA_ = aVal;
            return lastV_ = aVal * lastSlope_;
        }
        double v = lastV_ + (aVal - lastA_) * lastSlope_;
        // Far from the previous solution: closed-form estimate of solveVoltage().
        if (std::abs(v - lastV_) * std::max(kF, kR) > 1.0 || lastSlope_ == 0.0) v = startEstimate(static_cast<float>(aVal));
        double slope = 1.0;
        for (int iter = 0; iter < 20; ++iter) {
            const double eF = expInline(std::clamp(v * kF, -40.0, 40.0));
            const double eR = numForward_ == numReverse_ ? 1.0 / eF : expInline(std::clamp(-v * kR, -40.0, 40.0));
            slope = 1.0 / (1.0 + rIs * (kF * eF + kR * eR));
            const double step = (v + rIs * (eF - eR) - aVal) * slope;
            v -= step;
            // Quadratic convergence: the error left after a step below 1 uV is under 1e-10 V.
            if (std::abs(step) < 1.0e-6) break;
        }
        lastA_ = aVal;
        lastV_ = v;
        lastSlope_ = slope;
        return v;
    }

private:
    /// Upper bound of |v|: the smaller of the linear and the exponential asymptote.
    [[nodiscard]] inline float startEstimate(float aVal) const noexcept {
        const bool forward = aVal >= 0.0f;
        const float absA = std::abs(aVal);
        const float k = forward ? invNfEtaVt_ : invNrEtaVt_;
        const float small = absA / (1.0f + R * Is_ * k);
        const float large = std::asinh(absA / (R * Is_ + 1.0e-12f)) / k;
        return forward ? std::min(small, large) : -std::min(small, large);
    }

    inline void updateConstants() noexcept {
        invNfEtaVt_ = 1.0f / (static_cast<float>(numForward_) * eta_ * Vt_);
        invNrEtaVt_ = 1.0f / (static_cast<float>(numReverse_) * eta_ * Vt_);
    }

    int numForward_ = 1;
    int numReverse_ = 1;
    float Is_ = 2.52e-9f;
    float eta_ = 1.752f;
    float Vt_ = 0.02585f;
    float invNfEtaVt_ = 1.0f / (1.752f * 0.02585f);
    float invNrEtaVt_ = 1.0f / (1.752f * 0.02585f);
    float v_ = 0.0f;
    double lastA_ = 0.0, lastV_ = 0.0, lastSlope_ = 0.0; // previous solveNext() solution
};

} // namespace dsp::wdf
