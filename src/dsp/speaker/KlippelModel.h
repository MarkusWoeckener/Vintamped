#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

#include "SpeakerCurves.h"

namespace dsp::speaker {

/**
 * @brief Physical Thiele-Small & Klippel non-linear parameters of a guitar loudspeaker.
 * Defaults configured for Celestion Vintage 30 / Greenback style 12-inch guitar driver (fs ~ 75 Hz).
 */
struct KlippelParameters {
    float Re0 = 6.5f;           // DC voice coil resistance [Ohm]
    float Le0 = 0.0005f;        // Voice coil inductance at rest [H] (0.5 mH)
    float Bl0 = 11.5f;          // Force factor at rest [N/A or T*m]
    float Mms = 0.027f;         // Moving mass [kg] (27 g)
    float Rms = 1.5f;           // Mechanical suspension resistance [kg/s]
    float Kms0 = 5996.0f;       // Mechanical stiffness at rest [N/m] (fs = 1/(2*pi)*sqrt(Kms0/Mms) ~ 75 Hz)

    // Non-linear geometry and suspension coefficients
    float betaBl = 15000.0f;    // Bl(x) parabolic decay coefficient [m^-2]
    float betaKms = 20000.0f;   // Kms(x) quadratic stiffening coefficient [m^-2]
    float gammaKms = 3.0e10f;   // Kms(x) quartic stiffening coefficient [m^-4]
    float betaLe = 100.0f;      // Le(x) voice coil position modulation [m^-1]

    // Thermal compression parameters
    float tauTh = 2.0f;         // Thermal time constant [s]
    float Rth = 1.8f;           // Thermal resistance [K/W]
    float alphaCu = 0.00393f;   // Copper temperature coefficient [1/K]

    // Simulated driver curves (#116). When set, Bl(x), Kms(x), Le(x) come from the tables instead of
    // the polynomial coefficients above, the reluctance force 1/2 i^2 dLe/dx and the flux-motion EMF
    // i v dLe/dx are included, and the stiffness table applies to kmsSuspension only (the rest of Kms0,
    // a closed box's air spring, stays linear). tauTh/Rth then describe the voice coil node and
    // tauMagnet/RthMagnet a second (motor) node in series to ambient (RthMagnet = 0: single node).
    const SpeakerCurves* curves = nullptr;
    float kmsSuspension = 0.0f;  // [N/m]
    float tauMagnet = 0.0f;      // [s]
    float RthMagnet = 0.0f;      // [K/W]
};

/**
 * @brief Non-linear electro-mechanical loudspeaker simulation (Klippel / Thiele-Small).
 * 
 * Solves coupled ODE system using Runge-Kutta integration:
 *   di/dt = (u_in - Re(T)*i - Bl(x)*v) / Le(x)
 *   dv/dt = (Bl(x)*i - Rms*v - Kms(x)*x) / Mms
 *   dx/dt = v
 * 
 * Features:
 *   - Bl(x), Kms(x), Le(x) non-linearities
 *   - Voice coil thermal compression Re(T)
 *   - Back-EMF output for power amp feedback coupling
 *   - Zero-Heap in audio path, noexcept, inline
 */
class KlippelModel {
public:
    explicit KlippelModel(const KlippelParameters& params = {}) noexcept
        : params_(params) {}

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        dt_ = static_cast<float>(1.0 / sampleRate_);
        reset();
    }

    void reset() noexcept {
        i_ = 0.0f;
        v_ = 0.0f;
        x_ = 0.0f;
        a_ = 0.0f;
        tempRise_ = 0.0f;
        magnetRise_ = 0.0f;
        coilTemp_ = 0.0;
        magnetTemp_ = 0.0;
        backEMF_ = 0.0f;
        couplingEMF_ = 0.0f;
        acousticDrive_ = 0.0f;
    }

    void setParameters(const KlippelParameters& params) noexcept {
        params_ = params;
    }

    [[nodiscard]] const KlippelParameters& getParameters() const noexcept {
        return params_;
    }

