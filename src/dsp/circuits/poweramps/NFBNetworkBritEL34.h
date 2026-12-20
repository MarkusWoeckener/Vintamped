#pragma once

#include <algorithm>
#include <cmath>

namespace dsp::circuits::poweramps {

/**
 * @brief Brit negative feedback and PRESENCE network (Unicord 70-6-11 / 70-19-11; the Brit
 *        KT66 '65 head drawing has the same network with 27k).
 *
 *   47k from the 16 Ohm tap to node F (the bottom of the phase inverter's 10k tail and the
 *   0.1 uF of the second grid). From F the 5k PRESENCE pot runs to ground; its wiper goes
 *   to ground through 0.1 uF. Clockwise the wiper reaches F and the 0.1 uF shunts the
 *   feedback at high frequencies (more presence).
 *   The drawings print "47K (100K)" for the feedback resistor; the 47k value is used.
 *   PRESENCE taper is not printed: linear.
 *
 * Shunt impedance of F: Z(s) = Ru + Rl / (1 + s Rl C) with Ru = (1 - p) 5k, Rl = p 5k.
 * vF = (k G vSec + iPI) / (G + 1 / Z), k = sqrt(16 / 8) (the model's secondary voltage is
 * the 8 Ohm load), G = 1 / 47k. The phase inverter's return current enters as a Norton
 * source (same scheme as NFBNetworkBritLead). Bilinear transform, first order.
 */
template <int FeedbackOhm>
class NFBNetworkBrit {
public:
    static constexpr double kRfb = static_cast<double>(FeedbackOhm);
    static constexpr double kRpot = 5000.0;
    static constexpr double kC = 0.1e-6;
    static constexpr double kTapScale = 1.4142135623730951; // sqrt(16 / 8)

    NFBNetworkBrit() noexcept { update(); }

    void prepare(double rate) noexcept { rate_ = std::max(rate, 1000.0); update(); reset(); }
    void reset() noexcept { s1_ = 0.0; }

    void setPresence(float p) noexcept {
        const double v = std::clamp(static_cast<double>(p), 0.0, 1.0);
        if (v == presence_) return;
        presence_ = v; update();
    }
    [[nodiscard]] float getPresence() const noexcept { return static_cast<float>(presence_); }

    /// DC resistance of node F to ground (5k pot || feedback resistor via the secondary).
    [[nodiscard]] static constexpr double dcResistance() noexcept { return kRpot * kRfb / (kRpot + kRfb); }

    /**
     * @param vSec secondary voltage across the 8 Ohm load (V)
     * @param iFromPI current from the phase inverter into node F (A)
     * @return AC voltage at node F (V)
     */
    [[nodiscard]] float processSample(float vSec, float iFromPI = 0.0f) noexcept {
        const double in = static_cast<double>(vSec) + static_cast<double>(iFromPI) * kRfb / kTapScale;
        const double out = b0_ * in + s1_;
        s1_ = b1_ * in - a1_ * out;
        return static_cast<float>(out);
    }

    /// |vF / vSec| at DC (open phase inverter).
    [[nodiscard]] double dcGain() const noexcept { return kTapScale * dcResistance() / kRfb; }

private:
    void update() noexcept {
        const double G = 1.0 / kRfb;
        const double Ru = std::max(1.0e-3, (1.0 - presence_) * kRpot);
        const double Rl = std::max(1.0e-3, presence_ * kRpot);
        // H(s) = k G (Ru + Rl + s Ru Rl C) / (G (Ru + Rl + s Ru Rl C) + 1 + s Rl C)
        const double n0 = kTapScale * G * (Ru + Rl), n1 = kTapScale * G * Ru * Rl * kC;
        const double d0 = G * (Ru + Rl) + 1.0, d1 = G * Ru * Rl * kC + Rl * kC;
        const double K = 2.0 * rate_;
        const double A0 = d0 + d1 * K;
        b0_ = (n0 + n1 * K) / A0;
        b1_ = (n0 - n1 * K) / A0;
        a1_ = (d0 - d1 * K) / A0;
    }

    double rate_ = 48000.0;
    double presence_ = 0.5;
    double b0_ = 0, b1_ = 0, a1_ = 0, s1_ = 0;
};

/// Brit EL34 '69: 47k from the 16 Ohm tap.
using NFBNetworkBritEL34 = NFBNetworkBrit<47000>;
/// Brit KT66 '65 head (drtube jtm45tr.gif): 27k from the 16 Ohm tap, same PRESENCE network.
using NFBNetworkBritKT66Head = NFBNetworkBrit<27000>;

} // namespace dsp::circuits::poweramps
