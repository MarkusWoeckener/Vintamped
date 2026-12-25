#pragma once
#include "dsp/circuits/pedals/PedalPort.h"

#include "dsp/wdf/WDFNode.h"
#include "dsp/wdf/WDFNonlinear.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace dsp::circuits::pedals {

/**
 * @brief Marshall Bluesbreaker Overdrive (1991 / 1992).
 * 
 * Authentic physical circuit simulation based on component-level nodal analysis:
 * 
 * Topology from the EMS "Blues Breaker" kit schematic (stated to match Marshall's
 * 1992 design); stage-1 ground-leg values and the 47 pF cap are the later series
 * values (Aion FX Cerulean stock list); setVersion(First) selects the very first
 * run (27k / 33k / 10 pF, as drawn by EMS). Issue #61.
 *
 * 0. Input: C1 = 10nF into IC1A (+), R2 = 1M to VREF (high-pass 15.9 Hz).
 *
 * 1. Stage 1 (IC1A Non-Inverting Pre-Gain):
 *    - Reactive ground network: 4.7k || [3.3k + 10nF] (first run 27k || [33k + 10nF]),
 *      in series with 10nF to ground.
 *    - Gain pot RV1 = 100k linear: lug 1 to IC1A (-), wiper to IC1A output, so the
 *      feedback resistance is Rfb1 = drive * 100k, bridged by the 47 pF (first run 10 pF) feedback cap.
 *    - Discretized via bilinear transform to an exact 3rd-order section with op-amp rail saturation (+/- 3.0V).
 * 
 * 2. Stage 2 (IC1B Inverting Soft-Clipper):
 *    - RV1 lug 3 feeds IC1B (-) through 220nF + 4.7k + 4.7k + 220nF (the middle node only
 *      goes to the bypass switch): Rin2 = (1 - drive) * 100k + 9.4k, Cin2 = 110 nF.
 *    - Feedback network:
 *      - R10 = 220k in parallel with series diode branch: R11 = 6.8k in series with 4x 1N4148 (2+2 antiparallel).
 *      - Thevenin equivalent solved directly via WDF Diode Clipper.
 *    - Op-amp rail saturation (+/- 3.0V).
 * 
 * 3. Stage 3 (Tone Network):
 *    - R9 (1k) from IC1B output into Tone pot R16 (25k lin), C8 (10nF) to VREF.
 *    - Wiper drives R12 (6.8k), loaded by C9 (10nF) and Volume pot R17 (100k).
 *    - Analytical continuous transfer function discretized via bilinear transform.
 * 
 * 4. Stage 4 (Volume & Output Buffer):
 *    - Commercial 100k audio log potentiometer (10A taper).
 * 
 * Zero-Heap in audio path, unconditionally stable, noexcept, inline.
 */
class BritBluesOD {
public:
    /// Factory versions (Aion FX Cerulean notes; EMS kit schematic shows the first one).
    enum class Version : int {
        Series = 0, ///< later series: stage-1 ground leg 4k7 || (3k3 + 10n), 47 pF feedback
        First = 1   ///< very first run: 27k || (33k + 10n), 10 pF feedback
    };

    inline void setVersion(Version v) noexcept {
        if (version_ == v) return;
        version_ = v;
        updateParameters();
    }
    [[nodiscard]] inline Version getVersion() const noexcept { return version_; }

    BritBluesOD() noexcept {
        clipper_.setDiodeConfiguration(2, 2); // Symmetrical 4-diode clipper (2 forward, 2 reverse 1N4148)
        updateParameters();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        clipper_.prepare(sampleRate_);
        updateParameters();
        reset();
    }

    void reset() noexcept {
        clipper_.reset();
        in_s1_ = 0.0f;
        st1_s1_ = 0.0f;
        st1_s2_ = 0.0f;
        st1_s3_ = 0.0f;
        sC6_ = 0.0f;
        tone_s1_ = 0.0f;
        tone_s2_ = 0.0f;
    }

    /**
     * @brief Set Drive parameter [0.0 .. 1.0].
     */
    inline void setDrive(float drive) noexcept {
        drive_ = std::clamp(drive, 0.0f, 1.0f);
        updateParameters();
    }

