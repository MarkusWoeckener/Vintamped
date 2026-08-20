#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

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
        backEMF_ = 0.0f;
    }

    void setParameters(const KlippelParameters& params) noexcept {
        params_ = params;
    }

    [[nodiscard]] const KlippelParameters& getParameters() const noexcept {
        return params_;
    }

    /**
     * @brief Process a single audio sample with input voltage uIn (Volts).
     * @return Acoustic pressure p(t) proportional to cone acceleration dv/dt.
     */
    [[nodiscard]] inline float processSample(float uIn) noexcept {
        // Runge-Kutta 4th Order (RK4) integration with 2 substeps for high numerical stability
        const float halfDt = dt_ * 0.5f;

        rk4Step(uIn, halfDt);
        rk4Step(uIn, halfDt);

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
        const float xSq = disp * disp;
        return params_.Bl0 * std::max(0.1f, 1.0f - params_.betaBl * xSq);
    }

    /**
     * @brief Evaluate instantaneous non-linear suspension stiffness Kms(x) [N/m].
     */
    [[nodiscard]] inline float computeKms(float disp) const noexcept {
        const float xSq = disp * disp;
        const float xQuad = xSq * xSq;
        return params_.Kms0 * (1.0f + params_.betaKms * xSq + params_.gammaKms * xQuad);
    }

    /**
     * @brief Evaluate instantaneous non-linear voice coil inductance Le(x) [H].
     */
    [[nodiscard]] inline float computeLe(float disp) const noexcept {
        return params_.Le0 * std::max(0.2f, 1.0f - params_.betaLe * disp);
    }

private:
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
};

} // namespace dsp::speaker
