#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Dynamic Power Supply Sag Model.
 * 
 * Simulates power supply B+ voltage sag under dynamic tube current draw:
 *   V_B+(t) = V_B0 - Delta V_sag(t)
 * 
 * Implements asymmetrical RC charge/discharge:
 *   tau_attack  ~ 5 - 15 ms  (discharging filter caps during high current demand)
 *   tau_release ~ 60 - 150 ms (recharging filter caps through rectifier resistance)
 * 
 * Zero-Heap in audio path, inline, noexcept.
 */
class PowerSupplySag {
public:
    explicit PowerSupplySag(float nominalVoltage = 450.0f,
                            float maxSagRatio = 0.15f,
                            float tauAttack = 0.010f,
                            float tauRelease = 0.100f) noexcept
        : vNominal_(nominalVoltage),
          maxSagRatio_(maxSagRatio),
          tauAttack_(tauAttack),
          tauRelease_(tauRelease)
    {
        updateCoefficients();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateCoefficients();
        reset();
    }

    void reset() noexcept {
        sagState_ = 0.0f;
    }

    void setNominalVoltage(float voltage) noexcept {
        vNominal_ = std::max(voltage, 50.0f);
    }

    void setMaxSagRatio(float ratio) noexcept {
        maxSagRatio_ = std::clamp(ratio, 0.0f, 0.40f);
    }

    void setSagAmount(float amount) noexcept {
        sagAmount_ = std::clamp(amount, 0.0f, 1.0f);
    }

    void setTimeConstants(float tauAttack, float tauRelease) noexcept {
        tauAttack_ = std::max(tauAttack, 0.001f);
        tauRelease_ = std::max(tauRelease, 0.010f);
        updateCoefficients();
    }

    /**
     * @brief Update sag with instantaneous total power tube current demand.
     * @param normalizedCurrent Normalized total current [0 .. 1+].
     * @return Instantaneous B+ supply voltage in Volts.
     */
    inline float update(float normalizedCurrent) noexcept {
        const float target = std::clamp(normalizedCurrent, 0.0f, 1.0f);
        if (target > sagState_) {
            sagState_ = alphaAttack_ * sagState_ + (1.0f - alphaAttack_) * target;
        } else {
            sagState_ = alphaRelease_ * sagState_ + (1.0f - alphaRelease_) * target;
        }

        const float deltaVsag = vNominal_ * (sagAmount_ * maxSagRatio_ * sagState_);
        return vNominal_ - deltaVsag;
    }

    [[nodiscard]] inline float getSupplyVoltage() const noexcept {
        const float deltaVsag = vNominal_ * (sagAmount_ * maxSagRatio_ * sagState_);
        return vNominal_ - deltaVsag;
    }

    [[nodiscard]] inline float getSagVoltage() const noexcept {
        return vNominal_ * (sagAmount_ * maxSagRatio_ * sagState_);
    }

    [[nodiscard]] inline float getSagState() const noexcept { return sagState_; }
    [[nodiscard]] inline float getNominalVoltage() const noexcept { return vNominal_; }
    [[nodiscard]] inline float getSagAmount() const noexcept { return sagAmount_; }

private:
    void updateCoefficients() noexcept {
        const double dt = 1.0 / sampleRate_;
        alphaAttack_ = static_cast<float>(std::exp(-dt / static_cast<double>(tauAttack_)));
        alphaRelease_ = static_cast<float>(std::exp(-dt / static_cast<double>(tauRelease_)));
    }

    double sampleRate_ = 48000.0;
    float vNominal_ = 450.0f;
    float maxSagRatio_ = 0.15f;
    float sagAmount_ = 1.0f;
    float tauAttack_ = 0.010f;
    float tauRelease_ = 0.100f;

    float alphaAttack_ = 0.0f;
    float alphaRelease_ = 0.0f;
    float sagState_ = 0.0f;
};

/**
 * @brief Long-Tailed Pair (LTP) Phase Inverter.
 * 
 * Takes single-ended input (vIn) and Negative Feedback (vNfb),
 * computes differential drive and produces balanced anti-phase output pair (vDrive+, vDrive-).
 * Includes authentic 82k vs 100k plate load asymmetry (~7% gain mismatch) and soft triode clipping.
 */