    [[nodiscard]] inline float processSample(float uIn) noexcept {
        if (params_.curves != nullptr) {
            return processCurves(uIn);
        }
        // Runge-Kutta 4th Order (RK4) integration for hard real-time speed & stability
        rk4Step(uIn, dt_);
        acousticDrive_ = uIn;

        // Compute Back-EMF: e_back = Bl(x) * v
        const float currentBl = computeBl(x_);
        backEMF_ = currentBl * v_;

        // Update thermal rise: d(deltaT)/dt = (Rth * i^2 * Re - deltaT) / tauTh
        const float re = computeRe();
        const float pDiss = (i_ * i_) * re;
        const float dTemp = (params_.Rth * pDiss - tempRise_) / params_.tauTh;
        tempRise_ = std::max(0.0f, tempRise_ + dt_ * dTemp);

        // Acoustic pressure p(t) is proportional to membrane acceleration a(t) = dv/dt
        // Scaled to nominal audio level range
        constexpr float kPressureScale = 0.02f;
        return a_ * kPressureScale;
    }

    /**
     * @brief Get instantaneous Back-EMF e_back = Bl(x) * v(t) [V].
     */
    [[nodiscard]] inline float getBackEMF() const noexcept {
        return backEMF_;
    }

    /**
     * @brief Voltage the amplifier sees beyond its own fixed Re0/Le0 voice-coil model [V]:
     * Bl(x) v + i v dLe/dx + (Re(T) - Re0) i + (Le(x) - Le0) di/dt. Equals getBackEMF() without curves.
     */
    [[nodiscard]] inline float getCouplingEMF() const noexcept {
        return params_.curves != nullptr ? couplingEMF_ : backEMF_;
    }

    /**
     * @brief Linear-equivalent drive voltage of the last sample [V]: the terminal voltage at which the
     * linear driver (Re0, Le0, Bl0, Kms0) would make the same cone motion as the nonlinear one. A
     * cabinet response computed for the linear driver, driven with it, radiates the nonlinear motion.
     * Equals the terminal voltage at small signal and rest temperature, and without curves.
     */
    [[nodiscard]] inline float getAcousticDrive() const noexcept {
        return acousticDrive_;
    }

    /// Motor (magnet) temperature rise [K] (two-node thermal model).
    [[nodiscard]] inline float getMagnetTemp() const noexcept { return magnetRise_; }

    /**
     * @brief Get instantaneous voice coil displacement x(t) [m].
     */
    [[nodiscard]] inline float getDisplacement() const noexcept {
        return x_;
    }

    /**
     * @brief Get instantaneous voice coil velocity v(t) [m/s].
     */
    [[nodiscard]] inline float getVelocity() const noexcept {
        return v_;
    }

    /**
     * @brief Get instantaneous membrane acceleration a(t) = dv/dt [m/s^2].
     */
    [[nodiscard]] inline float getAcceleration() const noexcept {
        return a_;
    }

    /**
     * @brief Get instantaneous voice coil current i(t) [A].
     */
    [[nodiscard]] inline float getCurrent() const noexcept {
        return i_;
    }

    /**
     * @brief Get instantaneous voice coil temperature rise deltaT [K].
     */
    [[nodiscard]] inline float getVoiceCoilTemp() const noexcept {
        return tempRise_;
    }

    /**
     * @brief Evaluate instantaneous non-linear voice coil DC resistance Re(T) [Ohm].
     */
    [[nodiscard]] inline float computeRe() const noexcept {
        return params_.Re0 * (1.0f + params_.alphaCu * tempRise_);
    }

    /**
     * @brief Evaluate instantaneous non-linear force factor Bl(x) [N/A].
     */
    [[nodiscard]] inline float computeBl(float disp) const noexcept {
        if (params_.curves != nullptr) return curveState(disp).bl;
        const float xSq = disp * disp;
        return params_.Bl0 * std::max(0.1f, 1.0f - params_.betaBl * xSq);
    }

    /**
     * @brief Evaluate instantaneous non-linear suspension stiffness Kms(x) [N/m].
     */
    [[nodiscard]] inline float computeKms(float disp) const noexcept {
        if (params_.curves != nullptr) return params_.Kms0 - params_.kmsSuspension + curveState(disp).kSusp;
        const float xSq = disp * disp;
        const float xQuad = xSq * xSq;
        return params_.Kms0 * (1.0f + params_.betaKms * xSq + params_.gammaKms * xQuad);
    }

