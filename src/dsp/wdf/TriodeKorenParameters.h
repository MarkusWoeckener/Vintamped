#pragma once

namespace dsp::wdf {

/**
 * @brief Norman Koren Triode Model Parameters (12AX7 / ECC83 default).
 */
struct TriodeKorenParameters {
    float mu = 100.0f;       // Amplification factor
    float Kp = 600.0f;       // Koren parameter Kp
    float Kvb = 300.0f;      // Koren parameter Kvb
    float Kg = 1060.0f;      // Koren parameter Kg (anode current scale)
    float Ex = 1.4f;         // Exponent (approx. 1.4)
    float Rg0 = 1000.0f;     // Grid conduction resistance parameter (Ohms)
    bool useDataSheet12AY7 = false; // Nominal manufacturer curve table instead of Koren law
    bool useDataSheet12AX7 = false; // Explicitly selected per calibrated circuit
};

inline TriodeKorenParameters make12AX7Params() noexcept {
    return TriodeKorenParameters{ 100.0f, 600.0f, 300.0f, 1060.0f, 1.4f, 1000.0f };
}

inline TriodeKorenParameters makeDataSheet12AX7Params() noexcept {
    auto p = make12AX7Params();
    p.useDataSheet12AX7 = true;
    return p;
}

inline TriodeKorenParameters make12AY7Params() noexcept {
    // GE 12AY7 nominal plate curves. Grid conduction remains a declared approximation.
    auto p = TriodeKorenParameters{};
    p.useDataSheet12AY7 = true;
    return p;
}

inline TriodeKorenParameters make12AT7ParallelParams() noexcept {
    // 12AT7 / ECC81 twin-triode parallel (Fender AB763 reverb driver): mu ~ 60, rp ~ 5.5k parallel
    return TriodeKorenParameters{ 60.0f, 400.0f, 300.0f, 425.0f, 1.35f, 500.0f };
}

}  // namespace dsp::wdf
