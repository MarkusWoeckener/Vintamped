#pragma once

#include "dsp/wdf/Triode12AX7.h"
#include "dsp/circuits/ToneStack.h"
#include <algorithm>
#include <cmath>

namespace dsp::circuits::preamps {

/**
 * @brief Marshall JTM45 / 1962 Bluesbreaker Preamp.
 * 
 * Physical topology:
 *  - V1 Input stage:
 *      * Bright Channel: Rk = 2.7 kOhm || Ck = 0.68 uF + 100pF Bright Cap across Gain pot
 *      * Normal Channel: Rk = 820 Ohm || Ck = 250 uF (warm, fat, full-bandwidth)
 *      * Ra = 100 kOhm, Vb = 320V.
 *  - 1 MOhm Gain / Loudness Potentiometer.
 *  - V2a Gain Stage: Ra = 100 kOhm, Rk = 820 Ohm (unbypassed), Vb = 320V.
 *  - V2b Kathodenfolger (Cathode Follower): Rk = 100 kOhm, direct-coupled, driving Tone Stack.
 *  - Interactive 3-band Marshall FMV Tone Stack (33k slope, 470pF treble, 22nF bass, 22nF mid).
 *  - Output Master Volume potentiometer.
 * 
 * Zero-Heap in audio path, noexcept, inline.
 */
class BluesbreakerPreamp {
public:
    BluesbreakerPreamp() noexcept {
        updateChannelConfig();
        computeV2OperatingPoint();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        v1Stage_.prepare(sampleRate_);
        toneStack_.prepare(sampleRate_);
        updateChannelConfig();
        reset();
    }

    void reset() noexcept {
        v1Stage_.reset();
        toneStack_.reset();
        gain_s1_ = 0.0f;
        computeV2OperatingPoint();
    }

    // --- Controls ---

    /**
     * @brief Set Preamp Gain / Loudness [0.0 .. 1.0].
     */
    inline void setGain(float gain) noexcept {
        gain_ = std::clamp(gain, 0.0f, 1.0f);
        updateChannelConfig();
    }

    /**
     * @brief Set Master / Output Volume [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
    }

    /**
     * @brief Set Treble [0.0 .. 1.0].
     */
    inline void setTreble(float treble) noexcept {
        toneStack_.setTreble(treble);
    }

    /**
     * @brief Set Middle [0.0 .. 1.0].
     */
    inline void setMiddle(float middle) noexcept {
        toneStack_.setMiddle(middle);
    }

    /**
     * @brief Set Bass [0.0 .. 1.0].
     */
    inline void setBass(float bass) noexcept {
        toneStack_.setBass(bass);
    }

    /**
     * @brief Select Bright channel (true) or Normal channel (false).
     */
    inline void setBrightChannel(bool bright) noexcept {
        brightChannel_ = bright;
        updateChannelConfig();
    }

    [[nodiscard]] inline float getGain() const noexcept { return gain_; }
    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }
    [[nodiscard]] inline float getTreble() const noexcept { return toneStack_.getTreble(); }
    [[nodiscard]] inline float getMiddle() const noexcept { return toneStack_.getMiddle(); }
    [[nodiscard]] inline float getBass() const noexcept { return toneStack_.getBass(); }
    [[nodiscard]] inline bool isBrightChannel() const noexcept { return brightChannel_; }

    // Diagnostic getters
    [[nodiscard]] inline float getV2aPlateVoltage() const noexcept { return vp2a_; }
    [[nodiscard]] inline float getV2bCathodeVoltage() const noexcept { return vk2b_; }
    [[nodiscard]] inline float getV2bGridCurrent() const noexcept { return ig2b_; }
    [[nodiscard]] inline float getGainB0() const noexcept { return gain_b0_; }
    [[nodiscard]] inline float getGainB1() const noexcept { return gain_b1_; }
    [[nodiscard]] inline float getGainA1() const noexcept { return gain_a1_; }

