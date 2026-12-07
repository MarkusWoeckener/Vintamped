#include "dsp/wdf/WDFNode.h"
#include "dsp/wdf/WDFLinear.h"
#include "dsp/wdf/WDFAdaptors.h"

#include <iostream>
#include <iomanip>
#include <sstream>
#include <vector>
#include <cmath>
#include <numbers>
#include <string>

namespace {

int g_failedTests = 0;
int g_passedTests = 0;

void reportResult(const std::string& testName, bool passed, const std::string& message = "") {
    if (passed) {
        ++g_passedTests;
        std::cout << "  [PASS] " << testName;
        if (!message.empty()) {
            std::cout << " (" << message << ")";
        }
        std::cout << "\n";
    } else {
        ++g_failedTests;
        std::cout << "  [FAIL] " << testName << " - ERROR: " << message << "\n";
    }
}

// Analytical discrete transfer function of 1st-order RC Lowpass via Bilinear Transform
double rcLowpassExactGainDb(double freq, double R, double C, double sampleRate) {
    const double T = 1.0 / sampleRate;
    const double omega = 2.0 * std::numbers::pi * freq;
    const double omega_w = (2.0 / T) * std::tan(omega * T * 0.5); // Pre-warped angular frequency
    const double denom = std::sqrt(1.0 + (omega_w * R * C) * (omega_w * R * C));
    const double gain = 1.0 / denom;
    return 20.0 * std::log10(gain);
}

// Analytical discrete transfer function of 2nd-order series RLC Bandpass via Bilinear Transform
double rlcBandpassExactGainDb(double freq, double R, double L, double C, double sampleRate) {
    const double T = 1.0 / sampleRate;
    const double omega = 2.0 * std::numbers::pi * freq;
    const double omega_w = (2.0 / T) * std::tan(omega * T * 0.5);
    const double num = omega_w * R * C;
    const double term1 = 1.0 - omega_w * omega_w * L * C;
    const double denom = std::sqrt(term1 * term1 + num * num);
    const double gain = num / denom;
    return 20.0 * std::log10(gain);
}

// Measure steady-state peak gain of a WDF circuit using single-frequency sinusoidal excitation
template <typename ProcessFunc>
double measureSineGainDb(double freq, double sampleRate, int settlePeriods, int measurePeriods, ProcessFunc&& processSample) {
    const double dt = 1.0 / sampleRate;
    const double period = 1.0 / freq;
    const int settleSamples = static_cast<int>(std::ceil(settlePeriods * period * sampleRate));
    const int measureSamples = static_cast<int>(std::ceil(measurePeriods * period * sampleRate));
    const double inputAmplitude = 1.0;

    // Settle phase
    for (int n = 0; n < settleSamples; ++n) {
        const double t = n * dt;
        const float inVal = static_cast<float>(inputAmplitude * std::sin(2.0 * std::numbers::pi * freq * t));
        processSample(inVal);
    }

    // Measurement phase: calculate RMS of output
    double sumSq = 0.0;
    for (int n = 0; n < measureSamples; ++n) {
        const double t = (settleSamples + n) * dt;
        const float inVal = static_cast<float>(inputAmplitude * std::sin(2.0 * std::numbers::pi * freq * t));
        const float outVal = processSample(inVal);
        sumSq += static_cast<double>(outVal) * static_cast<double>(outVal);
    }

    const double rmsOut = std::sqrt(sumSq / measureSamples);
    const double rmsIn = inputAmplitude / std::numbers::sqrt2;
    const double measuredGain = rmsOut / rmsIn;
    return 20.0 * std::log10(std::max(measuredGain, 1.0e-12));
}

void testRCLowpass() {
    std::cout << "\n=== Test 1: RC Lowpass Filter Frequency Response ===\n";
    const double sampleRate = 48000.0;
    const float R_val = 10000.0f; // 10 kOhm
    // Target fc = 1000 Hz: C = 1 / (2 * pi * R * fc)
    const float C_val = static_cast<float>(1.0 / (2.0 * std::numbers::pi * 10000.0 * 1000.0));

    dsp::wdf::Resistor R{R_val};
    dsp::wdf::Capacitor C{C_val, sampleRate};
    dsp::wdf::SeriesAdaptor seriesAdaptor{R, C};
    dsp::wdf::IdealVoltageSource Vs{0.0f};

    seriesAdaptor.prepare(sampleRate);

    const std::vector<double> testFrequencies = {100.0, 500.0, 1000.0, 2500.0, 5000.0, 10000.0};
    constexpr double toleranceDb = 0.05;

    for (double f : testFrequencies) {
        seriesAdaptor.reset();
        Vs.reset();

        auto processSample = [&](float inVal) -> float {
            const float b_tree = seriesAdaptor.reflected();
            Vs.setVoltage(-inVal); // Voltage source boundary condition: v3 = -inVal
            Vs.incident(b_tree);
            const float a_tree = Vs.reflected();
            seriesAdaptor.incident(a_tree);
            return C.getVoltage();
        };

        const double measuredDb = measureSineGainDb(f, sampleRate, 100, 50, processSample);
        const double expectedDb = rcLowpassExactGainDb(f, R_val, C_val, sampleRate);
        const double diffDb = std::abs(measuredDb - expectedDb);

        const bool pass = (diffDb <= toleranceDb);
        std::ostringstream msg;
        msg << std::fixed << std::setprecision(3)
            << "f = " << std::setw(7) << f << " Hz | Measured: " << std::setw(7) << measuredDb
            << " dB | Expected: " << std::setw(7) << expectedDb
            << " dB | Diff: " << std::setw(6) << diffDb << " dB";
        reportResult("RC Lowpass @ " + std::to_string(static_cast<int>(f)) + " Hz", pass, msg.str());
    }
}

void testRLCBandpass() {
    std::cout << "\n=== Test 2: RLC Bandpass Resonant Circuit ===\n";
    const double sampleRate = 48000.0;
    const float R_val = 100.0f;       // 100 Ohm
    const float L_val = 0.01f;        // 10 mH
    const float C_val = 100.0e-9f;    // 100 nF

    // Resonance frequency: f0 = 1 / (2 * pi * sqrt(L * C)) ~ 5032.92 Hz
    const double f0 = 1.0 / (2.0 * std::numbers::pi * std::sqrt(static_cast<double>(L_val) * static_cast<double>(C_val)));

    dsp::wdf::Resistor R{R_val};
    dsp::wdf::Inductor L{L_val, sampleRate};
    dsp::wdf::Capacitor C{C_val, sampleRate};

    dsp::wdf::SeriesAdaptor LC_adaptor{L, C};
    dsp::wdf::SeriesAdaptor totalSeries{R, LC_adaptor};
    dsp::wdf::IdealVoltageSource Vs{0.0f};

    totalSeries.prepare(sampleRate);

    const std::vector<double> testFrequencies = {500.0, 2000.0, f0, 10000.0, 20000.0};
    constexpr double toleranceDb = 0.05;

    for (double f : testFrequencies) {
        totalSeries.reset();
        Vs.reset();

        auto processSample = [&](float inVal) -> float {
            const float b_tree = totalSeries.reflected();
            Vs.setVoltage(-inVal);
            Vs.incident(b_tree);
            const float a_tree = Vs.reflected();
            totalSeries.incident(a_tree);
            return R.getVoltage(); // Output taken across resistor R
        };

        const double measuredDb = measureSineGainDb(f, sampleRate, 150, 100, processSample);
        const double expectedDb = rlcBandpassExactGainDb(f, R_val, L_val, C_val, sampleRate);
        const double diffDb = std::abs(measuredDb - expectedDb);

        const bool pass = (diffDb <= toleranceDb);
        std::ostringstream msg;
        msg << std::fixed << std::setprecision(3)
            << "f = " << std::setw(7) << f << " Hz | Measured: " << std::setw(7) << measuredDb
            << " dB | Expected: " << std::setw(7) << expectedDb
            << " dB | Diff: " << std::setw(6) << diffDb << " dB";
        reportResult("RLC Bandpass @ " + std::to_string(static_cast<int>(f)) + " Hz", pass, msg.str());
    }
}

void testLinearPrimitives() {
    std::cout << "\n=== Test 3: Linear Primitives Unit Checks ===\n";
    const double sr = 48000.0;

    // Resistor
    {
        dsp::wdf::Resistor r{1000.0f};
        r.prepare(sr);
        r.incident(2.5f);
        const float b = r.reflected();
        const bool pass = (b == 0.0f) && (std::abs(r.getR() - 1000.0f) < 1.0e-3f);
        reportResult("Resistor b=0 reflection & port resistance", pass);
    }

    // Capacitor Port Resistance: R_C = 1 / (2 * C * fs)
    {
        const float C_val = 1.0e-6f; // 1 uF
        dsp::wdf::Capacitor c{C_val, sr};
        c.prepare(sr);
        const float expectedR = static_cast<float>(1.0 / (2.0 * 1.0e-6 * 48000.0)); // ~10.4166 Ohm
        const bool passR = std::abs(c.getR() - expectedR) < 1.0e-3f;

        // Wave reflection state check: b[n] = a[n-1]
        c.reset();
        const float b0 = c.reflected();
        c.incident(3.14f);
        const float b1 = c.reflected();
        const bool passWave = (b0 == 0.0f) && (std::abs(b1 - 3.14f) < 1.0e-6f);
        reportResult("Capacitor R_C formula & state delay b[n]=a[n-1]", passR && passWave);
    }

    // Inductor Port Resistance: R_L = 2 * L * fs
    {
        const float L_val = 0.05f; // 50 mH
        dsp::wdf::Inductor l{L_val, sr};
        l.prepare(sr);
        const float expectedR = static_cast<float>(2.0 * 0.05 * 48000.0); // 4800 Ohm
        const bool passR = std::abs(l.getR() - expectedR) < 1.0e-3f;

        // Wave reflection state check: b[n] = -a[n-1]
        l.reset();
        const float b0 = l.reflected();
        l.incident(2.718f);
        const float b1 = l.reflected();
        const bool passWave = (b0 == 0.0f) && (std::abs(b1 - (-2.718f)) < 1.0e-6f);
        reportResult("Inductor R_L formula & state delay b[n]=-a[n-1]", passR && passWave);
    }

    // Potentiometer
    {
        dsp::wdf::Potentiometer pot{100000.0f, 0.3f}; // 100k pot at alpha = 0.3
        const float r1 = pot.getR1();
        const float r2 = pot.getR2();
        const bool passR1 = std::abs(r1 - 30000.0f) < 1.0f;
        const bool passR2 = std::abs(r2 - 70000.0f) < 1.0f;
        const bool passSum = std::abs((r1 + r2) - 100000.0f) < 1.0f;
        reportResult("Potentiometer wiper resistance split R1+R2=R_tot", passR1 && passR2 && passSum);
    }

    // Resistive Voltage Source
    {
        dsp::wdf::ResistiveVoltageSource rvs{5.0f, 600.0f};
        rvs.prepare(sr);
        const float b = rvs.reflected();
        const bool pass = (std::abs(b - 5.0f) < 1.0e-6f) && (std::abs(rvs.getR() - 600.0f) < 1.0e-3f);
        reportResult("ResistiveVoltageSource b=Vs & R=Rs", pass);
    }

    // Ground
    {
        dsp::wdf::Ground gnd;
        gnd.incident(1.23f);
        const float b = gnd.reflected();
        const bool pass = std::abs(b - (-1.23f)) < 1.0e-6f;
        reportResult("Ground reflection b=-a (v=0)", pass);
    }

    // Parallel Adaptor: 2 parallel resistors of 100 Ohm -> Req = 50 Ohm
    {
        dsp::wdf::Resistor r1{100.0f};
        dsp::wdf::Resistor r2{100.0f};
        dsp::wdf::ParallelAdaptor par{r1, r2};
        par.prepare(sr);
        const float req = par.getR();
        const bool pass = std::abs(req - 50.0f) < 1.0e-3f;
        reportResult("ParallelAdaptor equivalent resistance R1||R2", pass);
    }
}

} // anonymous namespace

int main() {
    std::cout << "====================================================\n";
    std::cout << "    WDF GUITAR RIG - UNIT TEST SUITE (C++20)        \n";
    std::cout << "====================================================\n";

    testLinearPrimitives();
    testRCLowpass();
    testRLCBandpass();

    std::cout << "\n====================================================\n";
    std::cout << "SUMMARY: " << g_passedTests << " PASSED, " << g_failedTests << " FAILED.\n";
    std::cout << "====================================================\n";

    return (g_failedTests == 0) ? 0 : 1;
}