class PhaseInverterLTP {
public:
    explicit PhaseInverterLTP(float gain = 26.0f, float asymmetry = 0.07f, float headroom = 38.0f) noexcept
        : gain_(gain), asymmetry_(asymmetry), headroom_(headroom) {}

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        // Coupling cap highpass: 47nF into 330k grid leak -> fc ~ 10 Hz for sub-bass loop stability
        constexpr double fc = 10.0;
        const double omega = 2.0 * std::numbers::pi * fc / sampleRate_;
        const double alpha = 1.0 / (1.0 + omega);
        hpCoeff_ = static_cast<float>(alpha);
        reset();
    }

    void reset() noexcept {
        hpPrevIn1_ = 0.0f;
        hpPrevOut1_ = 0.0f;
        hpPrevIn2_ = 0.0f;
        hpPrevOut2_ = 0.0f;
    }

    struct DrivePair {
        float drivePos; // Non-inverting drive signal (Volts)
        float driveNeg; // Inverting drive signal (Volts)
    };

    /**
     * @brief Process single sample through LTP Phase Inverter.
     * @param vIn Input signal voltage from preamp / master volume.
     * @param vNfb Negative feedback voltage fed back from secondary / Back-EMF.
     * @return Balanced anti-phase grid drive pair.
     */
    [[nodiscard]] inline DrivePair processSample(float vIn, float vNfb) noexcept {
        // Differential input voltage directly without artificial FIR filtering
        const float vDiff = vIn - vNfb;

        // Plate load asymmetry (e.g. 82k on non-inverting side, 100k on inverting side)
        const float gainPos = gain_ * (1.0f - asymmetry_ * 0.5f);
        const float gainNeg = gain_ * (1.0f + asymmetry_ * 0.5f);

        // Raw amplified voltages
        const float rawPos = vDiff * gainPos;
        const float rawNeg = -vDiff * gainNeg;

        // Physical soft triode clipping within LTP headroom (algebraic sigmoid saturation)
        const float xPos = rawPos / headroom_;
        const float xNeg = rawNeg / headroom_;
        const float clipPos = rawPos / std::sqrt(1.0f + xPos * xPos);
        const float clipNeg = rawNeg / std::sqrt(1.0f + xNeg * xNeg);

        // AC coupling highpass (removes DC bias, passes low guitar frequencies)
        const float outPos = hpCoeff_ * (hpPrevOut1_ + clipPos - hpPrevIn1_);
        hpPrevIn1_ = clipPos;
        hpPrevOut1_ = outPos;

        const float outNeg = hpCoeff_ * (hpPrevOut2_ + clipNeg - hpPrevIn2_);
        hpPrevIn2_ = clipNeg;
        hpPrevOut2_ = outNeg;

        return { outPos, outNeg };
    }

    void setGain(float gain) noexcept { gain_ = std::max(gain, 1.0f); }
    void setAsymmetry(float asym) noexcept { asymmetry_ = std::clamp(asym, 0.0f, 0.3f); }
    void setHeadroom(float headroom) noexcept { headroom_ = std::max(headroom, 5.0f); }

    [[nodiscard]] inline float getGain() const noexcept { return gain_; }
    [[nodiscard]] inline float getAsymmetry() const noexcept { return asymmetry_; }
    [[nodiscard]] inline float getHeadroom() const noexcept { return headroom_; }

private:
    double sampleRate_ = 48000.0;
    float gain_ = 26.0f;
    float asymmetry_ = 0.07f;
    float headroom_ = 38.0f;
    float hpCoeff_ = 0.995f;

    float hpPrevIn1_ = 0.0f;
    float hpPrevOut1_ = 0.0f;
    float hpPrevIn2_ = 0.0f;
    float hpPrevOut2_ = 0.0f;
};

