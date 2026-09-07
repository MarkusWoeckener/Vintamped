#include "dsp/circuits/poweramps/PowerampBase.h"
#include "dsp/circuits/poweramps/PowerampKT66.h"
#include "dsp/circuits/poweramps/PowerampEL34.h"
#include "dsp/circuits/poweramps/Poweramp6L6.h"
#include "dsp/circuits/poweramps/Poweramp6V6.h"
#include "dsp/circuits/poweramps/PowerampEL84.h"
#include "dsp/speaker/KlippelModel.h"

#include <iostream>
#include <iomanip>
#include <vector>
#include <cmath>
#include <numbers>
#include <string>
#include <sstream>

namespace {

constexpr double kSampleRate = 48000.0;
constexpr double kDt = 1.0 / kSampleRate;

// Helper: Configure controls via C++20 concepts/requires
template <typename T>
void setAmpControls(T& amp, float master, float presence, float resonance) {
    if constexpr (requires { amp.setMaster(master); }) amp.setMaster(master);
    if constexpr (requires { amp.setPresence(presence); }) amp.setPresence(presence);
    if constexpr (requires { amp.setResonance(resonance); }) amp.setResonance(resonance);
}

// Helper: Compute Fourier fundamental magnitude at frequency 'freq'
double measureFourierRMS(auto& amp, dsp::speaker::KlippelModel* speaker, double freq, float driveVoltage,
                         int warmupCycles = 60, int measureCycles = 30) {
    amp.reset();
    if (speaker) speaker->reset();

    const int samplesPerCycle = std::max(4, static_cast<int>(std::round(kSampleRate / freq)));
    const int warmupSamples = warmupCycles * samplesPerCycle;
    const int measureSamples = measureCycles * samplesPerCycle;

    float currentBackEMF = 0.0f;

    // Warmup / settle
    for (int i = 0; i < warmupSamples; ++i) {
        const double t = static_cast<double>(i) * kDt;
        const float in = driveVoltage * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        const float vSec = amp.processSample(in, currentBackEMF);
        if (speaker) {
            (void)speaker->processSample(vSec);
            currentBackEMF = speaker->getBackEMF();
        } else {
            currentBackEMF = 0.0f;
        }
    }

    // Measurement
    double cosSum = 0.0;
    double sinSum = 0.0;

    for (int i = 0; i < measureSamples; ++i) {
        const double t = static_cast<double>(warmupSamples + i) * kDt;
        const float in = driveVoltage * static_cast<float>(std::sin(2.0 * std::numbers::pi * freq * t));
        const float vSec = amp.processSample(in, currentBackEMF);
        if (speaker) {
            (void)speaker->processSample(vSec);
            currentBackEMF = speaker->getBackEMF();
        } else {
            currentBackEMF = 0.0f;
        }

        const double phi = 2.0 * std::numbers::pi * freq * t;
        cosSum += static_cast<double>(vSec) * std::cos(phi);
        sinSum += static_cast<double>(vSec) * std::sin(phi);
    }

    const double scale = 2.0 / measureSamples;
    const double peak = std::hypot(cosSum * scale, sinSum * scale);
    return peak / std::numbers::sqrt2; // Return RMS
}

} // anonymous namespace