    /**
     * @brief Process a single input sample (Vin in Volts).
     * @return Preamp output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // 1. V1 Input Preamp Stage (Ra = 100k, Vb = 320V, Cout = 22nF)
        const float v1Out = v1Stage_.processSample(vIn);

        // 2. Physical JTM45 Gain & 270k Channel Mixer Network with Bright-Cap
        // Evaluates exact KCL-derived mixer transfer function directly to V2a grid
        const float vMix = gain_b0_ * v1Out + gain_s1_;
        gain_s1_ = gain_b1_ * v1Out - gain_a1_ * vMix;

        // 3 & 4. Physical V2a Gain Stage + V2b DC-coupled Cathode Follower
        // Models authentic V2b grid current loading on V2a plate
        const float vToneIn = processV2Pair(vMix);

        // 5. Interactive JTM45 Tone Stack (56k slope, 250pF treble, 22nF bass, 22nF mid, 25k mid pot)
        const float vTone = toneStack_.processSample(vToneIn);

        // 6. Master Volume Control
        return vTone * volume_;
    }

private:
    void updateChannelConfig() noexcept {
        const double w = static_cast<double>(std::clamp(gain_ * gain_, 0.0f, 1.0f));

        // Shared cathode 820 Ohm || 250uF -> effective 1640 Ohm || 125uF per triode half
        v1Stage_.setCathodeResistor(1640.0f);
        v1Stage_.setCathodeCapacitor(125.0e-6f);

        if (w <= 0.0) {
            gain_b0_ = 0.0f;
            gain_b1_ = 0.0f;
            gain_a1_ = 0.0f;
            gain_s1_ = 0.0f; // Flush filter state on full attenuation
            return;
        }

        // Schematic Reference:
        //  - Marshall Amplification Ltd., JTM45 / Model 1962 Bluesbreaker Schematic (1962/1965, Sheet 1).
        //  - Archival reference link: http://www.drtube.com/schematics/marshall/jtm45lead.gif
        //  - Preamp topology reference: docs/adr/ (Marshall JTM45 preamp architecture).
        // Physical Circuit Topology & Component Values:
        //  - V1: 12AX7 input stage with Ra = 100k, nominal dynamic plate resistance rp ≈ 62.5k.
        //  - Rp = 1 MOhm Audio Loudness/Gain Potentiometer (active channel).
        //  - Cb = 100 pF Bright Capacitor across upper track (High Treble / Bright channel).
        //  - Rmix1 = 270 kOhm active channel mixer resistor.
        //  - Rmix2 = 270 kOhm unselected channel mixer resistor to AC ground (grounded wiper).
        // Model Boundaries & Assumptions:
        //  - Fixed Rs = Ra || rp = 100k || 62.5k = 38.4615 kOhm linear source resistance.
        //  - Second channel wiper is assumed grounded (w2 = 0) in single-channel processing.
        //  - Downstream V2a grid loading is assumed high impedance (standard real-time model boundary).
        //  - Confirms linear equivalent network; dynamic V1 load coupling back to plate and non-linear tube impedance variations are preserved per existing accepted real-time boundaries.
        constexpr double Rp = 1000000.0;
        constexpr double Rs = 38461.53846; // 100k * 62.5k / 162.5k
        constexpr double Rmix1 = 270000.0;
        constexpr double Rmix2 = 270000.0;
        constexpr double Rload = Rmix1 + Rmix2; // 540 kOhm
        constexpr double gainScale = (Rs + Rp) / Rp;

        const double b0 = gainScale * Rmix2 * Rp * w;
        const double a0 = Rload * (Rp + Rs) + Rp * Rp * w * (1.0 - w) + Rp * Rs * w;

        if (brightChannel_ && w < 1.0) {
            constexpr double Cb = 100.0e-12; // 100 pF Bright Cap
            const double b1 = gainScale * Cb * Rmix2 * Rp * Rp * w * (1.0 - w);
            const double a1 = Cb * Rp * (1.0 - w) * (Rload * (w * Rp + Rs) + w * Rp * Rs);

            const double K = 2.0 * sampleRate_;
            const double a0_z = a0 + K * a1;
            const double invA0 = 1.0 / a0_z;

            gain_b0_ = static_cast<float>((b0 + K * b1) * invA0);
            gain_b1_ = static_cast<float>((b0 - K * b1) * invA0);
            gain_a1_ = static_cast<float>((a0 - K * a1) * invA0);
        } else {
            gain_b0_ = static_cast<float>(b0 / a0);
            gain_b1_ = 0.0f;
            gain_a1_ = 0.0f;
        }
    }

    /**
     * @brief Compute quiescent operating point for direct-coupled V2a plate - V2b grid pair.
     */
    void computeV2OperatingPoint() noexcept {
        float vk2a = 1.0f;
        float vp2a = 190.0f;
        float vk2b = 192.0f;

        constexpr float Ra = 100000.0f;
        constexpr float Rk2a = 820.0f;
        constexpr float Rk2b = 100000.0f;
        constexpr float Vb = 320.0f;
        constexpr float Rg0 = 1000.0f;

        for (int iter = 0; iter < 16; ++iter) {
            const float vgk2a = -vk2a;
            const float vpk2a = vp2a - vk2a;
            float ia2a = 0.0f, gm2a = 0.0f, gp2a = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2a, vpk2a, ia2a, gm2a, gp2a);
            const float ig2a = wdf::Triode2DLUT::computeGridCurrent(vgk2a, Rg0);
            const float gg2a = wdf::Triode2DLUT::computeGridConductance(vgk2a, Rg0);

            const float vgk2b = vp2a - vk2b;
            const float vpk2b = Vb - vk2b;
            float ia2b = 0.0f, gm2b = 0.0f, gp2b = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2b, vpk2b, ia2b, gm2b, gp2b);
            const float ig2b = wdf::Triode2DLUT::computeGridCurrent(vgk2b, Rg0);
            const float gg2b = wdf::Triode2DLUT::computeGridConductance(vgk2b, Rg0);