/**
 * @brief Output Transformer (Trafo) with Non-Linear Core Saturation.
 * 
 * Converts primary push-pull differential current into secondary output voltage:
 *   I_prim = i_p1 - i_p2
 *   V_sat  = core saturation voltage proportional to B+
 *   V_sec  = (1 / N) * V_sat * tanh((I_prim * Z_prim) / V_sat)
 * 
 * Includes high-frequency roll-off (transformer leakage inductance and parasitic capacitance).
 */
class OutputTransformer {
public:
    explicit OutputTransformer(float zPrimary = 3400.0f,
                               float zSecondary = 8.0f,
                               float saturationVoltage = 400.0f) noexcept
        : zPrimary_(zPrimary),
          zSecondary_(zSecondary),
          vSat_(saturationVoltage)
    {
        updateTurnsRatio();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        // Parasitic leakage / interwinding lowpass (~16 kHz)
        constexpr double fc = 16000.0;
        const double omega = 2.0 * std::numbers::pi * fc / sampleRate_;
        lpCoeff_ = static_cast<float>(omega / (1.0 + omega));
        reset();
    }

    void reset() noexcept {
        lpState_ = 0.0f;
    }

    void setPrimaryImpedance(float zPri) noexcept {
        zPrimary_ = std::max(zPri, 100.0f);
        updateTurnsRatio();
    }

    void setSecondaryImpedance(float zSec) noexcept {
        zSecondary_ = std::max(zSec, 1.0f);
        updateTurnsRatio();
    }

    void setSaturationVoltage(float vSat) noexcept {
        vSat_ = std::max(vSat, 10.0f);
    }

    void setNominalSupplyVoltage(float vNom) noexcept {
        vNominalSupply_ = std::max(vNom, 50.0f);
        invVNominalSupply_ = 1.0f / vNominalSupply_;
    }

    /**
     * @brief Process push-pull currents through output transformer.
     * @param ip1 Upper tube anode current (Amps).
     * @param ip2 Lower tube anode current (Amps).
     * @param vSupply Instantaneous B+ voltage to scale core saturation ceiling.
     * @return Secondary output voltage across speaker load (Volts).
     */
    [[nodiscard]] inline float processSample(float ip1, float ip2, float vSupply) noexcept {
        const float iDiff = ip1 - ip2;
        const float vPrimRaw = 0.5f * iDiff * zPrimary_;

        // Dynamic magnetic core saturation limit (Froehlich flux saturation model)
        const float dynamicVsat = std::max(vSat_ * (vSupply * invVNominalSupply_), 20.0f);
        const float xPrim = vPrimRaw / dynamicVsat;
        const float vPrimSat = vPrimRaw / std::sqrt(1.0f + xPrim * xPrim);

        // Secondary stepped-down voltage
        const float vSec = vPrimSat * invTurnsRatio_;

        // High frequency parasitic damping lowpass
        lpState_ += lpCoeff_ * (vSec - lpState_);
        return lpState_;
    }

    /**
     * @brief Trial evaluation of processSample() without advancing the HF lowpass state.
     */
    [[nodiscard]] inline float peekSample(float ip1, float ip2, float vSupply) const noexcept {
        const float iDiff = ip1 - ip2;
        const float vPrimRaw = 0.5f * iDiff * zPrimary_;
        const float dynamicVsat = std::max(vSat_ * (vSupply * invVNominalSupply_), 20.0f);
        const float xPrim = vPrimRaw / dynamicVsat;
        const float vPrimSat = vPrimRaw / std::sqrt(1.0f + xPrim * xPrim);
        const float vSec = vPrimSat * invTurnsRatio_;
        return lpState_ + lpCoeff_ * (vSec - lpState_);
    }

    /**
     * @brief Coefficients of processSample() for an external simultaneous solve:
     * out = lp + c * (sat(halfPrimary * (ip1 - ip2), vSatDynamic) * invTurns - lp).
     */
    struct LoopParameters { double lp, c, halfPrimary, vSatDynamic, invTurns; };
    [[nodiscard]] inline LoopParameters getLoopParameters(float vSupply) const noexcept {
        return {lpState_, lpCoeff_, 0.5 * static_cast<double>(zPrimary_),
                std::max(static_cast<double>(vSat_) * (static_cast<double>(vSupply) * invVNominalSupply_), 20.0),
                static_cast<double>(invTurnsRatio_)};
    }
    /**
     * @brief Commit the lowpass state reached by such an external solve.
     */
    inline void commitLowpassState(double out) noexcept { lpState_ = static_cast<float>(out); }

