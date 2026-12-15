#pragma once
// Excursion-dependent driver parameters on a uniform excursion grid: force factor Bl(x), suspension
// stiffness Kms(x) and voice-coil inductance Le(x), each normalised to its rest value (x = 0).
// x > 0 is coil out of the gap (towards the cone). Values between nodes use cubic Hermite
// interpolation with central-difference slopes (C1, so Newton and RK4 stages see a continuous
// stiffness); outside the grid Bl and Le hold their end values and Kms continues with its end slope.
#include <algorithm>
#include <cmath>

namespace dsp::speaker {

struct SpeakerCurves {
    static constexpr int kPoints = 81;
    float x0 = -0.010f;    // first node [m]
    float dx = 0.00025f;   // node spacing [m]
    float bl[kPoints]{};
    float kms[kPoints]{};
    float le[kPoints]{};

    struct Value { float f, df; };   // value and slope [1/m]

    [[nodiscard]] static Value eval(const float* t, float x0, float dx, float x, bool extrapolate) noexcept {
        const float u = (x - x0) / dx;
        if (!(u > 0.0f)) {
            const float s = (t[1] - t[0]) / dx;
            return extrapolate ? Value{t[0] + s * (x - x0), s} : Value{t[0], 0.0f};
        }
        if (u >= float(kPoints - 1)) {
            const float s = (t[kPoints - 1] - t[kPoints - 2]) / dx;
            return extrapolate ? Value{t[kPoints - 1] + s * (x - x0 - dx * float(kPoints - 1)), s}
                               : Value{t[kPoints - 1], 0.0f};
        }
        const int i = std::min(int(u), kPoints - 2);
        const float s = u - float(i);
        const float p0 = t[i], p1 = t[i + 1];
        const float m0 = 0.5f * (t[std::min(i + 1, kPoints - 1)] - t[std::max(i - 1, 0)]);
        const float m1 = 0.5f * (t[std::min(i + 2, kPoints - 1)] - t[i]);
        const float s2 = s * s, s3 = s2 * s;
        const float f = (2 * s3 - 3 * s2 + 1) * p0 + (s3 - 2 * s2 + s) * m0 + (-2 * s3 + 3 * s2) * p1 + (s3 - s2) * m1;
        const float d = (6 * s2 - 6 * s) * p0 + (3 * s2 - 4 * s + 1) * m0 + (-6 * s2 + 6 * s) * p1 + (3 * s2 - 2 * s) * m1;
        return {f, d / dx};
    }
    [[nodiscard]] Value blAt(float x) const noexcept { return eval(bl, x0, dx, x, false); }
    [[nodiscard]] Value kmsAt(float x) const noexcept { return eval(kms, x0, dx, x, true); }
    [[nodiscard]] Value leAt(float x) const noexcept { return eval(le, x0, dx, x, false); }
};

} // namespace dsp::speaker