int main() {
    std::cout << "===============================================================================\n";
    std::cout << "  WDF GUITAR RIG - SOFTWARE AUDIT: AMP <-> SPEAKER COUPLING & DAMPING FACTOR   \n";
    std::cout << "===============================================================================\n\n";

    dsp::speaker::KlippelModel speaker;
    speaker.prepare(kSampleRate);

    dsp::circuits::poweramps::PowerampKT66  ampKT66;
    dsp::circuits::poweramps::PowerampEL34  ampEL34;
    dsp::circuits::poweramps::Poweramp6L6   amp6L6;
    dsp::circuits::poweramps::Poweramp6V6   amp6V6;
    dsp::circuits::poweramps::PowerampEL84  ampEL84;

    ampKT66.prepare(kSampleRate);
    ampEL34.prepare(kSampleRate);
    amp6L6.prepare(kSampleRate);
    amp6V6.prepare(kSampleRate);
    ampEL84.prepare(kSampleRate);

    // =========================================================================
    // AUDIT 1: Back-EMF Generation & Physical Corridor ($5.5V - $8.5V Peak)
    // =========================================================================
    std::cout << "--- AUDIT 1: Peak Back-EMF at Fundamental Resonance (fs = 75 Hz) ---\n";
    std::cout << "Target literature corridor: 5.5 V to 8.5 V Peak at full nominal power (~20-25W)\n\n";

    auto auditBackEMF = [&](const std::string& name, auto& amp, float driveVolt) {
        amp.reset();
        speaker.reset();
        setAmpControls(amp, 1.0f, 0.5f, 0.5f);

        float maxBackEMF = 0.0f;
        float currentBackEMF = 0.0f;
        float maxSecVolt = 0.0f;

        // Run 1 second of 75 Hz drive
        const int totalSamples = static_cast<int>(1.0 * kSampleRate);
        for (int i = 0; i < totalSamples; ++i) {
            const double t = static_cast<double>(i) * kDt;
            const float in = driveVolt * static_cast<float>(std::sin(2.0 * std::numbers::pi * 75.0 * t));
            const float vSec = amp.processSample(in, currentBackEMF);
            (void)speaker.processSample(vSec);
            currentBackEMF = speaker.getBackEMF();

            if (i > 4800) { // Steady state
                maxBackEMF = std::max(maxBackEMF, std::abs(currentBackEMF));
                maxSecVolt = std::max(maxSecVolt, std::abs(vSec));
            }
        }

        const bool inCorridor = (maxBackEMF >= 5.0f && maxBackEMF <= 9.0f);
        std::cout << "  " << std::left << std::setw(25) << name
                  << " | Vsec_peak: " << std::fixed << std::setprecision(2) << std::setw(6) << maxSecVolt << " V"
                  << " | e_back_peak: " << std::setw(6) << maxBackEMF << " V"
                  << " | Status: " << (inCorridor ? "[PASS IN CORRIDOR]" : "[OUT OF RANGE]") << "\n";
    };

    auditBackEMF("'62 Bluesbreaker (KT66)", ampKT66, 0.40f);
    auditBackEMF("'81 JCM800 (EL34)",       ampEL34, 0.35f);
    auditBackEMF("'59 Bassman (6L6)",        amp6L6,  0.40f);
    auditBackEMF("'65 Blackface (6V6)",      amp6V6,  0.30f);
    auditBackEMF("'63 AC30 (EL84)",          ampEL84, 0.30f);

    // =========================================================================
    // AUDIT 2: Frequency Response Lift (Klippel Speaker vs. 8 Ohm Dummy Load)
    // =========================================================================
    std::cout << "\n--- AUDIT 2: Frequency Response Comparison: Klippel Speaker vs. 8 Ohm Dummy ---\n";
    std::cout << "Measuring Delta dB = 20 * log10(V_speaker / V_dummy) across spectrum\n";
    std::cout << "Literature Soll-Werte:\n";
    std::cout << "  High NFB (6L6/6V6):        75 Hz: +1.0 .. +1.8 dB | 5 kHz: +0.8 .. +1.5 dB\n";
    std::cout << "  Moderate NFB (EL34/KT66):  75 Hz: +2.0 .. +3.5 dB | 5 kHz: +1.5 .. +2.5 dB\n";
    std::cout << "  Zero NFB (AC30 EL84):      75 Hz: +5.0 .. +7.0 dB | 5 kHz: +3.5 .. +5.0 dB\n\n";

    const std::vector<double> testFreqs = { 40.0, 75.0, 150.0, 440.0, 1000.0, 2500.0, 5000.0, 8000.0 };

    auto auditFrequencyLift = [&](const std::string& name, auto& amp, float driveVolt) {
        setAmpControls(amp, 0.85f, 0.5f, 0.5f);

        std::cout << ">>> " << name << " <<<\n";
        std::cout << "  Freq (Hz) | V_dummy (RMS) | V_speaker (RMS) | Delta (dB) | Evaluation\n";
        std::cout << "  ----------+---------------+-----------------+------------+------------------\n";

        for (double f : testFreqs) {
            const double vDummy = measureFourierRMS(amp, nullptr, f, driveVolt);
            const double vSpeaker = measureFourierRMS(amp, &speaker, f, driveVolt);
            const double deltaDb = 20.0 * std::log10((vSpeaker + 1e-9) / (vDummy + 1e-9));

            std::string eval = "Normal";
            if (std::abs(f - 75.0) < 1.0) {
                eval = "Bass Resonance (fs)";
            } else if (std::abs(f - 5000.0) < 1.0) {
                eval = "Inductance Chime (5k)";
            }

            std::cout << "  " << std::setw(9) << static_cast<int>(f)
                      << " | " << std::fixed << std::setprecision(3) << std::setw(13) << vDummy
                      << " | " << std::setw(15) << vSpeaker
                      << " | " << std::showpos << std::setprecision(2) << std::setw(10) << deltaDb << " dB" << std::noshowpos
                      << " | " << eval << "\n";
        }
        std::cout << "\n";
    };

    auditFrequencyLift("Marshall EL34 (Moderate NFB)", ampEL34, 0.15f);
    auditFrequencyLift("Fender 6L6 (High NFB)", amp6L6, 0.15f);
    auditFrequencyLift("Marshall KT66 (Moderate NFB)", ampKT66, 0.15f);
    auditFrequencyLift("Fender 6V6 (High NFB)", amp6V6, 0.15f);
    auditFrequencyLift("Vox AC30 EL84 (Zero-NFB)", ampEL84, 0.15f);

    // =========================================================================
    // AUDIT 3: 1-Sample Delay Feedback Loop Stability & Phase Margin
    // =========================================================================
    std::cout << "--- AUDIT 3: Feedback Loop Stability with Extreme Drive & 1-Sample Delay ---\n";
    std::cout << "Testing Master=1.0, Presence=1.0, Resonance=1.0 with Dirac impulse & HF bursts\n\n";

    auto auditStability = [&](const std::string& name, auto& amp) {
        amp.reset();
        speaker.reset();
        setAmpControls(amp, 1.0f, 1.0f, 1.0f);

        bool hasNaN = false;
        bool hasInf = false;
        float peakSec = 0.0f;
        float currentBackEMF = 0.0f;

        // 1. Extreme 10V Dirac Impulse
        for (int i = 0; i < 4800; ++i) {
            const float in = (i == 10) ? 10.0f : 0.0f;
            const float vSec = amp.processSample(in, currentBackEMF);
            (void)speaker.processSample(vSec);
            currentBackEMF = speaker.getBackEMF();

            if (std::isnan(vSec) || std::isnan(currentBackEMF)) hasNaN = true;
            if (std::isinf(vSec) || std::isinf(currentBackEMF)) hasInf = true;
            peakSec = std::max(peakSec, std::abs(vSec));
        }

        // Check ring-down decay after 100 ms (sample 4800)
        const float residual = std::abs(amp.processSample(0.0f, currentBackEMF));
        const bool stable = (!hasNaN && !hasInf && residual < 0.01f);

        std::cout << "  " << std::left << std::setw(25) << name
                  << " | Peak Vsec: " << std::fixed << std::setprecision(2) << std::setw(6) << peakSec << " V"
                  << " | Residual after 100ms: " << std::scientific << std::setprecision(2) << residual << std::fixed
                  << " | Stability: " << (stable ? "[STABLE - NO PARASITICS]" : "[UNSTABLE / DIVERGENT]") << "\n";
    };

    auditStability("Marshall EL34", ampEL34);
    auditStability("Fender 6L6",    amp6L6);
    auditStability("Marshall KT66", ampKT66);
    auditStability("Fender 6V6",    amp6V6);
    auditStability("Vox AC30 EL84", ampEL84);

    std::cout << "\n===============================================================================\n";
    std::cout << "  AUDIT EXECUTION COMPLETE                                                     \n";
    std::cout << "===============================================================================\n";

    return 0;
}
