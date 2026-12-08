#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace dsp::circuits::poweramps {

/**
 * @brief Push-pull output transformer with flux-dependent core saturation (#29).
 *
 * A transformer core saturates at a fixed magnetic flux, not at a fixed
 * voltage. The flux linkage of the primary is the time integral of the
 * anode-to-anode voltage, lambda = integral(Vaa dt), so for a sine of
 * amplitude V at frequency f the flux peak is V / (2 pi f): saturation sets in
 * at high power and low frequency only. The former OutputTransformer limits
 * the primary voltage at every frequency and capped the 2203 100 W stage at
 * about 54 W (issue #29).
 *
 * Equivalent circuit (referred to the full primary, anode to anode):
 *   - the push-pull tubes act as a differential current source
 *     iD = (ip1 - ip2) / 2 into the reflected load Zaa (this is the same
 *     convention as OutputTransformer: Vaa = 0.5 * (ip1 - ip2) * Zaa);
 *   - the magnetising branch sits across the primary in parallel with Zaa:
 *       iM(lambda) = lambda / Lp * (1 + (lambda / lambdaKnee)^8)
 *     Lp is the small-signal primary inductance from the datasheet. Above the
 *     knee the magnetising current rises with lambda^9, i.e. H ~ B^9, a
 *     typical steep knee of silicon-steel laminations (shape assumption).
 *   - Vaa = Zaa * (iD - iM), lambda' = Vaa (trapezoidal rule, solved per
 *     sample by Newton; the residual is monotonic in lambda).
 *   - Secondary: Vsec = Vaa / n, n = sqrt(Zaa / Zsec), followed by the
 *     16 kHz leakage/interwinding low-pass carried over from OutputTransformer.
 *
 * The knee flux lambdaKnee is not printed on any datasheet. It follows from
 * the rating: the datasheets of the drop-in replacements give the rated power
 * and "distortion less than 1 % at 70 Hz". kneeFromRating() places the knee so
 * that the core alone produces exactly 1 % THD at rated power and 70 Hz (worst
 * unit still inside the spec), with the tube stage modelled as current source
 * into Zaa. The linear inductance Lp also gives the physical low-frequency
 * roll-off of a pentode-driven transformer (corner Zaa / (2 pi Lp)).
 *
 * Not modelled: hysteresis/eddy-current loss, winding resistance (primary DCR
 * ~2 % of Zaa), DC pre-magnetisation from bias imbalance beyond what the
 * magnetising branch carries.
 *
 * Zero-heap, noexcept, C++20.
 */
class OutputTransformerFluxCore {
public:
    static constexpr int kKneeExponent = 8; // iM ~ lambda * (1 + (lambda/knee)^8)

    OutputTransformerFluxCore(float zPrimary, float zSecondary, double primaryInductance,
                              double kneeFluxLinkage) noexcept
        : zPrimary_(zPrimary),
          zSecondary_(zSecondary),
          lp_(std::max(primaryInductance, 1.0e-3)),
          knee_(std::max(kneeFluxLinkage, 1.0e-6)),
          invKnee_(1.0 / knee_)
    {
        updateTurnsRatio();
    }

    /**
     * @brief Knee flux linkage (V*s) for which the core alone gives the stated
     *        THD at rated power and the given frequency (current-source drive
     *        into Zaa parallel to the magnetising branch).
     *
     * Closed form from the harmonic content of sin^9: the nonlinear magnetising
     * current lambda^9 / (Lp * knee^8) contains harmonics 3, 5, 7, 9 with the
     * weights 84, 36, 9, 1 / 256 of Lambda^9; each develops a voltage across
     * Zaa || j n w Lp.
     */
    [[nodiscard]] static double kneeFromRating(double ratedPowerW, double frequencyHz, double zPrimary,
                                               double primaryInductance, double thd) noexcept {
        const double w = 2.0 * std::numbers::pi * frequencyHz;
        const double vPeak = std::sqrt(2.0 * ratedPowerW * zPrimary); // across Zaa at rated power
        const double lambdaPeak = vPeak / w;
        constexpr std::array<double, 4> weights{84.0, 36.0, 9.0, 1.0};
        double sumSq = 0.0;
        for (std::size_t k = 0; k < weights.size(); ++k) {
            const double n = 3.0 + 2.0 * static_cast<double>(k);
            const double xl = n * w * primaryInductance;
            const double zPar = zPrimary * xl / std::sqrt(zPrimary * zPrimary + xl * xl);
            const double term = weights[k] / 256.0 * zPar;
            sumSq += term * term;
        }
        const double s = std::sqrt(sumSq);
        const double knee8 = std::pow(lambdaPeak, 9.0) * s / (primaryInductance * vPeak * thd);
        return std::pow(knee8, 1.0 / 8.0);
    }