    /**
     * @brief Set Tone parameter [0.0 .. 1.0].
     */
    inline void setTone(float tone) noexcept {
        tone_ = std::clamp(tone, 0.0f, 1.0f);
        updateParameters();
    }

    /**
     * @brief Set Volume / Level parameter [0.0 .. 1.0].
     */
    inline void setVolume(float volume) noexcept {
        volume_ = std::clamp(volume, 0.0f, 1.0f);
    }

    [[nodiscard]] inline float getDrive() const noexcept { return drive_; }
    [[nodiscard]] inline float getTone() const noexcept { return tone_; }
    [[nodiscard]] inline float getVolume() const noexcept { return volume_; }

    /**
     * @brief Small-signal output impedance seen looking into the volume potentiometer wiper (Ohms).
     * 
     * Derived from the Thévenin equivalent of Stage 3 (Tone Network) driving Stage 4 (Volume Pot):
     * 
     * At DC / low frequencies, the tone network's Thévenin resistance driving the top of the
     * 100k volume potentiometer is:
     *   Rs(w) = R9 + R12 + (1 - w) * P
     * where R9 = 1.0k, R12 = 6.8k, P = 25k (Tone pot, w in [0, 1]).
     * 
     * The commercial 100k audio log volume pot (10A taper) wiper is at electrical fraction:
     *   r = v^2 * (0.20 + 0.80 * v^2)
     * Looking into the wiper, the bottom branch to ground (r * Rvol) is in parallel with the
     * top branch to AC ground ((1 - r) * Rvol + Rs(w)):
     *   Zout(r, w) = [ r * Rvol * ((1 - r) * Rvol + Rs(w)) ] / [ Rvol + Rs(w) ]
     * 
     * Boundary behavior:
     * - w = 0.5, v = 0.0 (mute): Zout = 0 Ohm.
     * - w = 0.5, v = 1.0 (max): Zout = Rvol || Rs ≈ 16.87 kOhm.
     * - w = 1.0 (bright), v = 1.0: Zout = 100k || 7.8k ≈ 7.24 kOhm.
     * - w = 0.0 (dark), v = 1.0: Zout = 100k || 32.8k ≈ 24.70 kOhm.
     */
    /// VOLUME pot behind the tone network; the series resistance is getOutputImpedance().
    [[nodiscard]] OutputPort getOutputPort() const noexcept { return {static_cast<double>(getOutputImpedance()), 0.0, 1.0e12}; }
    [[nodiscard]] static constexpr InputLoad getInputLoad() noexcept { return {1.0e6f, 0.0f}; }
    [[nodiscard]] inline float getOutputImpedance() const noexcept {
        constexpr float R9 = 1000.0f;
        constexpr float P = 25000.0f;
        constexpr float R12 = 6800.0f;
        constexpr float Rvol = 100000.0f;

        const float Rs = (R9 + R12) + (1.0f - tone_) * P;
        const float v2 = volume_ * volume_;
        const float r = std::clamp(v2 * (0.20f + 0.80f * v2), 0.0f, 1.0f);

        const float rTop = (1.0f - r) * Rvol + Rs;
        const float rBot = r * Rvol;
        return (rTop + rBot > 0.0f) ? (rTop * rBot) / (rTop + rBot) : 0.0f;
    }

