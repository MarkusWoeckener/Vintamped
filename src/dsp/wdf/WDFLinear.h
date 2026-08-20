#pragma once

#include "WDFNode.h"
#include "WDFAdaptors.h"
#include <algorithm>
#include <cmath>

namespace dsp::wdf {

/**
 * @brief Linear Resistor with resistance R.
 * 
 * Wave equation: b = 0 (reflection-free at its own port resistance).
 */
class Resistor : public WDFNode {
public:
    explicit Resistor(float resistance = 1000.0f) noexcept
        : resistance_(resistance) {
        setR(resistance_);
    }

    inline void setResistance(float resistance) noexcept {
        resistance_ = std::max(resistance, 1.0e-6f);
        setR(resistance_);
    }

    [[nodiscard]] inline float getResistance() const noexcept {
        return resistance_;
    }

    void prepare([[maybe_unused]] double sampleRate) noexcept override {
        setR(resistance_);
    }

    void reset() noexcept override {
        WDFNode::reset();
    }

    float reflected() noexcept override {
        b = 0.0f;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
    }

private:
    float resistance_ = 1000.0f;
};

/**
 * @brief Linear Capacitor with capacitance C.
 * 
 * Discretized via bilinear transform / trapezoidal integration:
 * Port resistance: R_C = T / (2 * C) = 1 / (2 * C * fs)
 * Wave equation: b[n] = a[n-1]
 */
class Capacitor : public WDFNode {
public:
    Capacitor(float capacitance = 1.0e-6f, double sampleRate = 48000.0) noexcept
        : capacitance_(capacitance), sampleRate_(sampleRate) {
        updateResistance();
    }

    inline void setCapacitance(float capacitance) noexcept {
        capacitance_ = std::max(capacitance, 1.0e-15f);
        updateResistance();
    }

    [[nodiscard]] inline float getCapacitance() const noexcept {
        return capacitance_;
    }

    void prepare(double sampleRate) noexcept override {
        sampleRate_ = sampleRate;
        updateResistance();
    }

    void reset() noexcept override {
        WDFNode::reset();
        state_ = 0.0f;
    }

    float reflected() noexcept override {
        b = state_;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
        state_ = aVal;
    }

    [[nodiscard]] inline float getState() const noexcept {
        return state_;
    }

private:
    inline void updateResistance() noexcept {
        if (capacitance_ > 0.0f && sampleRate_ > 0.0) {
            setR(static_cast<float>(1.0 / (2.0 * static_cast<double>(capacitance_) * sampleRate_)));
        }
    }

    float capacitance_ = 1.0e-6f;
    double sampleRate_ = 48000.0;
    float state_ = 0.0f;
};

/**
 * @brief Linear Inductor with inductance L.
 * 
 * Discretized via bilinear transform / trapezoidal integration:
 * Port resistance: R_L = (2 * L) / T = 2 * L * fs
 * Wave equation: b[n] = -a[n-1]
 */
class Inductor : public WDFNode {
public:
    Inductor(float inductance = 1.0e-3f, double sampleRate = 48000.0) noexcept
        : inductance_(inductance), sampleRate_(sampleRate) {
        updateResistance();
    }

    inline void setInductance(float inductance) noexcept {
        inductance_ = std::max(inductance, 1.0e-12f);
        updateResistance();
    }

    [[nodiscard]] inline float getInductance() const noexcept {
        return inductance_;
    }

    void prepare(double sampleRate) noexcept override {
        sampleRate_ = sampleRate;
        updateResistance();
    }

    void reset() noexcept override {
        WDFNode::reset();
        state_ = 0.0f;
    }

    float reflected() noexcept override {
        b = -state_;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
        state_ = aVal;
    }

    [[nodiscard]] inline float getState() const noexcept {
        return state_;
    }

private:
    inline void updateResistance() noexcept {
        if (sampleRate_ > 0.0) {
            setR(static_cast<float>(2.0 * static_cast<double>(inductance_) * sampleRate_));
        }
    }

