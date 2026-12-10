# Bassman 1959 4x10 acoustic proxy

`src/dsp/convolver/Tweed4x10Cabinet.h` replaces an arbitrary damped-oscillator response with Jensen's published modern P10Q 8-ohm magnitude data. It is a source-grounded proxy, not a measured 1959 cabinet or microphone capture.

## Driver identity and source

Fender's own history distinguishes the early 5D6 P10R-equipped four-speaker Bassman from the 1959 5F6-A's upgraded P10Q drivers. That is the basis for selecting P10Q rather than the current P10R reissue configuration: https://www.fender.com/articles/parts-and-accessories/going-low-the-history-of-the-bassman . See fender-source.md for retrieval status.

The modern driver source is https://www.jensentone.com/vintage-alnico/p10q and https://www.jensentone.com/specification-sheet/35 . Jensen publishes121 exact sound-pressure points per impedance variant in its embedded chart JSON. The retained CSV selects ONLY Sound Pressure - 8 ohms, not the impedance trace or16-ohm driver. The manufacturer's measurement conditions are IEC baffle,1W/1m, anechoic; impedance is a separate free-air measurement: https://www.jensentone.com/what-is-frequency-response-chart . The chart values (CSV) and an own plot of them are kept; the saved Jensen web pages are not (see `../third-party-sources.md`).

## API and signal meaning

`dsp::convolver::Tweed4x10Cabinet::capacity` is8192. `generate(rate,float*)` returns IR length; invoke during preparation only because FFT buffers allocate. `responseDb(f)` gives the corresponding magnitude target, normalized to0dB at1kHz. Generated IR has unity1kHz gain. Root handles the plugin's line-level output calibration.

The response maps loudspeaker terminal drive to acoustic shape. The four physical parallel-driver load models affect transformer loading/back-EMF separately. Do not feed already acoustic-filtered cone velocity through this full voltage-to-pressure response a second time. Current Rig input is terminal voltage.

No additional narrow3.4/3.5kHz resonator, guessed125Hz oscillator, cabinet cancellation filter, stereo delay or microphone EQ is added. The manufacturer does show a broad2.2–4.3kHz rise; that remains source data. The response is not deliberately notched to mask the reported artifact.

Minimum phase is reconstructed from the published magnitude via real cepstrum. Phase, historical cabinet geometry, open-back cancellation, four-driver directional interference, room and microphone position are not measured. Four identical coherent drivers have a scalar on-axis level change;1kHz normalization intentionally removes absolute-SPL claims. The IEC-baffle magnitude is the acoustic approximation, not proof of exact original-box radiation.

Outside the published20Hz–20kHz range, magnitude continues at12dB/octave below20Hz and24dB/octave above20kHz. The IR is approximately42.67ms with a5.33ms tail taper, generated directly at the host rate. No resampling of a fixed-rate waveform is used.

## Physical load parameters

thiele-small.json contains the modern8-ohm P10Q parameters. Re5.57ohm,Le0.52mH at1kHz,Bl6.07N/A,Mms0.0197kg,Cms159e-6m/N,Fs89.9Hz,Qms9.96. Derived Rms1.117239927N*s/m and Kms6289.308176N/m reproduce89.9267Hz. Four separate8-ohm drivers in parallel nominally give2ohm.

Published Xmax +/-1mm is a limit, not a nonlinear coefficient. Bl(x),Kms(x),inductance versus excursion and thermal curves are not supplied. Neutral linear TS behavior is therefore the supported baseline; arbitrary nonlinear coefficients must not be described as historical measurements.

## Validation and reproduction

Actual C++ IRs at44.1/48/96kHz were compared independently with the original CSV using direct complex DTFT at1200 exact logarithmic frequencies. Before checking, limits were0.5dB over80–8000Hz,1dB over40–18000Hz and0.5dB cross-rate spread. All passed:

- Maximum target error:0.224dB over80–8000Hz;0.312dB over40–18000Hz.
- Error in3–4kHz band:at most0.017dB.
- Cross-rate spread over80–8000Hz:0.020dB.
- IR lengths1882/2048/4096 samples; repeated generation bit-identical and finite.
-1kHz gain is within0.000001dB of unity; final20% tail energy approximately-58.8dB relative to total.

See response-validation.json and validated-response.png. These prove reproduction of this proxy target, not historical cabinet equivalence or subjective acceptance.

Run build_header.py to regenerate the header from the CSV. verify_cabinet.cpp generates actual production IRs; check_response.py compares them with the independent CSV. Test scripts retain task-local evidence paths under work/bassman-20261101/cabinet. Root owns Rig/EmbeddedCabinetIRs integration, removal of the former extra cone mode, listening evidence and deployment.