    /**
     * @brief Evaluate instantaneous non-linear voice coil inductance Le(x) [H].
     */
    [[nodiscard]] inline float computeLe(float disp) const noexcept {
        if (params_.curves != nullptr) return curveState(disp).le;
        return params_.Le0 * std::max(0.2f, 1.0f - params_.betaLe * disp);
    }

private:
    struct CurveState {
        float bl, dbl, kSusp, dkSusp, le, dle;
    };

    [[nodiscard]] inline CurveState curveState(float x) const noexcept {
        const auto& c = *params_.curves;
        const auto b = c.blAt(x);
        const auto k = c.kmsAt(x);
        const auto l = c.leAt(x);
        const float blv = params_.Bl0 * std::max(0.05f, b.f);
        const float dbl = b.f > 0.05f ? params_.Bl0 * b.df : 0.0f;
        return { blv, dbl, params_.kmsSuspension * k.f, params_.kmsSuspension * k.df,
                 params_.Le0 * std::max(0.2f, l.f), l.f > 0.2f ? params_.Le0 * l.df : 0.0f };
    }

    struct CurveDeriv {
        float di, dv, dx;
    };

    [[nodiscard]] inline CurveDeriv evalCurves(float i, float v, float x, float u, float re) const noexcept {
        const auto c = curveState(x);
        const float kLin = params_.Kms0 - params_.kmsSuspension;
        // Electrical: u = Re i + Le(x) di/dt + i v dLe/dx + Bl(x) v
        const float di = (u - re * i - c.bl * v - i * v * c.dle) / c.le;
        // Mechanical: Mms a = Bl(x) i + 1/2 i^2 dLe/dx - Rms v - (Kbox + Ksusp(x)) x
        const float dv = (c.bl * i + 0.5f * i * i * c.dle - params_.Rms * v - (kLin + c.kSusp) * x) / params_.Mms;
        return { di, dv, v };
    }

    inline float processCurves(float u) noexcept {
        const float h = dt_;
        const float re = computeRe();
        const auto k1 = evalCurves(i_, v_, x_, u, re);
        const auto k2 = evalCurves(i_ + 0.5f * h * k1.di, v_ + 0.5f * h * k1.dv, x_ + 0.5f * h * k1.dx, u, re);
        const auto k3 = evalCurves(i_ + 0.5f * h * k2.di, v_ + 0.5f * h * k2.dv, x_ + 0.5f * h * k2.dx, u, re);
        const auto k4 = evalCurves(i_ + h * k3.di, v_ + h * k3.dv, x_ + h * k3.dx, u, re);
        constexpr float inv6 = 1.0f / 6.0f;
        i_ += h * inv6 * (k1.di + 2.0f * k2.di + 2.0f * k3.di + k4.di);
        v_ += h * inv6 * (k1.dv + 2.0f * k2.dv + 2.0f * k3.dv + k4.dv);
        x_ += h * inv6 * (k1.dx + 2.0f * k2.dx + 2.0f * k3.dx + k4.dx);
        if (!std::isfinite(i_) || !std::isfinite(v_) || !std::isfinite(x_)) [[unlikely]] {
            i_ = v_ = x_ = 0.0f;
        }
        const auto e = evalCurves(i_, v_, x_, u, re);
        a_ = e.dv;
        const auto c = curveState(x_);
        backEMF_ = c.bl * v_;
        // Everything beyond the amplifier's own Re0 + Le0 di/dt: Bl(x) v, flux motion, the resistance
        // rise and the inductance difference (Le(x) - Le0) di/dt.
        couplingEMF_ = backEMF_ + i_ * v_ * c.dle + (re - params_.Re0) * i_ + (c.le - params_.Le0) * e.di;

        // Linear-equivalent drive: the force on the moving mass beyond the linear driver's is mapped
        // back through the linear motor. F = Bl i + 1/2 i^2 Le' - (Ksusp(x) - Ksusp0) x,
        // i_lin = F / Bl0, u_lin = Re0 i_lin + Le0 di_lin/dt + Bl0 v.
        const float k0 = params_.kmsSuspension;
        const float force = c.bl * i_ + 0.5f * i_ * i_ * c.dle - (c.kSusp - k0) * x_;
        const float dForce = c.dbl * v_ * i_ + c.bl * e.di + c.dle * i_ * e.di - (c.dkSusp * x_ + c.kSusp - k0) * v_;
        const float invBl0 = 1.0f / params_.Bl0;
        acousticDrive_ = params_.Re0 * force * invBl0 + params_.Le0 * dForce * invBl0 + params_.Bl0 * v_;

        // Two-node thermal network: coil (Rth, tauTh) -> motor (RthMagnet, tauMagnet) -> ambient.
        // Double precision: per-sample increments of the minutes-long motor node are far below float
        // resolution of the accumulated temperature.
        const double pDiss = double(i_) * double(i_) * double(re);
        const double rv = std::max(double(params_.Rth), 1.0e-6);
        const double cv = double(params_.tauTh) / rv;
        const double toMagnet = (coilTemp_ - magnetTemp_) / rv;
        coilTemp_ = std::max(0.0, coilTemp_ + double(dt_) * (pDiss - toMagnet) / cv);
        if (params_.RthMagnet > 0.0f) {
            const double cm = double(params_.tauMagnet) / double(params_.RthMagnet);
            magnetTemp_ = std::max(0.0, magnetTemp_ + double(dt_) * (toMagnet - magnetTemp_ / double(params_.RthMagnet)) / cm);
        }
        tempRise_ = float(coilTemp_);
        magnetRise_ = float(magnetTemp_);
        constexpr float kPressureScale = 0.02f;
        return a_ * kPressureScale;
    }

