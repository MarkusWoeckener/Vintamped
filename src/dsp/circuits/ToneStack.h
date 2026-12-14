#pragma once

#include "dsp/wdf/WDFNode.h"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace dsp::circuits {

/**
 * @brief Tone stack circuit topology configuration.
 */
enum class ToneStackType {
    Brit,       // Lead Plexi style (33k slope, 470pF treble, 22nF/22nF bass/mid, 250k treble, 25k mid)
    BritLead,         // JCM800 2203 1981 factory schematic (33k slope, 470pF treble, 22nF/22nF bass/mid, 220k treble, 22k mid)
    BritKT66,       // JTM45 / Bluesbreaker style (56k slope, 250pF treble, 22nF/22nF bass/mid)
    Tweed,         // 5F6-A Bassman / Twin style (56k slope, 250pF treble, 20nF/20nF bass/mid)
    ClassA30,            // AC30 Top Boost style (100k slope, 47pF treble, 22nF/22nF bass/mid, 1M treble, 10k mid)
    Blackface       // Fender AB763 Deluxe Reverb (100k slope, 250pF treble, 100nF bass, 47nF mid)
};

/**
 * @brief Classic 3-Band FMV (Fender / Marshall / Vox / Blackface) Passive Tone Stack.
 * 
 * Exact analytical continuous-time FMV network transfer function (Yeh & Smith DAFx)
 * discretized via Bilinear Transform: Zero-Heap in audio path, zero latency, unconditionally stable Direct Form II Transposed.
 */
class ToneStack {
public:
    explicit ToneStack(ToneStackType type = ToneStackType::Brit) noexcept
        : type_(type) {
        applyTypePreset();
        updateCoefficients();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateCoefficients();
        reset();
    }

    void reset() noexcept {
        s1_ = 0.0f;
        s2_ = 0.0f;
        s3_ = 0.0f;
    }

    /**
     * @brief Set Treble control position (0.0 to 1.0).
     */
    inline void setTreble(float val) noexcept {
        treble_ = std::clamp(val, 0.0f, 1.0f);
        updateCoefficients();
    }

    /**
     * @brief Set Middle control position (0.0 to 1.0).
     */
    inline void setMiddle(float val) noexcept {
        middle_ = std::clamp(val, 0.0f, 1.0f);
        updateCoefficients();
    }

    /**
     * @brief Set Bass control position (0.0 to 1.0).
     */
    inline void setBass(float val) noexcept {
        bass_ = std::clamp(val, 0.0f, 1.0f);
        updateCoefficients();
    }

    /**
     * @brief Set Tone Stack circuit model type.
     */
    inline void setType(ToneStackType type) noexcept {
        type_ = type;
        applyTypePreset();
        updateCoefficients();
    }

    [[nodiscard]] inline float getTreble() const noexcept { return treble_; }
    [[nodiscard]] inline float getMiddle() const noexcept { return middle_; }
    [[nodiscard]] inline float getBass() const noexcept { return bass_; }
    [[nodiscard]] inline ToneStackType getType() const noexcept { return type_; }

