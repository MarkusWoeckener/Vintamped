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
// BassmanCabinet.h: minimum phase from the published 8-ohm on-axis SPL (real cepstrum),
// generated at the host rate, unity at 1 kHz. NOT a measured cabinet, microphone or room.
// No guessed resonators, mic EQ, open-back filter or stereo delay are added.
// Sources/limits: docs/reference-data/{deluxe,greenback,blue-alnico,v30}-cabinet/README.md.
// generate() allocates FFT buffers: call during prepare only.
struct DriverProxyCabinet {
    static constexpr std::size_t capacity = 8192;

    // Which driver curve each legacy cabinet slot now uses.
    static bool covers(dsp::circuits::CabType cab) noexcept {
        using C = dsp::circuits::CabType;
        return cab == C::Deluxe1x12 || cab == C::Greenback4x12 || cab == C::BlueAlnico2x12 || cab == C::Vintage30_4x12;
    }

    // Fixed line-level gain per slot: the former synthetic IR's left-channel 1 kHz gain at
    // 48 kHz, so the factory presets keep their 1 kHz loudness. Same value at every host rate.
    // Continuity only; no absolute SPL claim.
    static float outputGain(dsp::circuits::CabType cab) noexcept {
        using C = dsp::circuits::CabType;
        switch (cab) {
            case C::Deluxe1x12: return 3.1872801f;
            case C::Greenback4x12: return 3.8348940f;
            case C::BlueAlnico2x12: return 2.8547163f;
            case C::Vintage30_4x12: return 4.0051612f;
            default: return 1.f;
        }
    }

    // Published curve relative to its 1 kHz value. Outside 20 Hz - 20 kHz the magnitude
    // continues at 12 dB/oct below and 24 dB/oct above (as BassmanCabinet).
    static double responseDb(dsp::circuits::CabType cab, double f) noexcept {
        using C = dsp::circuits::CabType;
        switch (cab) {
            case C::Deluxe1x12: return lookup(driver_data::deluxeC12NResponse, driver_data::deluxeC12NReferenceDb, f);
            case C::Greenback4x12: return lookup(driver_data::greenbackG12MResponse, driver_data::greenbackG12MReferenceDb, f);
            case C::BlueAlnico2x12: return lookup(driver_data::blueAlnicoResponse, driver_data::blueAlnicoReferenceDb, f);
            case C::Vintage30_4x12: return lookup(driver_data::vintage30Response, driver_data::vintage30ReferenceDb, f);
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