    void prepare(double sampleRate) noexcept {
        sampleRate_ = std::max(sampleRate, 1000.0);
        halfT_ = 0.5 / sampleRate_;
        linearSolveScale_ = 1.0 / (1.0 + halfT_ * static_cast<double>(zPrimary_) / lp_);
        constexpr double fc = 16000.0; // leakage/interwinding low-pass (as OutputTransformer)
        const double omega = 2.0 * std::numbers::pi * fc / sampleRate_;
        lpCoeff_ = static_cast<float>(omega / (1.0 + omega));
        reset();
    }

    void reset() noexcept {
        lambda_ = 0.0;
        vPrev_ = 0.0;
        lpState_ = 0.0f;
    }

    /**
     * @brief Process push-pull anode currents (A); returns the secondary voltage (V).
     */
    [[nodiscard]] inline float processSample(float ip1, float ip2) noexcept {
        const double iD = 0.5 * (static_cast<double>(ip1) - static_cast<double>(ip2));
        const double z = static_cast<double>(zPrimary_);
        const double hz = halfT_ * z;
        const double base = lambda_ + halfT_ * vPrev_ + hz * iD;
        // Solve g(l) = l + hz * iM(l) - base = 0 (strictly increasing in l).
        // Start from the solution of the linear branch alone; below the knee
        // ((l/knee)^8 < 1e-9) it is exact to that relative magnetising-current
        // error and no iteration is needed.
        const double hzOverLp = hz / lp_;
        double l = base * linearSolveScale_;
        double x8 = pow8(l * invKnee_);
        if (x8 >= 1.0e-9) {
            // Newton converges quadratically: after a step below 1e-4 of the
            // knee the remaining error is ~ g''/(2 g') * step^2 with
            // g''/(2 g') <= 0.08 * x^7 / knee at 48 kHz (x = l / knee), i.e.
            // below 1e-7 of the knee up to twice the knee flux.
            const double tol = 1.0e-4 * knee_;
            for (int it = 0; it < 8; ++it) {
                const double g = l + hzOverLp * l * (1.0 + x8) - base;
                const double step = g / (1.0 + hzOverLp * (1.0 + 9.0 * x8));
                l -= step;
                x8 = pow8(l * invKnee_);
                if (std::abs(step) <= tol) break;
            }
        }
        const double vAa = z * (iD - l * (1.0 + x8) / lp_);
        lambda_ = l;
        vPrev_ = vAa;

        const float vSec = static_cast<float>(vAa) * invTurnsRatio_;
        lpState_ += lpCoeff_ * (vSec - lpState_);
        return lpState_;
    }

