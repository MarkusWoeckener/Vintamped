#pragma once

#include "WDFNode.h"
#include <algorithm>

namespace dsp::wdf {

/**
 * @brief 3-Port Series Adaptor with adapted (reflection-free) parent Port 3.
 * 
 * Port 1: Child Node 1 (R1)
 * Port 2: Child Node 2 (R2)
 * Port 3: Parent adapted port: R3 = R1 + R2
 * 
 * Scattering relations:
 *  gamma1 = R1 / R3, gamma2 = R2 / R3
 *  b3 = -(a1 + a2)
 *  b1 = a1 - gamma1 * (a1 + a2 + a3)
 *  b2 = a2 - gamma2 * (a1 + a2 + a3)
 */
class SeriesAdaptor : public WDFNode {
public:
    SeriesAdaptor() noexcept = default;
    SeriesAdaptor(WDFNode& p1, WDFNode& p2) noexcept : port1_(&p1), port2_(&p2) {}

    inline void connect(WDFNode& p1, WDFNode& p2) noexcept {
        port1_ = &p1;
        port2_ = &p2;
    }

    void prepare(double sampleRate) noexcept override {
        if (port1_) port1_->prepare(sampleRate);
        if (port2_) port2_->prepare(sampleRate);
        updatePortResistances();
    }

    inline void updatePortResistances() noexcept {
        const float r1 = port1_ ? port1_->getR() : 1.0e-3f;
        const float r2 = port2_ ? port2_->getR() : 1.0e-3f;
        const float r3 = r1 + r2;
        setR(r3);
        gamma1_ = r1 / r3;
        gamma2_ = r2 / r3;
    }

    void reset() noexcept override {
        WDFNode::reset();
        a1_ = 0.0f;
        a2_ = 0.0f;
        if (port1_) port1_->reset();
        if (port2_) port2_->reset();
    }

    float reflected() noexcept override {
        a1_ = port1_ ? port1_->reflected() : 0.0f;
        a2_ = port2_ ? port2_->reflected() : 0.0f;
        b = -(a1_ + a2_);
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
        const float aSum = a1_ + a2_ + a;
        const float b1 = a1_ - gamma1_ * aSum;
        const float b2 = a2_ - gamma2_ * aSum;
        if (port1_) port1_->incident(b1);
        if (port2_) port2_->incident(b2);
    }

private:
    WDFNode* port1_ = nullptr;
    WDFNode* port2_ = nullptr;
    float gamma1_ = 0.5f;
    float gamma2_ = 0.5f;
    float a1_ = 0.0f;
    float a2_ = 0.0f;
};

/**
 * @brief 3-Port Parallel Adaptor with adapted (reflection-free) parent Port 3.
 * 
 * Port 1: Child Node 1 (G1 = 1/R1)
 * Port 2: Child Node 2 (G2 = 1/R2)
 * Port 3: Parent adapted port: G3 = G1 + G2, R3 = 1/G3 = (R1*R2)/(R1+R2)
 * 
 * Scattering relations:
 *  gamma1 = G1 / G3 = R2 / (R1 + R2)
 *  gamma2 = G2 / G3 = R1 / (R1 + R2)
 *  b3 = gamma1 * a1 + gamma2 * a2
 *  b1 = b3 + (a3 - a1)
 *  b2 = b3 + (a3 - a2)
 */
class ParallelAdaptor : public WDFNode {
public:
    ParallelAdaptor() noexcept = default;
    ParallelAdaptor(WDFNode& p1, WDFNode& p2) noexcept : port1_(&p1), port2_(&p2) {}

    inline void connect(WDFNode& p1, WDFNode& p2) noexcept {
        port1_ = &p1;
        port2_ = &p2;
    }

    void prepare(double sampleRate) noexcept override {
        if (port1_) port1_->prepare(sampleRate);
        if (port2_) port2_->prepare(sampleRate);
        updatePortResistances();
    }

    inline void updatePortResistances() noexcept {
        const float g1 = port1_ ? port1_->getG() : 1.0e-3f;
        const float g2 = port2_ ? port2_->getG() : 1.0e-3f;
        const float g3 = g1 + g2;
        const float r3 = (g3 > 1.0e-12f) ? (1.0f / g3) : 1.0e12f;
        setR(r3);
        gamma1_ = g1 / g3;
        gamma2_ = g2 / g3;
    }

    void reset() noexcept override {
        WDFNode::reset();
        a1_ = 0.0f;
        a2_ = 0.0f;
        if (port1_) port1_->reset();
        if (port2_) port2_->reset();
    }

    float reflected() noexcept override {
        a1_ = port1_ ? port1_->reflected() : 0.0f;
        a2_ = port2_ ? port2_->reflected() : 0.0f;
        b = gamma1_ * a1_ + gamma2_ * a2_;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
        const float b1 = b + (a - a1_);
        const float b2 = b + (a - a2_);
        if (port1_) port1_->incident(b1);
        if (port2_) port2_->incident(b2);
    }

private:
    WDFNode* port1_ = nullptr;
    WDFNode* port2_ = nullptr;
    float gamma1_ = 0.5f;
    float gamma2_ = 0.5f;
    float a1_ = 0.0f;
    float a2_ = 0.0f;
};

/**
 * @brief 2-Port Polarity Inverter (Ideal Transformer with 1:-1 ratio).
 * 
 * b2 = -a1, b1 = -a2
 */
class PolarityInverter : public WDFNode {
public:
    PolarityInverter() noexcept = default;
    explicit PolarityInverter(WDFNode& p1) noexcept : port1_(&p1) {}

    inline void connect(WDFNode& p1) noexcept {
        port1_ = &p1;
    }

    void prepare(double sampleRate) noexcept override {
        if (port1_) {
            port1_->prepare(sampleRate);
            setR(port1_->getR());
        }
    }

    void reset() noexcept override {
        WDFNode::reset();
        if (port1_) port1_->reset();
    }

    float reflected() noexcept override {
        b = port1_ ? -port1_->reflected() : 0.0f;
        return b;
    }

    void incident(float aVal) noexcept override {
        a = aVal;
        if (port1_) port1_->incident(-aVal);
    }

private:
    WDFNode* port1_ = nullptr;
};

} // namespace dsp::wdf