    [[nodiscard]] inline float getTurnsRatio() const noexcept { return turnsRatio_; }

private:
    void updateTurnsRatio() noexcept {
        turnsRatio_ = std::sqrt(zPrimary_ / zSecondary_);
        invTurnsRatio_ = 1.0f / turnsRatio_;
    }

    double sampleRate_ = 48000.0;
    float zPrimary_ = 3400.0f;
    float zSecondary_ = 8.0f;
    float vSat_ = 400.0f;
    float vNominalSupply_ = 450.0f;
    float invVNominalSupply_ = 1.0f / 450.0f;
    float turnsRatio_ = 20.615f;
    float invTurnsRatio_ = 0.0485f;
    float lpCoeff_ = 0.75f;
    float lpState_ = 0.0f;
};

/**
 * @brief Negative Feedback (NFB) & Back-EMF Network.
 * 
 * Feeds back secondary output voltage + speaker Back-EMF to the LTP phase inverter.
 * Includes Presence (~5 kHz) and Resonance / Deep (~80 Hz) controls:
 *   - Presence: Attenuates high frequencies in the NFB path -> Treble boost in output.
 *   - Resonance: Attenuates low frequencies in the NFB path -> Bass resonance boost in output.
 */
class NFBNetwork {
public:
    explicit NFBNetwork(float feedbackFactor = 0.08f, float backEmfScale = 0.25f) noexcept
        : feedbackFactor_(feedbackFactor),
          backEmfScale_(backEmfScale)
    {
        updateFilters();
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        updateFilters();
        reset();
    }

    void reset() noexcept {
        pres_s1_ = 0.0f;
        res_s1_ = 0.0f;
        res_s2_ = 0.0f;
        dampedNfb_ = 0.0f;
        prevDampedNfb_ = 0.0f;
    }

    void setFeedbackFactor(float fb) noexcept {
        feedbackFactor_ = std::clamp(fb, 0.0f, 0.5f);
    }

    void setBackEmfScale(float scale) noexcept {
        backEmfScale_ = std::clamp(scale, 0.0f, 1.0f);
    }

    void setPresence(float presence) noexcept {
        presence_ = std::clamp(presence, 0.0f, 1.0f);
        updateFilters();
    }

    void setResonance(float resonance) noexcept {
        resonance_ = std::clamp(resonance, 0.0f, 1.0f);
        updateFilters();
    }

    [[nodiscard]] inline float getPresence() const noexcept { return presence_; }
    [[nodiscard]] inline float getResonance() const noexcept { return resonance_; }
    [[nodiscard]] inline float getFeedbackFactor() const noexcept { return feedbackFactor_; }
    [[nodiscard]] inline float getBackEmfScale() const noexcept { return backEmfScale_; }