    struct Derivatives {
        float di;
        float dv;
        float dx;
    };

    [[nodiscard]] inline Derivatives evalDerivatives(float iState, float vState, float xState, float uIn, float re) const noexcept {
        const float bl = computeBl(xState);
        const float kms = computeKms(xState);
        const float le = computeLe(xState);

        const float di = (uIn - re * iState - bl * vState) / le;
        const float dv = (bl * iState - params_.Rms * vState - kms * xState) / params_.Mms;
        const float dx = vState;

        return { di, dv, dx };
    }

    inline void rk4Step(float uIn, float h) noexcept {
        const float re = computeRe();

        // k1
        const auto k1 = evalDerivatives(i_, v_, x_, uIn, re);

        // k2
        const float i2 = i_ + 0.5f * h * k1.di;
        const float v2 = v_ + 0.5f * h * k1.dv;
        const float x2 = x_ + 0.5f * h * k1.dx;
        const auto k2 = evalDerivatives(i2, v2, x2, uIn, re);

        // k3
        const float i3 = i_ + 0.5f * h * k2.di;
        const float v3 = v_ + 0.5f * h * k2.dv;
        const float x3 = x_ + 0.5f * h * k2.dx;
        const auto k3 = evalDerivatives(i3, v3, x3, uIn, re);

        // k4
        const float i4 = i_ + h * k3.di;
        const float v4 = v_ + h * k3.dv;
        const float x4 = x_ + h * k3.dx;
        const auto k4 = evalDerivatives(i4, v4, x4, uIn, re);

        // Update state
        const float inv6 = 1.0f / 6.0f;
        i_ += h * inv6 * (k1.di + 2.0f * k2.di + 2.0f * k3.di + k4.di);
        v_ += h * inv6 * (k1.dv + 2.0f * k2.dv + 2.0f * k3.dv + k4.dv);
        x_ += h * inv6 * (k1.dx + 2.0f * k2.dx + 2.0f * k3.dx + k4.dx);

        // Store instantaneous acceleration for pressure output
        const auto endDeriv = evalDerivatives(i_, v_, x_, uIn, re);
        a_ = endDeriv.dv;
    }

    KlippelParameters params_{};
    double sampleRate_ = 48000.0;
    float dt_ = 1.0f / 48000.0f;

    // State variables
    float i_ = 0.0f;         // Voice coil current [A]
    float v_ = 0.0f;         // Voice coil velocity [m/s]
    float x_ = 0.0f;         // Voice coil displacement [m]
    float a_ = 0.0f;         // Membrane acceleration [m/s^2]
    float tempRise_ = 0.0f;  // Voice coil temperature rise deltaT [K]
    float backEMF_ = 0.0f;   // Back-EMF [V]
    float magnetRise_ = 0.0f;   // Motor temperature rise [K]
    double coilTemp_ = 0.0, magnetTemp_ = 0.0; // thermal network state (curves path)
    float couplingEMF_ = 0.0f;  // EMF seen by the amplifier's fixed Re0/Le0 coil model [V]
    float acousticDrive_ = 0.0f; // Linear-equivalent drive voltage [V]
};

} // namespace dsp::speaker
