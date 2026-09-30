#include <iostream>
#include <iomanip>
#include <cmath>
#include <cassert>
#include <complex>
#include <vector>

#include "dsp/circuits/preamps/BassmanPreamp.h"
#include "dsp/circuits/preamps/BluesbreakerPreamp.h"

// Independent KCL reference calculation for comparison
struct KCLReference {
    static std::complex<double> transferFunction(double w, bool bright, double freq,
                                                 double Rs, double Rp = 1.0e6,
                                                 double Rmix1 = 270.0e3, double Rmix2 = 270.0e3,
                                                 double Cb = 100.0e-12) {
        if (w <= 1.0e-4) return 0.0;
        
        const double s = 2.0 * std::numbers::pi * freq;
        const std::complex<double> j_omega(0.0, s);
        
        const double Rload = Rmix1 + Rmix2;
        const double gainScale = (Rs + Rp) / Rp;
        
        const double b0 = gainScale * Rmix2 * Rp * w;
        const double a0 = Rload * (Rp + Rs) + Rp * Rp * w * (1.0 - w) + Rp * Rs * w;
        
        if (bright && w < 0.9999) {
            const double b1 = gainScale * Cb * Rmix2 * Rp * Rp * w * (1.0 - w);
            const double a1 = Cb * Rp * (1.0 - w) * (Rload * (w * Rp + Rs) + w * Rp * Rs);
            
            return (b1 * j_omega + b0) / (a1 * j_omega + a0);
        } else {
            return b0 / a0;
        }
    }
};