    /**
     * @brief Compute negative feedback voltage to feed to LTP inverting input.
     * @param vSec Secondary output voltage from output transformer (Volts).
     * @param backEMF Instantaneous Back-EMF from speaker voice coil (Volts).
     * @return Negative feedback voltage V_NFB (Volts).
     */
    [[nodiscard]] inline float processSample(float vSec, [[maybe_unused]] float backEMF = 0.0f) noexcept {
        if (feedbackFactor_ <= 1.0e-6f) {
            return 0.0f; // Zero-NFB (e.g. Vox AC30)
        }

        // Secondary terminal voltage across speaker voice coil
        const float vTotalSec = vSec;

        // 1. Presence filter (1-pole shelving filter attenuating HF in feedback path)
        const float vPres = pres_b0_ * vTotalSec + pres_s1_;
        pres_s1_ = pres_b1_ * vTotalSec - pres_a1_ * vPres;

        // 2. Resonance filter (Biquad band-stop / low-shelf attenuating ~80 Hz in feedback path)
        const float vRes = res_b0_ * vPres + res_s1_;
        res_s1_ = res_b1_ * vPres - res_a1_ * vRes + res_s2_;
        res_s2_ = res_b2_ * vPres - res_a2_ * vRes;

        const float vTotalNfb = vRes * feedbackFactor_;

        // Loop stability damping for supersonic frequencies at Nyquist:
        dampedNfb_ += dampCoeff_ * (vTotalNfb - dampedNfb_);
        const float vNfbFinal = 0.5f * (dampedNfb_ + prevDampedNfb_);
        prevDampedNfb_ = dampedNfb_;

        return vNfbFinal;
    }

private:
    void updateFilters() noexcept {
        // Presence filter: 1st-order shelving lowpass in NFB path
        // When Presence = 0: flat feedback (no HF attenuation)
        // When Presence = 1: HF attenuation (~ -12 dB at 5 kHz) in feedback path -> boosts treble in poweramp
        {
            const double fCenter = 4500.0;
            const double gainDb = -12.0 * static_cast<double>(presence_);
            const double A = std::pow(10.0, gainDb / 20.0);

            const double w0 = 2.0 * std::numbers::pi * fCenter / sampleRate_;
            const double K = std::tan(w0 * 0.5);

            const double a0 = 1.0 + K;
            const double invA0 = 1.0 / a0;

            pres_b0_ = static_cast<float>((K + A) * invA0);
            pres_b1_ = static_cast<float>((K - A) * invA0);
            pres_a1_ = static_cast<float>((K - 1.0) * invA0);
        }

        // Resonance filter: 2nd-order notch/low-shelf in NFB path around 85 Hz (speaker resonance)
        // When Resonance = 0: flat feedback
        // When Resonance = 1: LF attenuation (~ -10 dB at 85 Hz) in feedback path -> boosts low end in poweramp
        {
            const double f0 = 85.0;
            const double gainDb = -10.0 * static_cast<double>(resonance_);
            const double A = std::pow(10.0, gainDb / 40.0);
            const double w0 = 2.0 * std::numbers::pi * f0 / sampleRate_;
            const double alpha = std::sin(w0) / (2.0 * 1.5); // Q ~ 1.5
            const double cosW = std::cos(w0);

            const double b0_raw = 1.0 + alpha * A;
            const double b1_raw = -2.0 * cosW;
            const double b2_raw = 1.0 - alpha * A;

            const double a0_raw = 1.0 + alpha / A;
            const double a1_raw = -2.0 * cosW;
            const double a2_raw = 1.0 - alpha / A;

            const double invA0 = 1.0 / a0_raw;

            res_b0_ = static_cast<float>(b0_raw * invA0);
            res_b1_ = static_cast<float>(b1_raw * invA0);
            res_b2_ = static_cast<float>(b2_raw * invA0);
            res_a1_ = static_cast<float>(a1_raw * invA0);
            res_a2_ = static_cast<float>(a2_raw * invA0);
        }

        // Supersonic loop stability damping (~16 kHz)
        {
            constexpr double fDamp = 16000.0;
            const double wDamp = 2.0 * std::numbers::pi * fDamp / sampleRate_;
            dampCoeff_ = static_cast<float>(wDamp / (1.0 + wDamp));
        }
    }

    double sampleRate_ = 48000.0;
    float feedbackFactor_ = 0.08f;
    float backEmfScale_ = 0.25f;
    float presence_ = 0.5f;
    float resonance_ = 0.5f;

    // Presence 1-pole filter state
    float pres_b0_ = 1.0f;
    float pres_b1_ = 0.0f;
    float pres_a1_ = 0.0f;
    float pres_s1_ = 0.0f;

    // Resonance biquad filter state
    float res_b0_ = 1.0f;
    float res_b1_ = 0.0f;
    float res_b2_ = 0.0f;
    float res_a1_ = 0.0f;
    float res_a2_ = 0.0f;
    float res_s1_ = 0.0f;
    float res_s2_ = 0.0f;

    // Supersonic damping filter state
    float dampCoeff_ = 0.67f;
    float dampedNfb_ = 0.0f;
    float prevDampedNfb_ = 0.0f;
};

} // namespace dsp::circuits::poweramps
