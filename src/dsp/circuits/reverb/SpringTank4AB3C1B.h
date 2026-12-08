#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace dsp::circuits::reverb {

/**
 * @brief Accutronics 4AB3C1B two-spring tank of the Fender AB763 Deluxe Reverb (issue #32).
 *
 * Input: current through the 8 Ohm input coil (A). Output: open-circuit voltage of the
 * 2250 Ohm output coil (V), which drives the V4a grid (220k grid leak, so the coil is
 * essentially unloaded).
 *
 * Model: each spring is a lossy bidirectional waveguide. A wave launched by the input
 * transducer arrives at the output after the spring delay T, is partly reflected, returns to
 * the input, is reflected again, and so on. Each transit is a delay line plus a cascade of
 * stretched first-order allpass filters, the spectral-delay structure of the parametric
 * spring model of Valimaki, Parker and Abel (J. Audio Eng. Soc. 58(7/8), 2010): it gives the
 * frequency-dependent group delay ("chirp", "drip") of helical springs below the transition
 * frequency (~4.4 kHz). Above it a spring passes almost nothing; a lowpass removes the
 * allpass images there.
 *
 * Data (Accutronics part-number tables and application notes, via amplifiedparts.com and
 * sound-au.com "Care and Feeding of Spring Reverb Tanks"):
 *  - Type 4, input A: 8 Ohm at 1 kHz, 0.81 Ohm DC, 1.27 mH, rated 28 mA RMS.
 *  - Output B: 2250 Ohm at 1 kHz, 200 Ohm DC, 270 mH, typical output 6.5 mV RMS
 *    (at rated drive). The tank transfer is calibrated to 6.5 mV / 28 mA = 0.232 V/A as the
 *    RMS gain at 1 kHz averaged over the reverberant response.
 *  - Decay code 3 = long, 2.75 to 4.0 s: T60 = 3.4 s at low/mid frequencies.
 *  - Vintage Accutronics spring delays 33, 37 and 41 ms; which two are in a 4AB3C1B is not
 *    documented: 33 ms and 41 ms are used (assumption).
 *  - Recovery band ~200 Hz to 6 kHz (sound-au): 200 Hz first-order high-pass of the transducers.
 *  - Input transducer saturation: Accutronics states 10 dB headroom over the rated current;
 *    the drive is soft-limited (tanh) at 28 mA RMS + 10 dB = 125 mA peak. The Fender driver
 *    pushes 100-600 mA into the coil, so this limit sets the wet level at normal playing.
 *
 * Assumptions (no measurement of an original tank): dispersion 40 sections, a = 0.6 per
 * transit, transition 4.4 kHz; tanh shape of the saturation; reflection loss split evenly over both ends; T60 at the
 * transition frequency is half the low-frequency T60.
 *
 * Runs at the tank rate (the amp rate divided down to <= 48 kHz); the caller decimates and
 * interpolates. Zero allocation after prepare(), noexcept.
 */
class SpringTank4AB3C1B {
public:
    static constexpr double kTransimpedance = 0.0065 / 0.028;   // V/A, Accutronics typical
    static constexpr double kT60 = 3.4;
    static constexpr std::array<double, 2> kSpringDelay{0.033, 0.041};
    static constexpr int kSections = 40;
    static constexpr double kAllpassA = 0.6;
    static constexpr double kTransition = 4400.0;
    // Rated 28 mA RMS plus Accutronics' stated 10 dB headroom, as a peak current (125 mA).
    static constexpr float kSatCurrent = static_cast<float>(0.028 * 1.4142135623730951 * 3.1622776601683795);

