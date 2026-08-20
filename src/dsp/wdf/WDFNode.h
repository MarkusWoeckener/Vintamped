#pragma once

#include <concepts>
#include <cstddef>
#include <numbers>

namespace dsp::wdf {

/**
 * @brief Base class for Wave Digital Filter (WDF) components.
 * 
 * Implements wave variables:
 *  - a: incident (incoming) wave
 *  - b: reflected (outgoing) wave
 *  - R: port resistance (Ohms)
 *  - G: port conductance (1/R, Siemens)
 * 
 * Physical relations:
 *  - Voltage: v = (a + b) / 2
 *  - Current: i = (a - b) / (2 * R) = (a - b) * G / 2
 */
class WDFNode {
public:
    virtual ~WDFNode() = default;

    /**
     * @brief Prepare the node for processing at a given sample rate.
     */
    virtual void prepare([[maybe_unused]] double sampleRate) noexcept {}

    /**
     * @brief Reset internal states (energy storage, delays).
     */
    virtual void reset() noexcept {
        a = 0.0f;
        b = 0.0f;
    }

    /**
     * @brief Calculate and return the reflected wave (b) from this port.
     */
    virtual float reflected() noexcept = 0;

    /**
     * @brief Set the incident wave (a) into this port and propagate down if adaptor.
     */
    virtual void incident(float aVal) noexcept = 0;

    // --- Wave and Physical Property Accessors ---

    [[nodiscard]] inline float getReflectedWave() const noexcept { return b; }
    [[nodiscard]] inline float getIncidentWave() const noexcept { return a; }

    inline void setIncidentWave(float aVal) noexcept { incident(aVal); }

    [[nodiscard]] inline float getR() const noexcept { return R; }
    [[nodiscard]] inline float getG() const noexcept { return G; }

    inline void setR(float resistance) noexcept {
        R = resistance;
        G = (resistance > 1.0e-12f) ? (1.0f / resistance) : 1.0e12f;
    }

    /**
     * @brief Get physical port voltage v = (a + b) / 2
     */
    [[nodiscard]] inline float getVoltage() const noexcept {
        return 0.5f * (a + b);
    }

    /**
     * @brief Get physical port current i = (a - b) * G / 2
     */
    [[nodiscard]] inline float getCurrent() const noexcept {
        return 0.5f * (a - b) * G;
    }

protected:
    float a = 0.0f;
    float b = 0.0f;
    float R = 1.0e-3f;
    float G = 1.0e3f;
};

// --- C++20 Concept for WDF Elements ---
template <typename T>
concept WDFElement = std::derived_from<T, WDFNode> || requires(T t, float val, double sr) {
    { t.prepare(sr) } -> std::same_as<void>;
    { t.reset() } -> std::same_as<void>;
    { t.reflected() } -> std::convertible_to<float>;
    { t.incident(val) } -> std::same_as<void>;
    { t.getVoltage() } -> std::convertible_to<float>;
    { t.getCurrent() } -> std::convertible_to<float>;
    { t.getR() } -> std::convertible_to<float>;
    { t.getG() } -> std::convertible_to<float>;
};

} // namespace dsp::wdf
