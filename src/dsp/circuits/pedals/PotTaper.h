#pragma once

#include <cmath>

namespace dsp::circuits::pedals::taper {

/**
 * @brief Commercial audio (log, "A") potentiometer track: fraction of the
 * total resistance between the CCW end and the wiper at rotation x in [0, 1].
 *
 * Exponential law through 10 % of the track at mid rotation
 * ((e^(k x) - 1) / (e^k - 1), e^(k/2) = 9), the same curve the AB763
 * tremolo uses. Ends are exact (0 -> 0, 1 -> 1).
 */
[[nodiscard]] inline double audio(double x) noexcept {
    constexpr double k = 4.394449154672439;
    constexpr double denom = 80.0; // e^k - 1 = 81 - 1
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    return (std::exp(k * x) - 1.0) / denom;
}

/**
 * @brief "W" / EQ taper (TS and BOSS tone pots): audio law on the first half
 * of the rotation, mirrored reverse-audio law on the second half. Point
 * symmetric about the centre (0.5 -> 0.5), 5 % of the track at 25 % rotation.
 */
[[nodiscard]] inline double w(double x) noexcept {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    return x <= 0.5 ? 0.5 * audio(2.0 * x) : 1.0 - 0.5 * audio(2.0 * (1.0 - x));
}

} // namespace dsp::circuits::pedals::taper