    void prepare(double tankRate) noexcept {
        fs_ = std::max(tankRate, 8000.0);
        stretch_ = std::max(1, static_cast<int>(std::lround(fs_ / (2.0 * kTransition))));
        const double fc = fs_ / (2.0 * stretch_);
        // Group delay of one stretched section at DC: K (1 - a) / (1 + a).
        const double gdDc = stretch_ * (1.0 - kAllpassA) / (1.0 + kAllpassA) * kSections;
        for (size_t s = 0; s < springs_.size(); ++s) {
            auto& sp = springs_[s];
            const int len = std::max(1, static_cast<int>(std::lround(kSpringDelay[s] * fs_ - gdDc)));
            for (auto* line : {&sp.fwd, &sp.bwd}) {
                line->delay.assign(static_cast<size_t>(len), 0.0f);
                line->ap.assign(static_cast<size_t>(kSections * stretch_ * 2), 0.0f);
            }
            // Round trip = 2T: gain at DC and at fc from the T60 targets.
            const double roundTrip = 2.0 * kSpringDelay[s];
            const double g0 = std::pow(10.0, -3.0 * roundTrip / kT60);
            const double gc = std::pow(10.0, -3.0 * roundTrip / (0.5 * kT60));
            // One-pole loop filter H = g0 (1 - p) / (1 - p z^-1): |H(fc)| = gc.
            const double r = gc / g0, c = std::cos(2.0 * std::numbers::pi * fc / fs_);
            // Solve (1-p)^2 / (1 - 2 p c + p^2) = r^2 for p in (0,1).
            const double A = 1.0 - r * r, B = -2.0 + 2.0 * r * r * c, C = 1.0 - r * r;
            double p = 0.0;
            if (std::abs(A) > 1e-12) {
                const double disc = std::max(0.0, B * B - 4.0 * A * C);
                p = (-B - std::sqrt(disc)) / (2.0 * A);
                if (p < 0.0 || p >= 1.0) p = (-B + std::sqrt(disc)) / (2.0 * A);
            }
            sp.pole = static_cast<float>(std::clamp(p, 0.0, 0.99));
            sp.gain = static_cast<float>(g0);
        }
        // Output band: 200 Hz first-order high-pass, 2nd-order Butterworth low-pass at fc.
        hpA_ = static_cast<float>(std::exp(-2.0 * std::numbers::pi * 200.0 / fs_));
        dcA_ = static_cast<float>(std::exp(-2.0 * std::numbers::pi * 20.0 / fs_));
        {
            const double w = std::tan(std::numbers::pi * std::min(fc, 0.45 * fs_) / fs_);
            const double n = 1.0 / (1.0 + std::numbers::sqrt2 * w + w * w);
            lb0_ = w * w * n; lb1_ = 2.0 * lb0_; lb2_ = lb0_;
            la1_ = 2.0 * (w * w - 1.0) * n; la2_ = (1.0 - std::numbers::sqrt2 * w + w * w) * n;
        }
        calibrate();
        reset();
    }

    void reset() noexcept {
        for (auto& sp : springs_) {
            for (auto* line : {&sp.fwd, &sp.bwd}) {
                std::fill(line->delay.begin(), line->delay.end(), 0.0f);
                std::fill(line->ap.begin(), line->ap.end(), 0.0f);
                line->pos = 0; line->apPos = 0; line->last = 0.0f;
            }
            sp.lp = 0.0f;
        }
        hpX_ = hpY_ = 0.0f;
        dcX_ = dcY_ = 0.0f;
        ls1_ = ls2_ = 0.0;
    }

    /** One tank-rate sample: input-coil current (A) -> output-coil voltage (V). */
    [[nodiscard]] inline float process(float inputCurrent) noexcept {
        // A spring passes no DC: 20 Hz DC block on the drive (slow driver drift), then the
        // input transducer, whose magnetic drive saturates softly above the rated headroom.
        const float ac = dcA_ * (dcY_ + inputCurrent - dcX_);
        dcX_ = inputCurrent; dcY_ = ac;
        const float drive = kSatCurrent * std::tanh(ac * (1.0f / kSatCurrent));
        float sum = 0.0f;
        for (auto& sp : springs_) {
            // Wave returning to the input end (backward line output), reflected with loss.
            const float back = sp.bwd.read();
            sp.lp = sp.gain * (1.0f - sp.pole) * back + sp.pole * sp.lp;
            const float fwdIn = drive + sp.lp;
            const float arrived = transit(sp.fwd, fwdIn);
            sum += arrived;
            (void)transit(sp.bwd, arrived);
        }
        // Transducer band and calibration.
        const float hp = hpA_ * (hpY_ + sum - hpX_);
        hpX_ = sum; hpY_ = hp;
        const double y = lb0_ * hp + ls1_;
        ls1_ = lb1_ * hp - la1_ * y + ls2_;
        ls2_ = lb2_ * hp - la2_ * y;
        return static_cast<float>(y * scale_);
    }