    float inductance_ = 1.0e-3f;
    double sampleRate_ = 48000.0;
    float state_ = 0.0f;
};

/**
 * @brief Potentiometer with total resistance and wiper position alpha in [0, 1].
 * 
 * Provides:
 *  - R1 = alpha * totalResistance (wiper to terminal 1)
 *  - R2 = (1 - alpha) * totalResistance (wiper to terminal 2)
 * Can also act as variable resistor with port resistance R = R1.
 */
class Potentiometer : public WDFNode {
public:
    Potentiometer(float totalResistance = 10000.0f, float alpha = 0.5f) noexcept
        : totalResistance_(totalResistance), alpha_(std::clamp(alpha, 1.0e-6f, 1.0f - 1.0e-6f)) {
        setR(getR1());
    }

    inline void setTotalResistance(float totalResistance) noexcept {
        totalResistance_ = std::max(totalResistance, 1.0e-3f);
        setR(getR1());
    }

    inline void setAlpha(float alpha) noexcept {
        alpha_ = std::clamp(alpha, 1.0e-6f, 1.0f - 1.0e-6f);
        setR(getR1());
    }

    [[nodiscard]] inline float getAlpha() const noexcept { return alpha_; }
    [[nodiscard]] inline float getTotalResistance() const noexcept { return totalResistance_; }

    [[nodiscard]] inline float getR1() const noexcept {
        return std::max(totalResistance_ * alpha_, 1.0e-3f);
    }

    [[nodiscard]] inline float getR2() const noexcept {
        return std::max(totalResistance_ * (1.0f - alpha_), 1.0e-3f);
    }

    void prepare([[maybe_unused]] double sampleRate) noexcept override {
        setR(getR1());
    }

    void reset() noexcept override {
        WDFNode::reset();
    }

    float reflected() noexcept override {
        b = 0.0f;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
    }

private:
    float totalResistance_ = 10000.0f;
    float alpha_ = 0.5f;
};

/**
 * @brief Resistive Voltage Source with source voltage Vs and internal resistance Rs.
 * 
 * Wave equation: b = Vs (at port resistance R = Rs).
 */
class ResistiveVoltageSource : public WDFNode {
public:
    ResistiveVoltageSource(float Vs = 0.0f, float Rs = 100.0f) noexcept
        : Vs_(Vs), Rs_(Rs) {
        setR(Rs_);
    }

    inline void setVoltage(float vs) noexcept {
        Vs_ = vs;
    }

    inline void setSourceResistance(float rs) noexcept {
        Rs_ = std::max(rs, 1.0e-6f);
        setR(Rs_);
    }

    [[nodiscard]] inline float getSourceVoltage() const noexcept { return Vs_; }
    [[nodiscard]] inline float getSourceResistance() const noexcept { return Rs_; }

    void prepare([[maybe_unused]] double sampleRate) noexcept override {
        setR(Rs_);
    }

    void reset() noexcept override {
        WDFNode::reset();
    }

    float reflected() noexcept override {
        b = Vs_;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
    }

private:
    float Vs_ = 0.0f;
    float Rs_ = 100.0f;
};

/**
 * @brief Ideal Voltage Source (Root element / Boundary condition).
 * 
 * When connected at root to an adapted port:
 * Kirchhoff condition: v = Vs => (a + b) / 2 = Vs => b = 2 * Vs - a.
 */
class IdealVoltageSource : public WDFNode {
public:
    explicit IdealVoltageSource(float Vs = 0.0f) noexcept : Vs_(Vs) {}

    inline void setVoltage(float vs) noexcept {
        Vs_ = vs;
    }

    [[nodiscard]] inline float getVoltageValue() const noexcept { return Vs_; }

    void reset() noexcept override {
        WDFNode::reset();
    }

    float reflected() noexcept override {
        b = 2.0f * Vs_ - a;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
    }

private:
    float Vs_ = 0.0f;
};

/**
 * @brief Ground (Ideal short circuit to 0V).
 * 
 * Wave equation: v = 0 => a + b = 0 => b = -a.
 */
class Ground : public WDFNode {
public:
    Ground() noexcept {
        setR(1.0e-3f);
    }

    void reset() noexcept override {
        WDFNode::reset();
    }

    float reflected() noexcept override {
        b = -a;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
    }
};

} // namespace dsp::wdf