    /**
     * @brief Coefficients for solving this transformer inside an external
     *        Newton loop (AB763 PI/6V6 loop): the trial primary voltage for a
     *        trial differential current, without touching the state.
     */
    struct LoopState {
        double base0 = 0.0;     // lambda + T/2 * vPrev
        double hz = 0.0;        // T/2 * Zaa
        double hzOverLp = 0.0, invKnee = 1.0, knee = 1.0, z = 0.0, linearScale = 1.0, invLp = 0.0;
    };
    [[nodiscard]] LoopState loopState() const noexcept {
        const double z = static_cast<double>(zPrimary_);
        return {lambda_ + halfT_ * vPrev_, halfT_ * z, halfT_ * z / lp_, invKnee_, knee_, z, linearSolveScale_, 1.0 / lp_};
    }
    /**
     * @brief Anode-to-anode voltage for the trial differential current iD
     *        (same equations and tolerances as processSample).
     * @param lambda  receives the trial flux linkage.
     * @param dVdiD   receives dVaa/diD (analytic).
     */
    static inline double solvePrimary(const LoopState& s, double iD, double& lambda, double& dVdiD) noexcept {
        const double base = s.base0 + s.hz * iD;
        double l = base * s.linearScale;
        double x8 = pow8(l * s.invKnee);
        if (x8 >= 1.0e-9) {
            const double tol = 1.0e-10 * s.knee;   // tighter than processSample: inside a Newton Jacobian
            for (int it = 0; it < 30; ++it) {
                const double g = l + s.hzOverLp * l * (1.0 + x8) - base;
                const double step = g / (1.0 + s.hzOverLp * (1.0 + 9.0 * x8));
                l -= step;
                x8 = pow8(l * s.invKnee);
                if (std::abs(step) <= tol) break;
            }
        }
        lambda = l;
        // Vaa = (lambda - base0) / (T/2); dlambda/diD = hz / (1 + hzOverLp (1 + 9 x^8))
        const double dl = s.hz / (1.0 + s.hzOverLp * (1.0 + 9.0 * x8));
        dVdiD = dl * s.z / s.hz;
        return s.z * (iD - l * (1.0 + x8) * s.invLp);
    }
    /// Commit a state solved externally with solvePrimary (and the secondary low-pass).
    inline void commitLoop(double lambda, double vAa, double secondaryLowpass) noexcept {
        lambda_ = lambda; vPrev_ = vAa; lpState_ = static_cast<float>(secondaryLowpass);
    }
    [[nodiscard]] inline double getLowpassState() const noexcept { return lpState_; }
    [[nodiscard]] inline double getLowpassCoeff() const noexcept { return lpCoeff_; }
    [[nodiscard]] inline double getPrimaryVoltage() const noexcept { return vPrev_; }

    [[nodiscard]] inline double magnetisingCurrent(double l, double* dIdL = nullptr) const noexcept {
        const double x = l / knee_;
        const double x2 = x * x;
        const double x4 = x2 * x2;
        const double x8 = x4 * x4;
        if (dIdL != nullptr) *dIdL = (1.0 + 9.0 * x8) / lp_;
        return l * (1.0 + x8) / lp_;
    }

    [[nodiscard]] static inline double pow8(double x) noexcept {
        const double x2 = x * x;
        const double x4 = x2 * x2;
        return x4 * x4;
    }

    [[nodiscard]] inline double getFluxLinkage() const noexcept { return lambda_; }
    [[nodiscard]] inline double getKneeFluxLinkage() const noexcept { return knee_; }
    [[nodiscard]] inline double getPrimaryInductance() const noexcept { return lp_; }
    [[nodiscard]] inline float getPrimaryImpedance() const noexcept { return zPrimary_; }
    [[nodiscard]] inline float getTurnsRatio() const noexcept { return turnsRatio_; }

private:
    void updateTurnsRatio() noexcept {
        turnsRatio_ = std::sqrt(zPrimary_ / zSecondary_);
        invTurnsRatio_ = 1.0f / turnsRatio_;
    }

    double sampleRate_ = 48000.0;
    double halfT_ = 0.5 / 48000.0;
    double linearSolveScale_ = 1.0;
    float zPrimary_;
    float zSecondary_;
    double lp_;
    double knee_;
    double invKnee_;
    float turnsRatio_ = 1.0f;
    float invTurnsRatio_ = 1.0f;
    float lpCoeff_ = 0.75f;
    float lpState_ = 0.0f;
    double lambda_ = 0.0;
    double vPrev_ = 0.0;
};

} // namespace dsp::circuits::poweramps