    /**
     * @brief Process a single input sample (Zero-Heap, inline, noexcept).
     * @param vIn Input voltage in Volts.
     * @return Output voltage in Volts.
     */
    [[nodiscard]] inline float processSample(float vIn) noexcept {
        // --- Input coupling C1 = 10nF / R2 = 1M ---
        const float vPlus = in_b0_ * vIn + in_s1_;
        in_s1_ = -in_b0_ * vIn - in_a1_ * vPlus;

        // --- Stage 1: IC1A Non-Inverting Variable Gain Stage ---
        const float vSt1 = st1_b0_ * vPlus + st1_s1_;
        st1_s1_ = st1_b1_ * vPlus - st1_a1_ * vSt1 + st1_s2_;
        st1_s2_ = st1_b2_ * vPlus - st1_a2_ * vSt1 + st1_s3_;
        st1_s3_ = st1_b3_ * vPlus - st1_a3_ * vSt1;
        const float vStage1 = std::clamp(vSt1, -3.0f, 3.0f);

        // --- Stage 2: IC1B Inverting Soft-Clipper Stage ---
        // Interstage AC coupling (2 x 220nF in series) and series input resistance (Rin2)
        const float iIn = (vStage1 - sC6_) * invReqIn2_;
        sC6_ += twoRC6_ * iIn;

        // Feedback: R10 = 220k in parallel with (R11 = 6.8k in series with 4 diodes)
        constexpr float R10 = 220000.0f;
        constexpr float R11 = 6800.0f;
        constexpr float Rth = R10 + R11; // 226.8k
        constexpr float invRth = 1.0f / Rth;

        const float vThev = R10 * iIn;
        const float vDiode = static_cast<float>(clipper_.solveNext(vThev));
        const float vf = (R10 * vDiode + R11 * vThev) * invRth;

        // Inverting op-amp output with 9V rail saturation (+/- 3.0V headroom for TL072)
        const float vOpAmp = std::clamp(-vf, -3.0f, 3.0f);

        // --- Stage 3: Passive Tone Ladder (Direct Form II Transposed) ---
        const float vTone = tone_b0_ * vOpAmp + tone_s1_;
        tone_s1_ = tone_b1_ * vOpAmp - tone_a1_ * vTone + tone_s2_;
        tone_s2_ = tone_b2_ * vOpAmp - tone_a2_ * vTone;

        // --- Stage 4: Output Volume Potentiometer (100k Log / 10A Taper) ---
        const float v2 = volume_ * volume_;
        const float vAudioTaper = v2 * (0.20f + 0.80f * v2);
        return vTone * vAudioTaper;
    }

private:
    void updateParameters() noexcept {
        const double K = 2.0 * sampleRate_;
        const double K2 = K * K;

        // --- Input coupling: C1 = 10nF into R2 = 1M to VREF ---
        {
            constexpr double tauIn = 10.0e-9 * 1.0e6;
            const double a0 = K * tauIn + 1.0;
            in_b0_ = static_cast<float>(K * tauIn / a0);
            in_a1_ = static_cast<float>((1.0 - K * tauIn) / a0);
        }

        // --- Stage 1: IC1A reactive ground network, Rfb1 || feedback cap ---
        {
            const bool first = (version_ == Version::First);
            const double R2 = first ? 27000.0 : 4700.0;  // direct leg
            const double R3 = first ? 33000.0 : 3300.0;  // leg in series with C2
            constexpr double C2 = 10.0e-9;
            constexpr double C3 = 10.0e-9;
            const double Cf = first ? 10.0e-12 : 47.0e-12;
            const double Rfb1 = static_cast<double>(drive_) * 100000.0;
            const double tau = Rfb1 * Cf;

            // Ground leg Zg = Ng / (s C3 (1 + s (R2+R3) C2)), Ng = 1 + c1 s + c2 s^2.
            const double c2 = R2 * R3 * C2 * C3;
            const double c1 = R2 * C3 + (R2 + R3) * C2;
            const double d2 = (R2 + R3) * C2 * C3;
            const double d1 = C3;

            // H = 1 + Zf / Zg, Zf = Rfb1 / (1 + s tau).
            const double D0 = 1.0, D1 = c1 + tau, D2 = c2 + tau * c1, D3 = tau * c2;
            const double N0 = 1.0, N1 = D1 + Rfb1 * d1, N2 = D2 + Rfb1 * d2, N3 = D3;

            const double K3 = K2 * K;
            const double A0 = D0 + K * D1 + K2 * D2 + K3 * D3;
            const double invA0 = 1.0 / A0;

            st1_b0_ = static_cast<float>((N0 + K * N1 + K2 * N2 + K3 * N3) * invA0);
            st1_b1_ = static_cast<float>((3.0 * N0 + K * N1 - K2 * N2 - 3.0 * K3 * N3) * invA0);
            st1_b2_ = static_cast<float>((3.0 * N0 - K * N1 - K2 * N2 + 3.0 * K3 * N3) * invA0);
            st1_b3_ = static_cast<float>((N0 - K * N1 + K2 * N2 - K3 * N3) * invA0);
            st1_a1_ = static_cast<float>((3.0 * D0 + K * D1 - K2 * D2 - 3.0 * K3 * D3) * invA0);
            st1_a2_ = static_cast<float>((3.0 * D0 - K * D1 - K2 * D2 + 3.0 * K3 * D3) * invA0);
            st1_a3_ = static_cast<float>((D0 - K * D1 + K2 * D2 - K3 * D3) * invA0);
        }

        // --- Stage 2: IC1B Input & Feedback Components ---
        {
            const double rSeries2 = static_cast<double>(1.0f - drive_) * 100000.0;
            const double rIn2 = rSeries2 + 2.0 * 4700.0;
            constexpr double C6 = 0.5 * 0.22e-6; // two 220nF in series
            const double RC6 = 1.0 / (2.0 * C6 * sampleRate_);
            twoRC6_ = static_cast<float>(2.0 * RC6);
            invReqIn2_ = static_cast<float>(1.0 / (rIn2 + RC6));

            constexpr float Rth = 220000.0f + 6800.0f;
            clipper_.setPortResistance(Rth);
        }

        // --- Stage 3: Passive Tone Ladder ---
        // Circuit: R9 = 1k, Tone Pot P = 25k (w in [0, 1]), R12 = 6.8k, C8 = 10nF, C9 = 10nF, Rvol = 100k
        {
            constexpr double R9 = 1000.0;
            constexpr double P = 25000.0;
            constexpr double R12 = 6800.0;
            constexpr double C8 = 10.0e-9;
            constexpr double C9 = 10.0e-9;
            constexpr double Rvol = 100000.0;

            const double w = static_cast<double>(tone_);
            const double wDiff = w - w * w;

            const double beta1 = C8 * P * Rvol * w;
            const double beta0 = Rvol;

            const double alpha2 = C8 * C9 * Rvol * (P * P * wDiff + P * R12 + P * R9 * w + R12 * R9);
            const double alpha1 = C8 * (P * P * wDiff + P * R12 + P * R9 * w + P * Rvol + R12 * R9 + R9 * Rvol)
                                + C9 * Rvol * (P * (1.0 - w) + R12 + R9);
            const double alpha0 = P * (1.0 - w) + R12 + R9 + Rvol;

            const double A0 = alpha0 + K * alpha1 + K2 * alpha2;
            const double invA0 = 1.0 / A0;

            tone_b0_ = static_cast<float>((beta0 + K * beta1) * invA0);
            tone_b1_ = static_cast<float>((2.0 * beta0) * invA0);
            tone_b2_ = static_cast<float>((beta0 - K * beta1) * invA0);
            tone_a1_ = static_cast<float>((2.0 * alpha0 - 2.0 * K2 * alpha2) * invA0);
            tone_a2_ = static_cast<float>((alpha0 - K * alpha1 + K2 * alpha2) * invA0);
        }
    }