    /**
     * @brief Process a single audio sample (Zero-Heap, inline, noexcept).
     * Direct Form II Transposed filter structure.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        const double in = static_cast<double>(vIn);
        const double out = b0_ * in + s1_;
        s1_ = b1_ * in - a1_ * out + s2_;
        s2_ = b2_ * in - a2_ * out + s3_;
        s3_ = b3_ * in - a3_ * out;
        return static_cast<float>(out);
    }

private:
    void applyTypePreset() noexcept {
        switch (type_) {
            case ToneStackType::Brit:
                rSlope_ = 33000.0f;
                cTreble_ = 470.0e-12f;
                cBass_ = 22.0e-9f;
                cMid_ = 22.0e-9f;
                rTreble_ = 250000.0f;
                rBass_ = 1000000.0f;
                rMid_ = 25000.0f;
                break;

            case ToneStackType::BritLead:
                // After the Marshall JCM800 2203/2204 (drawing 1 24-4-81 SG; designators of the 2203/2204 STD Preamp iss. 4 19-5-88):
                // R15 33k slope, C10 470p, VR3 220k lin Treble, C11 22n, VR5 1M log Bass, C12 22n, VR4 22k lin Middle
                rSlope_ = 33000.0f;
                cTreble_ = 470.0e-12f;
                cBass_ = 22.0e-9f;
                cMid_ = 22.0e-9f;
                rTreble_ = 220000.0f;
                rBass_ = 1000000.0f;
                rMid_ = 22000.0f;
                break;

            case ToneStackType::BritKT66:
                rSlope_ = 56000.0f;
                cTreble_ = 250.0e-12f;
                cBass_ = 22.0e-9f;
                cMid_ = 22.0e-9f;
                rTreble_ = 250000.0f;
                rBass_ = 1000000.0f;
                rMid_ = 25000.0f;
                break;

            case ToneStackType::Tweed:
                rSlope_ = 56000.0f;
                cTreble_ = 250.0e-12f;
                cBass_ = 20.0e-9f;
                cMid_ = 20.0e-9f;
                rTreble_ = 250000.0f;
                rBass_ = 1000000.0f;
                rMid_ = 25000.0f;
                break;

            case ToneStackType::ClassA30:
                rSlope_ = 100000.0f;
                cTreble_ = 47.0e-12f;
                cBass_ = 22.0e-9f;
                cMid_ = 22.0e-9f;
                rTreble_ = 1000000.0f;
                rBass_ = 1000000.0f;
                rMid_ = 10000.0f;
                break;

            case ToneStackType::Blackface:
                rSlope_ = 100000.0f;
                cTreble_ = 250.0e-12f;
                cBass_ = 100.0e-9f;
                cMid_ = 47.0e-9f;
                rTreble_ = 250000.0f;
                rBass_ = 250000.0f;
                rMid_ = 6800.0f; // Deluxe Reverb fixed 6.8 kOhm mid resistor to ground (no 10k pot like Twin)
                break;
        }
    }

    /**
     * @brief Compute discrete filter coefficients from exact Yeh & Smith continuous transfer function.
     */
    void updateCoefficients() noexcept {
        // Authentic Audio Log Taper for Vox 1M Treble pot, linear for FMV
        const double l = (type_ == ToneStackType::ClassA30)
            ? static_cast<double>(std::clamp(treble_ * treble_ * treble_, 0.001f, 0.999f))
            : static_cast<double>(std::clamp(treble_, 0.001f, 0.999f));
        // Authentic Audio Log Taper for Bass pot (~12.5% at 12 o'clock / 0.5)
        const double k = static_cast<double>(std::clamp(bass_ * bass_ * bass_, 0.0001f, 0.9999f));
        const double m = static_cast<double>(std::clamp(middle_, 0.001f, 0.999f));

        const double C1 = static_cast<double>(cTreble_);
        const double C2 = static_cast<double>(cBass_);
        const double C3 = static_cast<double>(cMid_);

        const double R1 = static_cast<double>(rSlope_);
        const double R2 = static_cast<double>(rBass_);
        const double R3 = static_cast<double>(rMid_);
        const double R4 = static_cast<double>(rTreble_);

        double B3, B2, B1, B0;
        double A3, A2, A1, A0;

        if (type_ == ToneStackType::Blackface) {
            // Physical Fender AB763 circuit simulation:
            // Driven by V1a plate output impedance (rp || Ra ~ 38.5k)
            // Loaded by 1M Volume Potentiometer (RL = 1M)
            constexpr double Rs = 38500.0;
            constexpr double RL = 1000000.0;

            // Authentic 250k Audio Log Taper (~12.5% at 12 o'clock)
            const double t = std::clamp(l * l * l, 0.001, 0.999);   // 250k Audio treble control
            const double l_b = k;                                   // 250k Audio bass control
            const double m_m = 1.0;                                // Deluxe Reverb fixed 6.8k mid resistor to ground

            const double t2 = t * t;
            const double l2 = l_b * l_b;
            const double R1_2 = R4 * R4; // rTreble_
            const double R2_2 = R2 * R2; // rBass_

            // Exact continuous-time numerator polynomial N(s) = B3*s^3 + B2*s^2 + B1*s
            B3 = C1 * C2 * C3 * R2 * RL * (R4 * R3 * m_m + R4 * R1 * t - R2 * R3 * l2 * m_m + R2 * R3 * l_b * m_m - R2 * R1 * l2 + R2 * R1 * l_b + R3 * R1 * m_m);
            B2 = -RL * (C1 * C2 * R4 * R2 * l_b * t - C1 * C2 * R4 * R2 * l_b - C1 * C2 * R4 * R2 * t - C1 * C2 * R4 * R3 * m_m - C1 * C2 * R4 * R1 * t + C1 * C2 * R2_2 * l2 - C1 * C2 * R2_2 * l_b + C1 * C2 * R2 * R3 * l_b * m_m - C1 * C2 * R2 * R3 * m_m - C1 * C2 * R2 * R1 * l_b - C1 * C2 * R3 * R1 * m_m - C1 * C3 * R4 * R3 * m_m - C1 * C3 * R4 * R1 * t - C1 * C3 * R2 * R3 * l_b * m_m - C1 * C3 * R2 * R1 * l_b - C1 * C3 * R3 * R1 * m_m - C2 * C3 * R2 * R3 * m_m);
            B1 = RL * (C1 * R4 * t + C1 * R2 * l_b + C1 * R3 * m_m + C2 * R2 * l_b + C2 * R3 * m_m + C3 * R3 * m_m);
            B0 = 0.0;

            // Exact continuous-time denominator polynomial D(s) = A3*s^3 + A2*s^2 + A1*s + A0
            A3 = -C1 * C2 * C3 * R2 * (R1_2 * R3 * m_m * t2 - R1_2 * R3 * m_m * t + R1_2 * R1 * t2 - R1_2 * R1 * t + R1_2 * Rs * t2 - R1_2 * Rs * t - R4 * R2 * R3 * l2 * m_m * t + R4 * R2 * R3 * l2 * m_m + R4 * R2 * R3 * l_b * m_m * t - R4 * R2 * R3 * l_b * m_m - R4 * R2 * R1 * l2 * t + R4 * R2 * R1 * l2 + R4 * R2 * R1 * l_b * t - R4 * R2 * R1 * l_b - R4 * R2 * Rs * l2 * t + R4 * R2 * Rs * l2 + R4 * R2 * Rs * l_b * t - R4 * R2 * Rs * l_b + R4 * R3 * R1 * m_m * t - R4 * R3 * R1 * m_m - R4 * R3 * RL * m_m - R4 * R3 * Rs * m_m - R4 * R1 * RL - R4 * R1 * Rs * t - R4 * RL * Rs + R2 * R3 * RL * l2 * m_m - R2 * R3 * RL * l_b * m_m + R2 * R3 * Rs * l2 * m_m - R2 * R3 * Rs * l_b * m_m + R2 * R1 * RL * l2 - R2 * R1 * RL * l_b + R2 * R1 * Rs * l2 - R2 * R1 * Rs * l_b + R2 * RL * Rs * l2 - R2 * RL * Rs * l_b - R3 * R1 * RL * m_m - R3 * R1 * Rs * m_m - R1 * RL * Rs);
            A2 = -(C1 * C2 * R1_2 * R2 * t2 - C1 * C2 * R1_2 * R2 * t + C1 * C2 * R1_2 * R3 * m_m * t2 - C1 * C2 * R1_2 * R3 * m_m * t + C1 * C2 * R1_2 * R1 * t2 - C1 * C2 * R1_2 * R1 * t + C1 * C2 * R1_2 * Rs * t2 - C1 * C2 * R1_2 * Rs * t - C1 * C2 * R4 * R2_2 * l2 * t + C1 * C2 * R4 * R2_2 * l2 + C1 * C2 * R4 * R2_2 * l_b * t - C1 * C2 * R4 * R2_2 * l_b - C1 * C2 * R4 * R2 * R3 * l_b * m_m * t + C1 * C2 * R4 * R2 * R3 * l_b * m_m + C1 * C2 * R4 * R2 * R3 * m_m * t - C1 * C2 * R4 * R2 * R3 * m_m + C1 * C2 * R4 * R2 * R1 * l_b * t - C1 * C2 * R4 * R2 * R1 * l_b - C1 * C2 * R4 * R2 * RL + C1 * C2 * R4 * R2 * Rs * l_b * t - C1 * C2 * R4 * R2 * Rs * l_b - C1 * C2 * R4 * R2 * Rs * t + C1 * C2 * R4 * R3 * R1 * m_m * t - C1 * C2 * R4 * R3 * R1 * m_m - C1 * C2 * R4 * R3 * RL * m_m - C1 * C2 * R4 * R3 * Rs * m_m - C1 * C2 * R4 * R1 * RL - C1 * C2 * R4 * R1 * Rs * t - C1 * C2 * R4 * RL * Rs + C1 * C2 * R2_2 * RL * l2 - C1 * C2 * R2_2 * RL * l_b + C1 * C2 * R2_2 * Rs * l2 - C1 * C2 * R2_2 * Rs * l_b + C1 * C2 * R2 * R3 * RL * l_b * m_m - C1 * C2 * R2 * R3 * RL * m_m + C1 * C2 * R2 * R3 * Rs * l_b * m_m - C1 * C2 * R2 * R3 * Rs * m_m - C1 * C2 * R2 * R1 * RL * l_b - C1 * C2 * R2 * R1 * Rs * l_b + C1 * C2 * R2 * RL * Rs * l_b - C1 * C2 * R2 * RL * Rs - C1 * C2 * R3 * R1 * RL * m_m - C1 * C2 * R3 * R1 * Rs * m_m - C1 * C2 * R1 * RL * Rs + C1 * C3 * R1_2 * R3 * m_m * t2 - C1 * C3 * R1_2 * R3 * m_m * t + C1 * C3 * R1_2 * R1 * t2 - C1 * C3 * R1_2 * R1 * t + C1 * C3 * R1_2 * Rs * t2 - C1 * C3 * R1_2 * Rs * t + C1 * C3 * R4 * R2 * R3 * l_b * m_m * t - C1 * C3 * R4 * R2 * R3 * l_b * m_m + C1 * C3 * R4 * R2 * R1 * l_b * t - C1 * C3 * R4 * R2 * R1 * l_b + C1 * C3 * R4 * R2 * Rs * l_b * t - C1 * C3 * R4 * R2 * Rs * l_b + C1 * C3 * R4 * R3 * R1 * m_m * t - C1 * C3 * R4 * R3 * R1 * m_m - C1 * C3 * R4 * R3 * RL * m_m - C1 * C3 * R4 * R3 * Rs * m_m - C1 * C3 * R4 * R1 * RL - C1 * C3 * R4 * R1 * Rs * t - C1 * C3 * R4 * RL * Rs - C1 * C3 * R2 * R3 * RL * l_b * m_m - C1 * C3 * R2 * R3 * Rs * l_b * m_m - C1 * C3 * R2 * R1 * RL * l_b - C1 * C3 * R2 * R1 * Rs * l_b - C1 * C3 * R2 * RL * Rs * l_b - C1 * C3 * R3 * R1 * RL * m_m - C1 * C3 * R3 * R1 * Rs * m_m - C1 * C3 * R1 * RL * Rs - C2 * C3 * R4 * R2 * R3 * m_m * t - C2 * C3 * R4 * R2 * R1 * t - C2 * C3 * R4 * R2 * Rs * t + C2 * C3 * R2_2 * R3 * l2 * m_m - C2 * C3 * R2_2 * R3 * l_b * m_m + C2 * C3 * R2_2 * R1 * l2 - C2 * C3 * R2_2 * R1 * l_b + C2 * C3 * R2_2 * Rs * l2 - C2 * C3 * R2_2 * Rs * l_b - C2 * C3 * R2 * R3 * R1 * m_m - C2 * C3 * R2 * R3 * RL * m_m - C2 * C3 * R2 * R3 * Rs * m_m - C2 * C3 * R2 * R1 * RL - C2 * C3 * R2 * RL * Rs);
            A1 = -(C1 * R1_2 * t2 - C1 * R1_2 * t + C1 * R4 * R2 * l_b * t - C1 * R4 * R2 * l_b + C1 * R4 * R3 * m_m * t - C1 * R4 * R3 * m_m - C1 * R4 * RL - C1 * R4 * Rs * t - C1 * R2 * RL * l_b - C1 * R2 * Rs * l_b - C1 * R3 * RL * m_m - C1 * R3 * Rs * m_m - C1 * RL * Rs - C2 * R4 * R2 * t - C2 * R4 * R3 * m_m * t - C2 * R4 * R1 * t - C2 * R4 * Rs * t + C2 * R2_2 * l2 - C2 * R2_2 * l_b + C2 * R2 * R3 * l_b * m_m - C2 * R2 * R3 * m_m - C2 * R2 * R1 * l_b - C2 * R2 * RL - C2 * R2 * Rs * l_b - C2 * R3 * R1 * m_m - C2 * R3 * RL * m_m - C2 * R3 * Rs * m_m - C2 * R1 * RL - C2 * RL * Rs - C3 * R4 * R3 * m_m * t - C3 * R4 * R1 * t - C3 * R4 * Rs * t - C3 * R2 * R3 * l_b * m_m - C3 * R2 * R1 * l_b - C3 * R2 * Rs * l_b - C3 * R3 * R1 * m_m - C3 * R3 * RL * m_m - C3 * R3 * Rs * m_m - C3 * R1 * RL - C3 * RL * Rs);
            A0 = R4 * t + R2 * l_b + R3 * m_m + RL;
        } else if (type_ == ToneStackType::ClassA30) {
            // Physical Vox Top Boost 2-knob passive tone stack circuit simulation:
            // Driven by V2b DC Cathode Follower (RIN ~ 736 Ohm)
            // Loaded by next stage grid leak (RL = 1M Ohm)
            constexpr double RIN = 736.0;
            constexpr double R1_classA30 = 100000.0; // Slope resistor (100k)
            constexpr double R2_classA30 = 10000.0;  // Fixed tail resistor (10k)
            constexpr double RL = 1000000.0;    // Next stage grid leak (1M Ohm)
            // Authentic Vox Top Boost (OS/010 Issue 3 & JMI): Treble pot is 1M Audio Log (Log A)
            // Bass pot is 1M Audio Log (~12.5% at 12 o'clock / 0.5)
            const double RotTreble = std::clamp(l, 0.001, 0.999);
            const double RotBass = k;

            const double RT2 = R4 * RotTreble;
            const double RT1 = R4 * (1.0 - RotTreble);
            const double RB1 = R2 * RotBass;
            const double RB2 = R2 * (1.0 - RotBass);

            B3 = C1*C2*C3*R2_classA30*RB1*RB2*RL*RT2 + C1*C2*C3*R1_classA30*RB1*RB2*RL*RT2
               + C1*C2*C3*R1_classA30*R2_classA30*RB1*RL*RT2 + C1*C2*C3*R2_classA30*RB1*RB2*RL*RT1
               + C1*C2*C3*R1_classA30*R2_classA30*RB1*RB2*RL;

            B2 = C1*C2*RB1*RB2*RL*RT2 + C1*C3*R2_classA30*RB2*RL*RT2 + C1*C2*R2_classA30*RB2*RL*RT2
               + C1*C3*R1_classA30*RB2*RL*RT2 + C1*C2*R1_classA30*RB2*RL*RT2 + C1*C2*R2_classA30*RB1*RL*RT2
               + C1*C3*R1_classA30*R2_classA30*RL*RT2 + C1*C2*R1_classA30*R2_classA30*RL*RT2 + C1*C2*RB1*RB2*RL*RT1
               + C1*C3*R2_classA30*RB2*RL*RT1 + C1*C2*R2_classA30*RB2*RL*RT1 + C1*C2*R2_classA30*RB1*RL*RT1
               + C2*C3*R2_classA30*RB1*RB2*RL + C1*C3*R2_classA30*RB1*RB2*RL + C1*C3*R1_classA30*RB1*RB2*RL
               + C1*C2*R1_classA30*RB1*RB2*RL + C1*C3*R1_classA30*R2_classA30*RB2*RL + C1*C2*R1_classA30*R2_classA30*RB2*RL
               + C1*C3*R1_classA30*R2_classA30*RB1*RL + C1*C2*R1_classA30*R2_classA30*RB1*RL;

            B1 = C1*RB2*RL*RT2 + C1*R2_classA30*RL*RT2 + C2*RB1*RB2*RL + C1*RB1*RB2*RL
               + C3*R2_classA30*RB2*RL + C2*R2_classA30*RB2*RL + C1*R2_classA30*RB2*RL + C2*R2_classA30*RB1*RL + C1*R2_classA30*RB1*RL;

            B0 = 0.0;

            A3 = RB1*RB2*RIN*RT1*RT2*C1*C2*C3 + R2_classA30*RB1*RIN*RT1*RT2*C1*C2*C3 + R2_classA30*RB1*RB2*RT1*RT2*C1*C2*C3 + R1_classA30*RB1*RB2*RT1*RT2*C1*C2*C3
               + R1_classA30*R2_classA30*RB1*RT1*RT2*C1*C2*C3 + RB1*RB2*RIN*RL*RT2*C1*C2*C3 + R2_classA30*RB1*RIN*RL*RT2*C1*C2*C3 + R2_classA30*RB1*RB2*RL*RT2*C1*C2*C3
               + R1_classA30*RB1*RB2*RL*RT2*C1*C2*C3 + R1_classA30*R2_classA30*RB1*RL*RT2*C1*C2*C3 + R2_classA30*RB1*RB2*RIN*RT2*C1*C2*C3 + R1_classA30*RB1*RB2*RIN*RT2*C1*C2*C3
               + R1_classA30*R2_classA30*RB1*RIN*RT2*C1*C2*C3 + RB1*RB2*RIN*RL*RT1*C1*C2*C3 + R2_classA30*RB1*RIN*RL*RT1*C1*C2*C3 + R2_classA30*RB1*RB2*RL*RT1*C1*C2*C3
               + R1_classA30*RB1*RB2*RL*RT1*C1*C2*C3 + R1_classA30*R2_classA30*RB1*RL*RT1*C1*C2*C3 + R2_classA30*RB1*RB2*RIN*RT1*C1*C2*C3 + R1_classA30*R2_classA30*RB1*RB2*RT1*C1*C2*C3
               + R1_classA30*RB1*RB2*RIN*RL*C1*C2*C3 + R1_classA30*R2_classA30*RB1*RIN*RL*C1*C2*C3 + R1_classA30*R2_classA30*RB1*RB2*RL*C1*C2*C3 + R1_classA30*R2_classA30*RB1*RB2*RIN*C1*C2*C3;

            A2 = RB2*RIN*RT1*RT2*C1*C2 + R2_classA30*RIN*RT1*RT2*C1*C2 + RB1*RB2*RT1*RT2*C1*C2 + R2_classA30*RB2*RT1*RT2*C1*C2
               + R1_classA30*RB2*RT1*RT2*C1*C2 + R2_classA30*RB1*RT1*RT2*C1*C2 + R1_classA30*R2_classA30*RT1*RT2*C1*C2 + RB2*RIN*RL*RT2*C1*C2 + R2_classA30*RIN*RL*RT2*C1*C2 + RB1*RB2*RL*RT2*C1*C2
               + R2_classA30*RB2*RL*RT2*C1*C2 + R1_classA30*RB2*RL*RT2*C1*C2 + R2_classA30*RB1*RL*RT2*C1*C2 + R1_classA30*R2_classA30*RL*RT2*C1*C2 + RB1*RB2*RIN*RT2*C1*C2 + R2_classA30*RB2*RIN*RT2*C1*C2
               + R1_classA30*RB2*RIN*RT2*C1*C2 + R2_classA30*RB1*RIN*RT2*C1*C2 + R1_classA30*R2_classA30*RIN*RT2*C1*C2 + RB2*RIN*RL*RT1*C1*C2 + R2_classA30*RIN*RL*RT1*C1*C2 + RB1*RB2*RL*RT1*C1*C2
               + R2_classA30*RB2*RL*RT1*C1*C2 + R1_classA30*RB2*RL*RT1*C1*C2 + R2_classA30*RB1*RL*RT1*C1*C2 + R1_classA30*R2_classA30*RL*RT1*C1*C2 + RB1*RB2*RIN*RT1*C1*C2 + R2_classA30*RB2*RIN*RT1*C1*C2
               + R2_classA30*RB1*RIN*RT1*C1*C2 + R1_classA30*RB1*RB2*RT1*C1*C2 + R1_classA30*R2_classA30*RB2*RT1*C1*C2 + R1_classA30*R2_classA30*RB1*RT1*C1*C2 + R1_classA30*RB2*RIN*RL*C1*C2 + R1_classA30*R2_classA30*RIN*RL*C1*C2
               + R1_classA30*RB1*RB2*RL*C1*C2 + R1_classA30*R2_classA30*RB2*RL*C1*C2 + R1_classA30*R2_classA30*RB1*RL*C1*C2 + R1_classA30*RB1*RB2*RIN*C1*C2 + R1_classA30*R2_classA30*RB2*RIN*C1*C2 + R1_classA30*R2_classA30*RB1*RIN*C1*C2
               + RB1*RB2*RIN*RT2*C2*C3 + R2_classA30*RB1*RIN*RT2*C2*C3 + R2_classA30*RB1*RB2*RT2*C2*C3 + R1_classA30*RB1*RB2*RT2*C2*C3 + R1_classA30*R2_classA30*RB1*RT2*C2*C3 + RB1*RB2*RIN*RL*C2*C3
               + R2_classA30*RB1*RIN*RL*C2*C3 + R2_classA30*RB1*RB2*RL*C2*C3 + R1_classA30*RB1*RB2*RL*C2*C3 + R1_classA30*R2_classA30*RB1*RL*C2*C3 + R2_classA30*RB1*RB2*RIN*C2*C3 + R1_classA30*R2_classA30*RB1*RB2*C2*C3
               + RB2*RIN*RT1*RT2*C1*C3 + R2_classA30*RIN*RT1*RT2*C1*C3 + R2_classA30*RB2*RT1*RT2*C1*C3 + R1_classA30*RB2*RT1*RT2*C1*C3 + R1_classA30*R2_classA30*RT1*RT2*C1*C3 + RB2*RIN*RL*RT2*C1*C3
               + R2_classA30*RIN*RL*RT2*C1*C3 + R2_classA30*RB2*RL*RT2*C1*C3 + R1_classA30*RB2*RL*RT2*C1*C3 + R1_classA30*R2_classA30*RL*RT2*C1*C3 + R2_classA30*RB2*RIN*RT2*C1*C3 + R1_classA30*RB2*RIN*RT2*C1*C3
               + R1_classA30*R2_classA30*RIN*RT2*C1*C3 + RB2*RIN*RL*RT1*C1*C3 + R2_classA30*RIN*RL*RT1*C1*C3 + R2_classA30*RB2*RL*RT1*C1*C3 + R1_classA30*RB2*RL*RT1*C1*C3 + R1_classA30*R2_classA30*RL*RT1*C1*C3
               + RB1*RB2*RIN*RT1*C1*C3 + R2_classA30*RB2*RIN*RT1*C1*C3 + R2_classA30*RB1*RIN*RT1*C1*C3 + R2_classA30*RB1*RB2*RT1*C1*C3 + R1_classA30*RB1*RB2*RT1*C1*C3 + R1_classA30*R2_classA30*RB2*RT1*C1*C3
               + R1_classA30*R2_classA30*RB1*RT1*C1*C3 + RB1*RB2*RIN*RL*C1*C3 + R1_classA30*RB2*RIN*RL*C1*C3 + R2_classA30*RB1*RIN*RL*C1*C3 + R1_classA30*R2_classA30*RIN*RL*C1*C3 + R2_classA30*RB1*RB2*RL*C1*C3
               + R1_classA30*RB1*RB2*RL*C1*C3 + R1_classA30*R2_classA30*RB2*RL*C1*C3 + R1_classA30*R2_classA30*RB1*RL*C1*C3 + R2_classA30*RB1*RB2*RIN*C1*C3 + R1_classA30*RB1*RB2*RIN*C1*C3 + R1_classA30*R2_classA30*RB2*RIN*C1*C3
               + R1_classA30*R2_classA30*RB1*RIN*C1*C3;

            A1 = RB2*RIN*RT2*C2 + R2_classA30*RIN*RT2*C2 + RB1*RB2*RT2*C2 + R2_classA30*RB2*RT2*C2
               + R1_classA30*RB2*RT2*C2 + R2_classA30*RB1*RT2*C2 + R1_classA30*R2_classA30*RT2*C2 + RB2*RIN*RL*C2 + R2_classA30*RIN*RL*C2 + RB1*RB2*RL*C2 + R2_classA30*RB2*RL*C2 + R1_classA30*RB2*RL*C2
               + R2_classA30*RB1*RL*C2 + R1_classA30*R2_classA30*RL*C2 + RB1*RB2*RIN*C2 + R2_classA30*RB2*RIN*C2 + R2_classA30*RB1*RIN*C2 + R1_classA30*RB1*RB2*C2 + R1_classA30*R2_classA30*RB2*C2 + R1_classA30*R2_classA30*RB1*C2
               + RB2*RT1*RT2*C1 + R2_classA30*RT1*RT2*C1 + RB2*RL*RT2*C1 + R2_classA30*RL*RT2*C1 + RB2*RIN*RT2*C1 + R2_classA30*RIN*RT2*C1 + RB2*RL*RT1*C1 + R2_classA30*RL*RT1*C1
               + RB1*RB2*RT1*C1 + R2_classA30*RB2*RT1*C1 + R2_classA30*RB1*RT1*C1 + RB2*RIN*RL*C1 + R2_classA30*RIN*RL*C1 + RB1*RB2*RL*C1 + R2_classA30*RB2*RL*C1 + R2_classA30*RB1*RL*C1
               + RB1*RB2*RIN*C1 + R2_classA30*RB2*RIN*C1 + R2_classA30*RB1*RIN*C1 + RB2*RIN*RT2*C3 + R2_classA30*RIN*RT2*C3 + R2_classA30*RB2*RT2*C3
               + R1_classA30*RB2*RT2*C3 + R1_classA30*R2_classA30*RT2*C3 + RB2*RIN*RL*C3 + R2_classA30*RIN*RL*C3 + R2_classA30*RB2*RL*C3 + R1_classA30*RB2*RL*C3 + R1_classA30*R2_classA30*RL*C3 + RB1*RB2*RIN*C3
               + R2_classA30*RB2*RIN*C3 + R2_classA30*RB1*RIN*C3 + R2_classA30*RB1*RB2*C3 + R1_classA30*RB1*RB2*C3 + R1_classA30*R2_classA30*RB2*C3 + R1_classA30*R2_classA30*RB1*C3;

            A0 = RB2*RT2 + R2_classA30*RT2 + RB2*RL + R2_classA30*RL + RB1*RB2 + R2_classA30*RB2 + R2_classA30*RB1;
        } else {
            // Authentic Yeh & Smith (DAFx-06) Analytical MNA Transfer Function for FMV Tone Stacks
            // (Marshall, Fender, Bluesbreaker). Exactly matches 5-node nodal circuit analysis.
            const double slope = R1;
            const double ct = C1;
            const double cb = C2;
            const double cm = C3;
            const double Rt = R4;
            const double Rb = R2;
            const double Rm = R3;

            const double t = l;
            const double b = k; // Authentic audio log taper (k^3)

            // Continuous-time numerator polynomial: N(s) = B3*s^3 + B2*s^2 + B1*s + B0
            B3 = cb * cm * ct * (Rb * b - Rm * m + Rm) * (Rm * Rt * m + Rm * m * slope + Rt * slope * t);
            B2 = (Rb * Rm * b * cb * cm * m + Rb * Rm * b * cm * ct * m + Rb * Rt * b * cb * ct + Rb * b * cb * ct * slope + Rb * b * cm * ct * slope
                  - Rm * Rm * cb * cm * m * m + Rm * Rm * cb * cm * m - Rm * Rm * cm * ct * m * m + Rm * Rm * cm * ct * m + Rm * Rt * cb * ct
                  + Rm * Rt * cm * ct * m + Rm * cb * ct * slope + Rm * cm * ct * slope + Rt * cb * ct * slope * t + Rt * cm * ct * slope * t);
            B1 = Rb * b * cb + Rb * b * ct + Rm * cb + Rm * cm * m + Rm * ct + Rt * ct * t;
            B0 = 0.0;

            // Continuous-time denominator polynomial: D(s) = A3*s^3 + A2*s^2 + A1*s + A0
            A3 = cb * cm * ct * (Rb * b - Rm * m + Rm) * (Rm * Rt * m + Rm * m * slope + Rt * slope);
            A2 = (Rb * Rm * b * cb * cm * m + Rb * Rm * b * cm * ct * m + Rb * Rt * b * cb * ct + Rb * b * cb * cm * slope + Rb * b * cb * ct * slope
                  + Rb * b * cm * ct * slope - Rm * Rm * cb * cm * m * m + Rm * Rm * cb * cm * m - Rm * Rm * cm * ct * m * m + Rm * Rm * cm * ct * m
                  + Rm * Rt * cb * ct + Rm * Rt * cm * ct * m - Rm * cb * cm * m * slope + Rm * cb * cm * slope + Rm * cb * ct * slope
                  + Rm * cm * ct * slope + Rt * cb * ct * slope + Rt * cm * ct * slope);
            A1 = Rb * b * cb + Rb * b * ct + Rm * cb + Rm * cm * m + Rm * ct + Rt * ct + cb * slope + cm * slope;
            A0 = 1.0;
        }

        // Bilinear Transform: s <- K * (1 - z^-1) / (1 + z^-1), where K = 2 * fs
        const double K_val = 2.0 * sampleRate_;
        const double K_sq = K_val * K_val;
        const double K_cube = K_sq * K_val;

        // Discretized denominator coefficients
        const double a0_raw = A3 * K_cube + A2 * K_sq + A1 * K_val + A0;
        const double a1_raw = -3.0 * A3 * K_cube - A2 * K_sq + A1 * K_val + 3.0 * A0;
        const double a2_raw = 3.0 * A3 * K_cube - A2 * K_sq - A1 * K_val + 3.0 * A0;
        const double a3_raw = -A3 * K_cube + A2 * K_sq - A1 * K_val + A0;

        // Discretized numerator coefficients
        const double b0_raw = B3 * K_cube + B2 * K_sq + B1 * K_val + B0;
        const double b1_raw = -3.0 * B3 * K_cube - B2 * K_sq + B1 * K_val + 3.0 * B0;
        const double b2_raw = 3.0 * B3 * K_cube - B2 * K_sq - B1 * K_val + 3.0 * B0;
        const double b3_raw = -B3 * K_cube + B2 * K_sq - B1 * K_val + B0;

        const double invA0 = (std::abs(a0_raw) > 1.0e-15) ? (1.0 / a0_raw) : 1.0;

        b0_ = b0_raw * invA0;
        b1_ = b1_raw * invA0;
        b2_ = b2_raw * invA0;
        b3_ = b3_raw * invA0;

        a1_ = a1_raw * invA0;
        a2_ = a2_raw * invA0;
        a3_ = a3_raw * invA0;
    }

    ToneStackType type_ = ToneStackType::Brit;
    double sampleRate_ = 48000.0;

    // Component values
    float rSlope_ = 33000.0f;
    float cTreble_ = 470.0e-12f;
    float cBass_ = 22.0e-9f;
    float cMid_ = 22.0e-9f;
    float rTreble_ = 250000.0f;
    float rBass_ = 1000000.0f;
    float rMid_ = 25000.0f;

    // Potentiometer positions [0..1]
    float treble_ = 0.5f;
    float middle_ = 0.5f;
    float bass_ = 0.5f;

    // Normalized Direct Form II Transposed filter coefficients (64-bit double for numerical stability at high sample rates)
    double b0_ = 1.0;
    double b1_ = 0.0;
    double b2_ = 0.0;
    double b3_ = 0.0;
    double a1_ = 0.0;
    double a2_ = 0.0;
    double a3_ = 0.0;

    // Direct Form II Transposed state registers (64-bit double)
    double s1_ = 0.0;
    double s2_ = 0.0;
    double s3_ = 0.0;
};

} // namespace dsp::circuits
