#pragma once
#include "DriverProxyCabinetData.h"
#include "PartitionedConvolver.h"
#include "dsp/circuits/RigEnums.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>
namespace dsp::convolver {
// Cabinet proxies built from manufacturer driver frequency curves, the same way as
// Tweed4x10Cabinet.h: minimum phase from the published 8-ohm on-axis SPL (real cepstrum),
// generated at the host rate, unity at 1 kHz. NOT a measured cabinet, microphone or room.
// No guessed resonators, mic EQ, open-back filter or stereo delay are added.
// Sources/limits: docs/reference-data/{deluxe,greenback,blue-alnico,v30,tweed-1x8}-cabinet/README.md.
// generate() allocates FFT buffers: call during prepare only.
struct DriverProxyCabinet {
    static constexpr std::size_t capacity = 8192;

    // Which driver curve each legacy cabinet slot now uses.
    static bool covers(dsp::circuits::CabType cab) noexcept {
        using C = dsp::circuits::CabType;
        return cab == C::Blackface1x12 || cab == C::Brit25W4x12 || cab == C::BlueAlnico2x12 || cab == C::Brit60W4x12 || cab == C::Tweed1x8
            || cab == C::BlueAlnico1x12 || cab == C::Tweed1x12 || cab == C::Blackface1x10 || cab == C::Blackface2x12;
    }

    // Published curve relative to its 1 kHz value. Outside 20 Hz - 20 kHz the magnitude
    // continues at 12 dB/oct below and 24 dB/oct above (as Tweed4x10Cabinet).
    static double responseDb(dsp::circuits::CabType cab, double f) noexcept {
        using C = dsp::circuits::CabType;
        switch (cab) {
            case C::Blackface1x12:
            case C::Blackface2x12: // same driver, two of it
                return lookup(driver_data::blackfaceC12NResponse, driver_data::blackfaceC12NReferenceDb, f);
            case C::Brit25W4x12: return lookup(driver_data::brit25WG12MResponse, driver_data::brit25WG12MReferenceDb, f);
            case C::BlueAlnico2x12:
            case C::BlueAlnico1x12: // same driver, one of it
                return lookup(driver_data::blueAlnicoResponse, driver_data::blueAlnicoReferenceDb, f);
            case C::Brit60W4x12: return lookup(driver_data::brit60WResponse, driver_data::brit60WReferenceDb, f);
            case C::Tweed1x8: return lookup(driver_data::tweed1x8P8RResponse, driver_data::tweed1x8P8RReferenceDb, f);
            case C::Tweed1x12: return lookup(driver_data::tweed1x12P12RResponse, driver_data::tweed1x12P12RReferenceDb, f);
            case C::Blackface1x10: return lookup(driver_data::blackface1x10C10RResponse, driver_data::blackface1x10C10RReferenceDb, f);
            default: return 0.;
        }
    }

    static std::size_t generate(dsp::circuits::CabType cab, double rate, float* out) {
        if (out == nullptr || !covers(cab)) return 0;
        if (!std::isfinite(rate) || rate <= 0) rate = 48000;
        rate = std::clamp(rate, 8000., 384000.);
        constexpr std::size_t n = 65536;
        static const FastFFT<n> fft;
        std::vector<float> a(n), b(n), c(n), d(n);
        for (std::size_t k = 0; k < n; ++k) {
            const double f = std::min(k, n - k) * rate / n;
            a[k] = float(std::max(-23.025850929940457, responseDb(cab, f) * std::log(10.) / 20));
        }
        fft.inverse(a.data(), b.data(), c.data(), d.data());
        for (std::size_t k = 1; k < n / 2; ++k) c[k] *= 2;
        std::fill(c.begin() + n / 2 + 1, c.end(), 0.f);
        fft.forward(c.data(), nullptr, a.data(), b.data());
        for (std::size_t k = 0; k < n; ++k) {
            const double e = std::exp(a[k]);
            c[k] = float(e * std::cos(b[k]));
            d[k] = float(e * std::sin(b[k]));
        }
        fft.inverse(c.data(), d.data(), a.data(), b.data());
        const std::size_t length = std::min(capacity, std::size_t(std::lround(2048 * rate / 48000.)));
        const std::size_t fade = std::min(length, std::size_t(std::lround(256 * rate / 48000.)));
        double real = 0, imag = 0;
        for (std::size_t k = 0; k < length; ++k) {
            double value = a[k];
            if (k >= length - fade) value *= .5 * (1 + std::cos(std::numbers::pi * (k - (length - fade)) / (fade - 1)));
            out[k] = float(value);
            const double phase = 2 * std::numbers::pi * 1000 * k / rate;
            real += value * std::cos(phase);
            imag -= value * std::sin(phase);
        }
        const double norm = 1 / std::hypot(real, imag);
        for (std::size_t k = 0; k < length; ++k) out[k] = float(out[k] * norm);
        return length;
    }

private:
    template <std::size_t N>
    static double lookup(const std::array<std::array<double, 2>, N>& p, double referenceDb, double f) noexcept {
        if (!std::isfinite(f) || f <= 0) return -240;
        const double x = std::clamp(f, p.front()[0], p.back()[0]);
        std::size_t lo = 0, hi = N - 1;
        while (lo + 1 < hi) {
            const auto m = (lo + hi) / 2;
            if (p[m][0] < x) lo = m; else hi = m;
        }
        const double t = std::log(x / p[lo][0]) / std::log(p[hi][0] / p[lo][0]);
        double db = p[lo][1] + t * (p[hi][1] - p[lo][1]) - referenceDb;
        if (f < p.front()[0]) db += 40 * std::log10(f / p.front()[0]);
        if (f > p.back()[0]) db -= 80 * std::log10(f / p.back()[0]);
        return db;
    }
};
} // namespace dsp::convolver
