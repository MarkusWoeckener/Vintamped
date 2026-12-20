#pragma once

namespace dsp::wdf {

/**
 * @brief Newton step of an anode-cathode voltage inside a joint circuit solve.
 *
 * Below 0 V a valve carries no anode current and has no slope, right above it the current rises
 * steeply. An unlimited step from either side jumps across the solution there, and the iteration
 * cycles between cut-off and a far-off anode voltage instead of converging. So an anode leaves
 * cut-off at @p entry (a quarter of it at each further visit within the same solve) and comes
 * down to the knee by a factor of four per step at most. Steps that do not touch the knee are
 * unchanged, so the solution and the quadratic convergence near it are too.
 *
 * @param from  anode-cathode voltage the valve was evaluated at (V)
 * @param to    voltage the Newton step asks for (V)
 * @param entry per-valve state, kAnodeEntry at the start of each solve
 */
inline constexpr double kAnodeEntry = 1.0;

[[nodiscard]] inline double limitAnodeStep(double from, double to, double& entry) noexcept {
    if (from <= 0.0) {
        if (to <= entry) return to;
        const double start = entry;
        entry *= 0.25;
        return start;
    }
    if (from > 1.0e-3 && to < 0.25 * from) return 0.25 * from;
    return to;
}

} // namespace dsp::wdf