            const float F1 = vk2a - Rk2a * (ia2a + ig2a);
            const float F2 = vp2a - (Vb - Ra * (ia2a + ig2b));
            const float F3 = vk2b - Rk2b * (ia2b + ig2b);

            const float J11 = 1.0f + Rk2a * (gm2a + gp2a + gg2a);
            const float J12 = -Rk2a * gp2a;
            const float J21 = -Ra * (gm2a + gp2a);
            const float J22 = 1.0f + Ra * (gp2a + gg2b);
            const float J23 = -Ra * gg2b;
            const float J32 = -Rk2b * (gm2b + gg2b);
            const float J33 = 1.0f + Rk2b * (gm2b + gp2b + gg2b);

            const float invJ11 = 1.0f / J11;
            const float A = J22 - J21 * J12 * invJ11;
            const float B = J23;
            const float C = J32;
            const float D = J33;

            const float rhs2 = -F2 + (J21 * invJ11) * F1;
            const float rhs3 = -F3;

            const float det = A * D - B * C;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            const float dvp2a = (rhs2 * D - B * rhs3) * invDet;
            const float dvk2b = (A * rhs3 - rhs2 * C) * invDet;
            const float dvk2a = (-F1 - J12 * dvp2a) * invJ11;

            vk2a += std::clamp(dvk2a, -5.0f, 5.0f);
            vp2a += std::clamp(dvp2a, -25.0f, 25.0f);
            vk2b += std::clamp(dvk2b, -25.0f, 25.0f);

