#pragma once
// TEST BUILD ONLY (#116 A/B listening test, not for merge).
// Physically simulated Blackface 1x12 IRs (see SimCabinet116Data.h), resampled from 48 kHz
// to the host rate with a Kaiser-windowed sinc. Level match for the A/B: the mean power
// over 200 Hz - 5 kHz (log spaced) equals that of the Blackface1x12 proxy (a single 1 kHz
// point would land on a comb notch of the close-mic response).
// generate() runs during prepare only.
#include "SimCabinet116Data.h"
#include "DriverProxyCabinet.h"
#include <complex>
#include <vector>
#include "dsp/circuits/RigEnums.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
namespace dsp::convolver {
struct SimCabinet116 {
    static constexpr std::size_t capacity = 8192;
    static bool covers(dsp::circuits::CabType cab) noexcept {
        using C = dsp::circuits::CabType;
        return cab == C::Blackface1x12SimClose || cab == C::Blackface1x12SimAxis || cab == C::Blackface1x12SimFront1m;
    }
    static std::span<const float> source(dsp::circuits::CabType cab) noexcept {
        using C = dsp::circuits::CabType;
        if (cab == C::Blackface1x12SimAxis) return sim116::kSimAxis;
        if (cab == C::Blackface1x12SimFront1m) return sim116::kSimFront1m;
        return sim116::kSimClose;
    }
    static double besselI0(double x) noexcept {
        double s = 1, t = 1;
        for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; }
        return s;
    }
    static double bandPowerDb(const float* x, std::size_t n, double rate) noexcept {
        double sum = 0; int count = 0;
        for (double f = 200; f <= 5000; f *= std::pow(2., 1. / 24), ++count) {
            std::complex<double> h = 0;
            for (std::size_t k = 0; k < n; ++k) h += double(x[k]) * std::polar(1.0, -2 * std::numbers::pi * f * k / rate);
            sum += std::norm(h);
        }
        return 10 * std::log10(sum / count);
    }
    static std::size_t generate(dsp::circuits::CabType cab, double rate, float* out) {
        if (out == nullptr || !covers(cab)) return 0;
        if (!std::isfinite(rate) || rate <= 0) rate = 48000;
        rate = std::clamp(rate, 8000., 384000.);
        const auto src = source(cab);
        const double ratio = rate / sim116::kRate;                 // output samples per input sample
        const double cutoff = std::min(1.0, ratio);                // anti-alias when downsampling
        constexpr int half = 32; constexpr double beta = 8.0;
        const std::size_t length = std::min(capacity, std::size_t(std::lround(src.size() * ratio)));
        const double i0b = besselI0(beta);
        for (std::size_t n = 0; n < length; ++n) {
            const double t = n / ratio;                            // position in input samples
            const int c = int(std::floor(t));
            const int span = int(std::ceil(half / cutoff));
            double acc = 0;
            for (int k = c - span + 1; k <= c + span; ++k) {
                if (k < 0 || k >= int(src.size())) continue;
                const double x = (t - k) * cutoff;
                if (std::abs(x) >= half) continue;
                const double sinc = x == 0 ? 1 : std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
                const double r = x / half;
                acc += src[std::size_t(k)] * cutoff * sinc * besselI0(beta * std::sqrt(1 - r * r)) / i0b;
            }
            out[n] = float(acc);
        }
        std::vector<float> proxy(capacity);
        const std::size_t m = DriverProxyCabinet::generate(dsp::circuits::CabType::Blackface1x12, rate, proxy.data());
        const double ratioDb = bandPowerDb(proxy.data(), m, rate) - bandPowerDb(out, length, rate);
        const float g = float(std::pow(10., ratioDb / 20));
        for (std::size_t n = 0; n < length; ++n) out[n] *= g;
        return length;
    }
};
} // namespace dsp::convolver