    [[nodiscard]] double getScale() const noexcept { return scale_; }
    [[nodiscard]] int getStretch() const noexcept { return stretch_; }
    [[nodiscard]] double getRate() const noexcept { return fs_; }

private:
    struct Line {
        std::vector<float> delay;   // pure delay part of one transit
        std::vector<float> ap;      // per section: K input taps then K output taps
        size_t pos = 0, apPos = 0;
        float last = 0.0f;
        inline float read() const noexcept { return last; }
    };
    struct Spring { Line fwd, bwd; float gain = 0.9f, pole = 0.3f, lp = 0.0f; };

    // One transit: delay line then the stretched allpass cascade.
    inline float transit(Line& l, float in) noexcept {
        float v = l.delay[l.pos];
        l.delay[l.pos] = in;
        if (++l.pos == l.delay.size()) l.pos = 0;
        const int K = stretch_;
        const float a = static_cast<float>(kAllpassA);
        float* buf = l.ap.data();
        const size_t slot = l.apPos;
        for (int s = 0; s < kSections; ++s) {
            float* xs = buf + static_cast<size_t>(s) * 2 * K;
            float* ys = xs + K;
            // y[n] = a x[n] + x[n-K] - a y[n-K]
            const float y = a * v + xs[slot] - a * ys[slot];
            xs[slot] = v; ys[slot] = y;
            v = y;
        }
        l.apPos = (slot + 1 == static_cast<size_t>(K)) ? 0 : slot + 1;
        l.last = v;
        return v;
    }

    // Mean power gain over frequency of a lossy loop with unit first pass is 1/(1-|G|^2);
    // the allpasses do not change magnitudes. Evaluated at 1 kHz with the band filters.
    void calibrate() noexcept {
        const double w = 2.0 * std::numbers::pi * 1000.0 / fs_;
        double power = 0.0;
        for (const auto& sp : springs_) {
            const double p = sp.pole;
            const double g = sp.gain * (1.0 - p) / std::sqrt(1.0 - 2.0 * p * std::cos(w) + p * p);
            power += 1.0 / (1.0 - g * g);
        }
        const double a = hpA_;
        const double hp = std::abs(a) * std::sqrt((2.0 - 2.0 * std::cos(w)) / (1.0 - 2.0 * a * std::cos(w) + a * a));
        // Low-pass magnitude at 1 kHz (bilinear Butterworth).
        const double cw = std::cos(w), c2w = std::cos(2.0 * w), sw = std::sin(w), s2w = std::sin(2.0 * w);
        const double nr = lb0_ + lb1_ * cw + lb2_ * c2w, ni = -(lb1_ * sw + lb2_ * s2w);
        const double dr = 1.0 + la1_ * cw + la2_ * c2w, di = -(la1_ * sw + la2_ * s2w);
        const double lp = std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
        scale_ = kTransimpedance / (std::sqrt(power) * hp * lp);
    }

    double fs_ = 48000.0;
    int stretch_ = 5;
    std::array<Spring, 2> springs_{};
    float hpA_ = 0.97f, hpX_ = 0.0f, hpY_ = 0.0f;
    float dcA_ = 0.997f, dcX_ = 0.0f, dcY_ = 0.0f;
    double lb0_ = 1, lb1_ = 0, lb2_ = 0, la1_ = 0, la2_ = 0, ls1_ = 0, ls2_ = 0;
    double scale_ = 1.0;
};

} // namespace dsp::circuits::reverb