            if (std::abs(dvk2b) < 1.0e-6f && std::abs(dvp2a) < 1.0e-6f) break;
        }

        vk2a_ = vk2a;
        vp2a_ = vp2a;
        vk2b_ = vk2b;
        vk2b0_ = vk2b;
        ig2b_ = 0.0f;
    }

    /**
     * @brief Process V2a Gain Stage direct-coupled to V2b Cathode Follower.
     * Large positive V2a excursions cause V2b grid conduction (Ig > 0),
     * pulling current through V2a Ra (100k) and strongly compressing the positive peak.
     */
    [[nodiscard]] inline float processV2Pair(float vIn) noexcept {
        float vk2a = vk2a_;
        float vp2a = vp2a_;
        float vk2b = vk2b_;

        constexpr float Ra = 100000.0f;
        constexpr float Rk2a = 820.0f;
        constexpr float Rk2b = 100000.0f;
        constexpr float Vb = 320.0f;
        constexpr float Rg0 = 1000.0f;

        float ig2bFinal = 0.0f;

        for (int iter = 0; iter < 4; ++iter) {
            const float vgk2a = vIn - vk2a;
            const float vpk2a = vp2a - vk2a;
            float ia2a = 0.0f, gm2a = 0.0f, gp2a = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2a, vpk2a, ia2a, gm2a, gp2a);
            const float ig2a = wdf::Triode2DLUT::computeGridCurrent(vgk2a, Rg0);
            const float gg2a = wdf::Triode2DLUT::computeGridConductance(vgk2a, Rg0);

            const float vgk2b = vp2a - vk2b;
            const float vpk2b = Vb - vk2b;
            float ia2b = 0.0f, gm2b = 0.0f, gp2b = 0.0f;
            lut_.lookupIaAndDerivatives(vgk2b, vpk2b, ia2b, gm2b, gp2b);
            const float ig2b = wdf::Triode2DLUT::computeGridCurrent(vgk2b, Rg0);
            const float gg2b = wdf::Triode2DLUT::computeGridConductance(vgk2b, Rg0);
            ig2bFinal = ig2b;

            const float F1 = vk2a - Rk2a * (ia2a + ig2a);
            const float F2 = vp2a - (Vb - Ra * (ia2a + ig2b));
            const float F3 = vk2b - Rk2b * (ia2b + ig2b);

            const float J11 = 1.0f + Rk2a * (gm2a + gp2a + gg2a);
            const float J12 = -Rk2a * gp2a;
            const float J21 = -Ra * (gm2a + gp2a);
            const float J22 = 1.0f + Ra * (gp2a + gg2b);
            const float J23 = -Ra * gg2b;
            const float J32 = -Rk2b * (gm2b + gg2b);
            const float J33 = 1.0f + Rk2b * (gm2b + gp2b + gg2b);

            const float invJ11 = 1.0f / J11;
            const float A = J22 - J21 * J12 * invJ11;
            const float B = J23;
            const float C = J32;
            const float D = J33;

            const float rhs2 = -F2 + (J21 * invJ11) * F1;
            const float rhs3 = -F3;

            const float det = A * D - B * C;
            const float invDet = (std::abs(det) > 1.0e-12f) ? (1.0f / det) : 1.0f;

            const float dvp2a = (rhs2 * D - B * rhs3) * invDet;
            const float dvk2b = (A * rhs3 - rhs2 * C) * invDet;
            const float dvk2a = (-F1 - J12 * dvp2a) * invJ11;

            vk2a += std::clamp(dvk2a, -5.0f, 5.0f);
            vp2a += std::clamp(dvp2a, -25.0f, 25.0f);
            vk2b += std::clamp(dvk2b, -25.0f, 25.0f);

            if (std::abs(dvk2b) < 1.0e-4f && std::abs(dvp2a) < 1.0e-4f) break;
        }

        vk2a_ = vk2a;
        vp2a_ = vp2a;
        vk2b_ = vk2b;
        ig2b_ = ig2bFinal;

        // AC audio drive into JTM45 Tone Stack
        return vk2b - vk2b0_;
    }

    double sampleRate_ = 48000.0;
    float gain_ = 0.7f;
    float volume_ = 1.0f;
    bool brightChannel_ = true;

    // Gain filter state
    float gain_b0_ = 1.0f;
    float gain_b1_ = 0.0f;
    float gain_a1_ = 0.0f;
    float gain_s1_ = 0.0f;

    // V1: 100k plate, 320V B+, 22nF coupling cap, 1M load, 34k grid stopper (68k || 68k High input)
    wdf::TriodeStage v1Stage_{100000.0f, 1640.0f, 125.0e-6f, 34000.0f, 320.0f, 22.0e-9f, 1000000.0f};

    // 12AX7 2D-LUT for V2a/V2b solver
    wdf::Triode2DLUT lut_;

    // V2 dynamic states
    float vk2a_ = 1.0f;
    float vp2a_ = 190.0f;
    float vk2b_ = 192.0f;
    float vk2b0_ = 192.0f;
    float ig2b_ = 0.0f;

    // Passive JTM45 / Bluesbreaker Tone Stack (56k slope, 250pF treble, 22nF bass, 22nF mid)
    ToneStack toneStack_{ToneStackType::Bluesbreaker};
};

} // namespace dsp::circuits::preamps