    double sampleRate_ = 48000.0;
    Version version_ = Version::Series;
    float drive_ = 0.5f;
    float tone_ = 0.5f;
    float volume_ = 0.7f;

    // Input coupling high-pass (C1 = 10nF, R2 = 1M)
    float in_b0_ = 1.0f;
    float in_a1_ = 0.0f;
    float in_s1_ = 0.0f;

    // Stage 1 3rd-order coefficients & Direct Form II Transposed states
    float st1_b0_ = 1.0f;
    float st1_b1_ = 0.0f;
    float st1_b2_ = 0.0f;
    float st1_b3_ = 0.0f;
    float st1_a1_ = 0.0f;
    float st1_a2_ = 0.0f;
    float st1_a3_ = 0.0f;
    float st1_s1_ = 0.0f;
    float st1_s2_ = 0.0f;
    float st1_s3_ = 0.0f;

    // Stage 2 parameters & companion states
    float twoRC6_ = 208.33f;
    float invReqIn2_ = 1.66e-5f;
    float sC6_ = 0.0f;

    // Symmetrical 4-diode clipper (2 forward, 2 reverse 1N4148 diodes)
    wdf::DiodeClipper clipper_{2, 2};

    // Stage 3 Tone biquad coefficients & Direct Form II Transposed states
    float tone_b0_ = 1.0f;
    float tone_b1_ = 0.0f;
    float tone_b2_ = 0.0f;
    float tone_a1_ = 0.0f;
    float tone_a2_ = 0.0f;
    float tone_s1_ = 0.0f;
    float tone_s2_ = 0.0f;
};

} // namespace dsp::circuits::pedals