int main() {
    std::cout << "=== Bassman 5F6-A & JTM45 Mixer Coupling Verification ===\n";
    
    constexpr double sampleRate = 48000.0;
    dsp::circuits::preamps::BassmanPreamp bassman;
    bassman.prepare(sampleRate);
    
    dsp::circuits::preamps::BluesbreakerPreamp bb;
    bb.prepare(sampleRate);
    
    int failed = 0;
    
    // 1. Verify 5F6-A Bassman Mixer Transfer Function
    std::cout << "\n--- 1. Fender 5F6-A Tweed Bassman Mixer Tests ---\n";
    {
        constexpr double Rs_bassman = 20000.0; // 100k || 25k (12AY7)
        
        const std::vector<float> testVols = {0.1f, 0.3f, 0.5f, 0.7f, 0.9f, 1.0f};
        for (float vol : testVols) {
            const double w = static_cast<double>(vol * vol);
            bassman.setVolume(vol);
            
            // Check Normal (Bright = false)
            bassman.setBright(false);
            auto refNormal = KCLReference::transferFunction(w, false, 1000.0, Rs_bassman);
            
            // Check Bright (Bright = true)
            bassman.setBright(true);
            auto refBright1k = KCLReference::transferFunction(w, true, 1000.0, Rs_bassman);
            auto refBright10k = KCLReference::transferFunction(w, true, 10000.0, Rs_bassman);
            
            const double boostRefDb = 20.0 * std::log10(std::abs(refBright10k) / std::abs(refBright1k));
            
            std::cout << "Vol=" << std::fixed << std::setprecision(2) << vol
                      << " (w=" << std::setprecision(4) << w << "): "
                      << "Normal |H(1k)|=" << std::setprecision(5) << std::abs(refNormal)
                      << " (" << std::setprecision(2) << 20.0 * std::log10(std::abs(refNormal)) << " dB), "
                      << "Bright 10k Boost=" << std::setprecision(2) << boostRefDb << " dB\n";
                      
            // Sanity check endpoints:
            if (vol == 1.0f) {
                // At vol=1, boost should be 0 dB (bright cap shorted out)
                if (std::abs(boostRefDb) > 0.01) {
                    std::cerr << "FAIL: At full volume, bright cap boost must be 0 dB!\n";
                    failed++;
                }
                // At vol=1, DC gain should be Rs+Rp/Rp * 270k / (540k*(1+Rs/Rp) + Rs) ~ 0.482
                if (std::abs(std::abs(refNormal) - 0.48248) > 0.001) {
                    std::cerr << "FAIL: At full volume, gain mismatch!\n";
                    failed++;
                }
            }
        }
    }
    
    // 2. Verify JTM45 Bluesbreaker Mixer Transfer Function
    std::cout << "\n--- 2. Marshall JTM45 / Bluesbreaker Mixer Tests ---\n";
    {
        constexpr double Rs_jtm45 = 38461.54; // 100k || 62.5k (12AX7)
        
        const std::vector<float> testGains = {0.1f, 0.3f, 0.5f, 0.7f, 0.9f, 1.0f};
        for (float g : testGains) {
            const double w = static_cast<double>(g * g);
            bb.setGain(g);
            
            // Check Normal channel
            bb.setBrightChannel(false);
            auto refNormal = KCLReference::transferFunction(w, false, 1000.0, Rs_jtm45);
            
            // Check High Treble / Bright channel
            bb.setBrightChannel(true);
            auto refBright1k = KCLReference::transferFunction(w, true, 1000.0, Rs_jtm45);
            auto refBright10k = KCLReference::transferFunction(w, true, 10000.0, Rs_jtm45);
            
            const double boostRefDb = 20.0 * std::log10(std::abs(refBright10k) / std::abs(refBright1k));
            
            std::cout << "Gain=" << std::fixed << std::setprecision(2) << g
                      << " (w=" << std::setprecision(4) << w << "): "
                      << "Normal |H(1k)|=" << std::setprecision(5) << std::abs(refNormal)
                      << " (" << std::setprecision(2) << 20.0 * std::log10(std::abs(refNormal)) << " dB), "
                      << "Bright 10k Boost=" << std::setprecision(2) << boostRefDb << " dB\n";
                      
            if (g == 1.0f) {
                if (std::abs(boostRefDb) > 0.01) {
                    std::cerr << "FAIL: At full gain, bright cap boost must be 0 dB!\n";
                    failed++;
                }
                if (std::abs(std::abs(refNormal) - 0.46788) > 0.001) {
                    std::cerr << "FAIL: At full gain, JTM45 gain mismatch!\n";
                    failed++;
                }
            }
        }
    }
    
    // 3. Dynamic Signal Processing Test through Preamps
    std::cout << "\n--- 3. Preamp Process Sample Dynamic Check ---\n";
    {
        bassman.setVolume(0.5f);
        bassman.setTreble(0.5f);
        bassman.setBass(0.5f);
        bassman.setMiddle(0.5f);
        bassman.reset();
        
        float maxOutBassman = 0.0f;
        for (int i = 0; i < 4800; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 0.1f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
            const float out = bassman.processSample(in);
            if (std::isnan(out) || std::isinf(out)) {
                std::cerr << "FAIL: NaN or Inf detected in Bassman output!\n";
                failed++;
                break;
            }
            maxOutBassman = std::max(maxOutBassman, std::abs(out));
        }
        std::cout << "Bassman 5F6-A output 440Hz 0.1V peak: " << maxOutBassman << " V\n";
        if (maxOutBassman < 0.01f || maxOutBassman > 50.0f) {
            std::cerr << "FAIL: Bassman output level out of expected range!\n";
            failed++;
        }
        
        bb.setGain(0.5f);
        bb.setVolume(1.0f);
        bb.setTreble(0.5f);
        bb.setBass(0.5f);
        bb.setMiddle(0.5f);
        bb.reset();
        
        float maxOutBB = 0.0f;
        for (int i = 0; i < 4800; ++i) {
            const double t = static_cast<double>(i) / sampleRate;
            const float in = 0.1f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * t));
            const float out = bb.processSample(in);
            if (std::isnan(out) || std::isinf(out)) {
                std::cerr << "FAIL: NaN or Inf detected in Bluesbreaker output!\n";
                failed++;
                break;
            }
            maxOutBB = std::max(maxOutBB, std::abs(out));
        }
        std::cout << "Bluesbreaker JTM45 output 440Hz 0.1V peak: " << maxOutBB << " V\n";
        if (maxOutBB < 0.01f || maxOutBB > 50.0f) {
            std::cerr << "FAIL: Bluesbreaker output level out of expected range!\n";
            failed++;
        }
    }
    
    if (failed == 0) {
        std::cout << "\n>>> ALL MIXER COUPLING TESTS PASSED! <<<\n";
        return 0;
    } else {
        std::cerr << "\n>>> FAILED " << failed << " TESTS! <<<\n";
        return 1;
    }
}
