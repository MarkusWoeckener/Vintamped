cmake_minimum_required(VERSION 3.22)
project(Vintamped VERSION 1.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# SIMD / AVX2 with IEEE semantics: no reassociation and no FP contraction, so every build
# gives the same samples. MSVC and clang-cl share the MSVC command line (MSVC is TRUE for
# both). /fp:precise (clang-cl: plus -ffp-contract=off) allows vector code, which /fp:strict
# forbids because of the floating-point exception flags; the output is bit-identical. Windows builds use clang-cl since #66 (about
# 15 % faster DSP than MSVC on the reference PC); MSVC still builds.
if(MSVC)
    set(WDF_FP_FLAGS /fp:precise)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        list(APPEND WDF_FP_FLAGS /clang:-ffp-contract=off)
    endif()
    add_compile_options(/W4 /arch:AVX2 ${WDF_FP_FLAGS})
    set(WDF_DSP_OPT_FLAGS /O2 /arch:AVX2 ${WDF_FP_FLAGS})
else()
    add_compile_options(-Wall -Wextra -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
    set(WDF_DSP_OPT_FLAGS -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# Profile-guided optimisation (#66), clang and clang-cl only. Two builds:
#   WDF_PGO=GENERATE   instrumented build; run bench_cpu_models as training,
#                      then llvm-profdata merge -o wdf.profdata *.profraw
#   WDF_PGO=USE        optimised build with WDF_PGO_PROFILE=<path>/wdf.profdata
# Script and steps: tools/pgo/ and docs/agents/ci.md. PGO only changes code
# layout, inlining and branch weights; FP semantics stay strict.
set(WDF_PGO "OFF" CACHE STRING "Profile-guided optimisation: OFF, GENERATE or USE")
set_property(CACHE WDF_PGO PROPERTY STRINGS OFF GENERATE USE)
set(WDF_PGO_PROFILE "" CACHE FILEPATH "Merged .profdata for WDF_PGO=USE")
if(NOT WDF_PGO STREQUAL "OFF")
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "WDF_PGO needs clang or clang-cl (found ${CMAKE_CXX_COMPILER_ID})")
    endif()
    if(WDF_PGO STREQUAL "GENERATE")
        add_compile_options(-fprofile-instr-generate)
        if(MSVC)
            # link.exe needs the directory of clang_rt.profile-x86_64.lib.
            execute_process(COMMAND "${CMAKE_CXX_COMPILER}" /clang:-print-resource-dir
                OUTPUT_VARIABLE WDF_CLANG_RESOURCE_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)
            add_link_options("/LIBPATH:${WDF_CLANG_RESOURCE_DIR}/lib/windows")
        else()
            add_link_options(-fprofile-instr-generate)
        endif()
    elseif(WDF_PGO STREQUAL "USE")
        if(NOT EXISTS "${WDF_PGO_PROFILE}")
            message(FATAL_ERROR "WDF_PGO=USE needs WDF_PGO_PROFILE=<existing .profdata>")
        endif()
        add_compile_options("-fprofile-instr-use=${WDF_PGO_PROFILE}"
            -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date)
        # clang 19.1.5 crashes in the SLP vectorizer on AB763CoupledSystem::processSample with
        # a profile. Leaving out its horizontal reductions avoids that; without fast-math it
        # must not reorder floating-point sums anyway.
        add_compile_options("SHELL:-mllvm -slp-vectorize-hor=false")
    else()
        message(FATAL_ERROR "WDF_PGO must be OFF, GENERATE or USE")
    endif()
    message(STATUS "WDF_PGO=${WDF_PGO}")
endif()

# Global Include directories
include_directories(
    src
    src/dsp
)

# ==============================================================================
# Standalone C++20 Unit Tests & Benchmarks (No GUI / Zero-Dependency)
# ==============================================================================

# 1. WDF Linear Components Test
add_executable(wdf_tests
    tests/test_wdf_linear.cpp
)
target_include_directories(wdf_tests PRIVATE
    src
    src/dsp
)
target_compile_features(wdf_tests PRIVATE cxx_std_20)

# 2. WDF Adaptors Test
add_executable(wdf_adaptors_tests
    tests/test_wdf_adaptors.cpp
)
target_include_directories(wdf_adaptors_tests PRIVATE
    src
    src/dsp
)
target_compile_features(wdf_adaptors_tests PRIVATE cxx_std_20)

# 3. WDF Non-Linear Components Test
add_executable(wdf_nonlinear_tests
    tests/test_wdf_nonlinear.cpp
)
target_include_directories(wdf_nonlinear_tests PRIVATE
    src
    src/dsp
)
target_compile_features(wdf_nonlinear_tests PRIVATE cxx_std_20)

# 4. Klippel Loudspeaker & Cone Breakup Test
add_executable(speaker_tests
    tests/test_speaker.cpp
)
target_include_directories(speaker_tests PRIVATE
    src
    src/dsp
)
target_compile_features(speaker_tests PRIVATE cxx_std_20)

# 5. Partitioned FFT Convolver Test
add_executable(convolver_tests
    tests/test_convolver.cpp
)
target_include_directories(convolver_tests PRIVATE
    src
    src/dsp
)
target_compile_features(convolver_tests PRIVATE cxx_std_20)

# 6. Guitar Pedals & Overdrives Test
add_executable(pedals_tests
    tests/test_pedals.cpp
)
target_include_directories(pedals_tests PRIVATE
    src
    src/dsp
)
target_compile_features(pedals_tests PRIVATE cxx_std_20)

# 7. Tube Preamplifiers & Tone Stacks Test
add_executable(preamps_tests
    tests/test_preamps.cpp
)
target_include_directories(preamps_tests PRIVATE
    src
    src/dsp
)
target_compile_features(preamps_tests PRIVATE cxx_std_20)

# 8. Tube Poweramplifiers & Sag Test
add_executable(poweramps_tests
    tests/test_poweramps.cpp
)
target_include_directories(poweramps_tests PRIVATE
    src
    src/dsp
)
target_compile_features(poweramps_tests PRIVATE cxx_std_20)

# 9. Full Rigs & Modular Signal Chains Test
add_executable(rigs_tests
    tests/test_rigs.cpp
)
target_include_directories(rigs_tests PRIVATE
    src
    src/dsp
)
target_compile_features(rigs_tests PRIVATE cxx_std_20)

# 10. Performance Benchmarks & Validation Suite
add_executable(benchmarks_tests
    tests/test_benchmarks.cpp
)
target_include_directories(benchmarks_tests PRIVATE
    src
    src/dsp
)
target_compile_features(benchmarks_tests PRIVATE cxx_std_20)

# 11. 4x Oversampling Test Suite
add_executable(oversampling_tests
    tests/test_oversampling.cpp
)
target_include_directories(oversampling_tests PRIVATE
    src
    src/dsp
)
target_compile_features(oversampling_tests PRIVATE cxx_std_20)

# 12. Sub-Sampled Parameter Smoothing Test Suite
add_executable(smoothing_tests
    tests/test_parameter_smoothing.cpp
)
target_include_directories(smoothing_tests PRIVATE
    src
    src/dsp
)
target_compile_features(smoothing_tests PRIVATE cxx_std_20)

# 13. Stereo Convolution, Cab Bypass & WAV Loader Test Suite
add_executable(embedded_irs_tests
    tests/test_embedded_irs.cpp
)
target_include_directories(embedded_irs_tests PRIVATE
    src
    src/dsp
)
target_compile_features(embedded_irs_tests PRIVATE cxx_std_20)

# 15. Software Audit: Amp <-> Speaker Coupling & Damping Factor (Issue 29)
add_executable(audit_speaker_coupling
    tests/audit_amp_speaker_coupling.cpp
)
target_include_directories(audit_speaker_coupling PRIVATE
    src
    src/dsp
)
target_compile_features(audit_speaker_coupling PRIVATE cxx_std_20)

# 16. Spectral Purity & Parasitic Spike Regression Test (Issue 31)
add_executable(spectral_purity_tests
    tests/diagnose_noise.cpp
)
target_include_directories(spectral_purity_tests PRIVATE
    src
    src/dsp
)
target_compile_features(spectral_purity_tests PRIVATE cxx_std_20)

# Bassman 5F6-A & JTM45 Mixer Network Verification
add_executable(mixer_coupling_tests
    tests/test_mixer_coupling.cpp
)
target_include_directories(mixer_coupling_tests PRIVATE
    src
    src/dsp
)
target_compile_features(mixer_coupling_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(mixer_coupling_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# Marshall JTM45 / 1962 Long-Tailed Pair Phase Inverter Verification
add_executable(brit_kt66_pi_tests
    tests/test_brit_kt66_pi.cpp
)
target_include_directories(brit_kt66_pi_tests PRIVATE
    src
    src/dsp
)
target_compile_features(brit_kt66_pi_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(brit_kt66_pi_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# Marshall JCM800 Model 2203 Long-Tailed Pair Phase Inverter & EL34 Grid Coupling Verification
add_executable(brit_lead_pi_tests
    tests/test_brit_lead_pi.cpp
)
target_include_directories(brit_lead_pi_tests PRIVATE
    src
    src/dsp
)
target_compile_features(brit_lead_pi_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(brit_lead_pi_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# Brit Lead '81 preamp input jacks High / Low (issue #94)
add_executable(brit_lead_preamp_tests
    tests/test_brit_lead_preamp.cpp
)
target_include_directories(brit_lead_preamp_tests PRIVATE
    src
    src/dsp
)
target_compile_features(brit_lead_preamp_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(brit_lead_preamp_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

add_executable(class_a30_output_tests
    tests/test_class_a30_output.cpp
)
target_include_directories(class_a30_output_tests PRIVATE
    src
    src/dsp
)
target_compile_features(class_a30_output_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(class_a30_output_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# Fender AB763 Deluxe Reverb complete path: supply, 12AT7 PI, output loop, routing
add_executable(ab763_tests
    tests/test_ab763_complete.cpp
)
target_include_directories(ab763_tests PRIVATE
    src
    src/dsp
)
target_compile_features(ab763_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(ab763_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# Fender AB763 Deluxe Reverb: Normal channel, V5 tremolo, 4AB3C1B spring reverb (#30-#32)
add_executable(ab763_channels_tests
    tests/test_ab763_channels.cpp
)
target_include_directories(ab763_channels_tests PRIVATE
    src
    src/dsp
)
target_compile_features(ab763_channels_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(ab763_channels_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# Marshall JCM800 Model 2204 (50 W, 2x EL34) Output Stage Verification (#24)
add_executable(brit_lead_2204_tests
    tests/test_brit_lead_2204.cpp
)
target_include_directories(brit_lead_2204_tests PRIVATE
    src
    src/dsp
)
target_compile_features(brit_lead_2204_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(brit_lead_2204_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# JCM800 output transformer core saturation, flux-dependent (#29)
add_executable(brit_lead_ot_core_tests
    tests/test_brit_lead_ot_core.cpp
)
target_include_directories(brit_lead_ot_core_tests PRIVATE
    src
    src/dsp
)
target_compile_features(brit_lead_ot_core_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(brit_lead_ot_core_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# Tweed '58 1x8 after the 5F1 schematic (#108)
add_executable(tweed_1x8_tests
    tests/test_tweed_1x8.cpp
)
target_include_directories(tweed_1x8_tests PRIVATE
    src
    src/dsp
)
target_compile_features(tweed_1x8_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(tweed_1x8_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# JCM800 2203 HT supply from the drawing (#43)
add_executable(brit_lead_supply_tests
    tests/test_brit_lead_supply.cpp
)
target_include_directories(brit_lead_supply_tests PRIVATE
    src
    src/dsp
)
target_compile_features(brit_lead_supply_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(brit_lead_supply_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

add_executable(class_a15_tests
    tests/test_class_a15.cpp
)
target_include_directories(class_a15_tests PRIVATE
    src
    src/dsp
)
target_compile_features(class_a15_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(class_a15_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

add_executable(brit_el34_tests
    tests/test_brit_el34.cpp
)
target_include_directories(brit_el34_tests PRIVATE
    src
    src/dsp
)
target_compile_features(brit_el34_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(brit_el34_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

add_executable(brit_kt66_head_tests
    tests/test_brit_kt66_head.cpp
)
target_include_directories(brit_kt66_head_tests PRIVATE
    src
    src/dsp
)
target_compile_features(brit_kt66_head_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(brit_kt66_head_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

add_executable(tweed_5e3_tests
    tests/test_tweed_5e3.cpp
)
target_include_directories(tweed_5e3_tests PRIVATE
    src
    src/dsp
)
target_compile_features(tweed_5e3_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(tweed_5e3_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

add_executable(blackface_1x10_tests
    tests/test_blackface_1x10.cpp
)
target_include_directories(blackface_1x10_tests PRIVATE
    src
    src/dsp
)
target_compile_features(blackface_1x10_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(blackface_1x10_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

add_executable(blackface_2x12_tests
    tests/test_blackface_2x12.cpp
)
target_include_directories(blackface_2x12_tests PRIVATE
    src
    src/dsp
)
target_compile_features(blackface_2x12_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(blackface_2x12_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

add_executable(solid_state_25_tests
    tests/test_solid_state_25.cpp
)
target_include_directories(solid_state_25_tests PRIVATE
    src
    src/dsp
)
target_compile_features(solid_state_25_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(solid_state_25_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# ==============================================================================
# Audio Demo Renderer Tool
# ==============================================================================
add_executable(render_demo
    tools/render_demo.cpp
)
target_include_directories(render_demo PRIVATE
    src
    src/dsp
)
target_compile_features(render_demo PRIVATE cxx_std_20)

# ==============================================================================
# EL34 Reference & Model Deviation Audit Tool
# ==============================================================================
add_executable(el34_reference_audit
    tools/el34_reference_audit.cpp
)
target_include_directories(el34_reference_audit PRIVATE
    src
    src/dsp
)
target_compile_features(el34_reference_audit PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(el34_reference_audit PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()

# ==============================================================================
# JUCE Audio Plugin Target (VST3 / CLAP / Standalone)
# ==============================================================================
option(BUILD_PLUGIN "Build JUCE plugin target" ON)

if(BUILD_PLUGIN)
    # Fetch JUCE via FetchContent if not already present
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 7.0.12
    )
    FetchContent_MakeAvailable(JUCE)

    # Release identity is embedded in every loaded editor, including test hosts.
    configure_file(src/plugin/ReleaseInfo.h.in generated/ReleaseInfo.h @ONLY)
    include_directories("${CMAKE_CURRENT_BINARY_DIR}/generated")

    # Build identity (git branch, commit, local changes, build time) shown in the
    # editor. Refreshed on every build, rewritten only when the source state changes.
    set(WDF_BUILD_INFO_CPP "${CMAKE_CURRENT_BINARY_DIR}/generated/BuildInfo.cpp")
    add_custom_target(wdf_build_info_stamp
        COMMAND "${CMAKE_COMMAND}"
            -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
            -DOUTPUT=${WDF_BUILD_INFO_CPP}
            -DSTATE=${CMAKE_CURRENT_BINARY_DIR}/generated/BuildInfo.state
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/WriteBuildInfo.cmake"
        BYPRODUCTS "${WDF_BUILD_INFO_CPP}"
        COMMENT "WDF build identity"
        VERBATIM
    )
    add_library(wdf_build_info STATIC "${WDF_BUILD_INFO_CPP}" src/plugin/BuildInfo.h)
    target_include_directories(wdf_build_info PUBLIC src/plugin)
    add_dependencies(wdf_build_info wdf_build_info_stamp)

    # Plugin targets (issue #139): the all-in-one plugin plus a pedal-only and an
    # amp-only plugin, built from the same sources. VINTAMPED_EDITION picks the part
    # (src/plugin/Edition.h). Codes must never change: hosts identify plugins by them.
    function(vintamped_add_plugin _target _name _code _edition)
        juce_add_plugin(${_target}
            VERSION ${PROJECT_VERSION}
            COMPANY_NAME  MW-Guitars
            PLUGIN_MANUFACTURER_CODE MWGt
            PLUGIN_CODE ${_code}
            FORMATS VST3 Standalone
            PRODUCT_NAME "${_name}"
            PLUGIN_NAME "${_name}"
            IS_SYNTH FALSE
            NEEDS_MIDI_INPUT TRUE
            NEEDS_MIDI_OUTPUT FALSE
            IS_MIDI_EFFECT FALSE
            EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        )

        # JUCE 7's RC generator omits Info.txt from its dependencies. Without this,
        # incremental version bumps leave stale Windows File/ProductVersion data.
        if(WIN32)
            add_custom_command(
                OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/${_target}_artefacts/JuceLibraryCode/${_target}_resources.rc"
                APPEND
                DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/${_target}_artefacts/JuceLibraryCode/Info.txt"
            )
        endif()

        # JUCE disables ASIO by default. Supply the SDK common/ directory explicitly;
        # keep its headers external instead of depending on another project's tree.
        if(WIN32)
            set(WDF_ASIO_SDK_DIR "" CACHE PATH "ASIO SDK directory containing iasiodrv.h")
            if(WDF_ASIO_SDK_DIR)
                foreach(header iasiodrv.h asiosys.h asio.h)
                    if(NOT EXISTS "${WDF_ASIO_SDK_DIR}/${header}")
                        message(FATAL_ERROR "WDF_ASIO_SDK_DIR is missing ${header}")
                    endif()
                endforeach()
                target_compile_definitions(${_target} PRIVATE JUCE_ASIO=1)
                target_include_directories(${_target} PRIVATE "${WDF_ASIO_SDK_DIR}")
                message(STATUS "${_target} standalone: ASIO enabled")
            else()
                message(WARNING "${_target} standalone: ASIO disabled; set WDF_ASIO_SDK_DIR for native ASIO drivers")
            endif()
        endif()

        target_sources(${_target} PRIVATE
            src/plugin/PluginProcessor.cpp
            src/plugin/PluginProcessor.h
            src/plugin/PluginEditor.cpp
            src/plugin/PluginEditor.h
        )

        target_link_libraries(${_target} PRIVATE
            wdf_build_info
            juce::juce_audio_utils
            juce::juce_dsp
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
        )

        target_compile_options(${_target} PUBLIC
            ${WDF_DSP_OPT_FLAGS}
        )

        target_compile_definitions(${_target} PRIVATE
            JUCE_VST3_CAN_REPLACE_VST2=0
            # Issue #78: the plugin uses JUCE under its GPLv3 option, which allows
            # removing the splash screen. A JUCE Personal licence would require it.
            JUCE_DISPLAY_SPLASH_SCREEN=0
            VINTAMPED_EDITION=${_edition}
        )
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
            # JACK (and PipeWire's JACK interface) next to ALSA in the Linux standalone.
            # JUCE loads libjack at run time, so the binary does not depend on it.
            target_compile_definitions(${_target} PRIVATE JUCE_JACK=1)
        endif()
    endfunction()

    vintamped_add_plugin(Vintamped "Vintamped" Wdfg 0)
    vintamped_add_plugin(VintampedPedals "Vintamped Pedals" Vtpd 1)
    vintamped_add_plugin(VintampedAmp "Vintamped Amp" Vtam 2)
    # Building Vintamped_All builds (and deploys) all three plugins.
    add_dependencies(Vintamped_All VintampedPedals_All VintampedAmp_All)

    # 14. UI & Smart Presets Test Suite
    add_executable(ui_presets_tests
        tests/test_ui_and_presets.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(ui_presets_tests PRIVATE
        src
        src/dsp
    )
    target_link_libraries(ui_presets_tests PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(ui_presets_tests PRIVATE cxx_std_20)

    # Pedal and amp as separate plugins (issue #139): null tests, calibration, state.
    add_executable(split_plugins_tests
        tests/test_split_plugins.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(split_plugins_tests PRIVATE src src/dsp)
    target_compile_options(split_plugins_tests PRIVATE ${WDF_DSP_OPT_FLAGS})
    target_link_libraries(split_plugins_tests PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(split_plugins_tests PRIVATE cxx_std_20)
    add_executable(split_plugins_matrix_tests
        tests/test_split_plugins.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(split_plugins_matrix_tests PRIVATE src src/dsp)
    target_compile_options(split_plugins_matrix_tests PRIVATE ${WDF_DSP_OPT_FLAGS})
    target_compile_definitions(split_plugins_matrix_tests PRIVATE SPLIT_PLUGINS_MATRIX=1)
    target_link_libraries(split_plugins_matrix_tests PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(split_plugins_matrix_tests PRIVATE cxx_std_20)

    # Pedal chain (issue #162): parameters, old projects, per-slot memory, order, editor strip.
    add_executable(pedal_chain_plugin_tests
        tests/test_pedal_chain_plugin.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(pedal_chain_plugin_tests PRIVATE src src/dsp)
    target_compile_options(pedal_chain_plugin_tests PRIVATE ${WDF_DSP_OPT_FLAGS})
    target_link_libraries(pedal_chain_plugin_tests PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(pedal_chain_plugin_tests PRIVATE cxx_std_20)

    # Editor screenshots of every amp and pedal for UI reviews (not a test).
    add_executable(render_ui_screenshots
        tools/render_ui_screenshots.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(render_ui_screenshots PRIVATE src src/dsp)
    target_link_libraries(render_ui_screenshots PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(render_ui_screenshots PRIVATE cxx_std_20)

    # 15. Multi-Sample-Rate & Buffer-Size Stress Test Suite
    add_executable(buffer_stress_tests
        tests/test_buffer_and_samplerate_stress.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(buffer_stress_tests PRIVATE
        src
        src/dsp
    )
    target_link_libraries(buffer_stress_tests PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(buffer_stress_tests PRIVATE cxx_std_20)

    # 16. CPU Load & Real-Time Throughput Benchmark Suite (Phase 4 Ticket 02)
    add_executable(cpu_throughput_tests
        tests/test_cpu_throughput.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(cpu_throughput_tests PRIVATE
        src
        src/dsp
    )
    target_compile_options(cpu_throughput_tests PRIVATE
        ${WDF_DSP_OPT_FLAGS}
    )
    target_link_libraries(cpu_throughput_tests PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(cpu_throughput_tests PRIVATE cxx_std_20)

    # 17. Denormal Immunity & Audio Thread RT Safety Test Suite (Phase 4 Ticket 03)
    add_executable(denormal_rt_tests
        tests/test_denormal_and_rt_safety.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(denormal_rt_tests PRIVATE
        src
        src/dsp
    )
    target_compile_options(denormal_rt_tests PRIVATE
        ${WDF_DSP_OPT_FLAGS}
    )
    target_link_libraries(denormal_rt_tests PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(denormal_rt_tests PRIVATE cxx_std_20)

    # 18. Acceptance Contract Verification Suite (Issue #2 / #2305)
    add_executable(acceptance_tests
        tests/test_acceptance_contract.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(acceptance_tests PRIVATE
        src
        src/dsp
    )
    target_compile_options(acceptance_tests PRIVATE ${WDF_DSP_OPT_FLAGS})
    target_link_libraries(acceptance_tests PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(acceptance_tests PRIVATE cxx_std_20)

    # 19. Per-model CPU regression benchmark for CI (offline, no audio device)
    add_executable(bench_cpu_models
        tests/bench_cpu_models.cpp
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginEditor.cpp
    )
    target_include_directories(bench_cpu_models PRIVATE
        src
        src/dsp
    )
    target_compile_options(bench_cpu_models PRIVATE
        ${WDF_DSP_OPT_FLAGS}
    )
    target_link_libraries(bench_cpu_models PRIVATE
        wdf_build_info
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
    )
    target_compile_features(bench_cpu_models PRIVATE cxx_std_20)

    # --------------------------------------------------------------------------
    # Optional post-build deployment (Windows). Off unless destinations are set:
    #   VINTAMPED_DEPLOY_VST3_DIRS       folders that receive the three .vst3 bundles (list)
    #   VINTAMPED_DEPLOY_STANDALONE_DIR  folder that receives the three standalone .exe
    # Set them with -D..., with environment variables of the same names, or in the
    # untracked file cmake/local-deploy.cmake (see AGENTS.md).
    # --------------------------------------------------------------------------
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/local-deploy.cmake" OPTIONAL)
    if(NOT VINTAMPED_DEPLOY_VST3_DIRS AND DEFINED ENV{VINTAMPED_DEPLOY_VST3_DIRS})
        set(VINTAMPED_DEPLOY_VST3_DIRS "$ENV{VINTAMPED_DEPLOY_VST3_DIRS}")
    endif()
    if(NOT VINTAMPED_DEPLOY_STANDALONE_DIR AND DEFINED ENV{VINTAMPED_DEPLOY_STANDALONE_DIR})
        set(VINTAMPED_DEPLOY_STANDALONE_DIR "$ENV{VINTAMPED_DEPLOY_STANDALONE_DIR}")
    endif()
    set(VINTAMPED_DEPLOY_VST3_DIRS "${VINTAMPED_DEPLOY_VST3_DIRS}" CACHE STRING
        "Folders that receive Vintamped.vst3 after building Vintamped_All (empty = no deploy)")
    set(VINTAMPED_DEPLOY_STANDALONE_DIR "${VINTAMPED_DEPLOY_STANDALONE_DIR}" CACHE STRING
        "Folder that receives Vintamped.exe after building Vintamped_All (empty = no deploy)")

    # acceptance_tests compares the deployed binaries with the build (check 4).
    set(_deploy_check_vst3 "")
    foreach(_dir IN LISTS VINTAMPED_DEPLOY_VST3_DIRS)
        list(APPEND _deploy_check_vst3 "${_dir}/Vintamped.vst3/Contents/x86_64-win/Vintamped.vst3")
    endforeach()
    string(REPLACE ";" "|" _deploy_check_vst3 "${_deploy_check_vst3}")
    set(_deploy_check_exe "")
    if(VINTAMPED_DEPLOY_STANDALONE_DIR)
        set(_deploy_check_exe "${VINTAMPED_DEPLOY_STANDALONE_DIR}/Vintamped.exe")
    endif()
    target_compile_definitions(acceptance_tests PRIVATE
        VINTAMPED_DEPLOY_CHECK_VST3="${_deploy_check_vst3}"
        VINTAMPED_DEPLOY_CHECK_EXE="${_deploy_check_exe}")

    if(WIN32 AND (VINTAMPED_DEPLOY_VST3_DIRS OR VINTAMPED_DEPLOY_STANDALONE_DIR))
        # The three plugins (issue #139): target name and product file name.
        set(_deploy_plugins "Vintamped|Vintamped" "VintampedPedals|Vintamped Pedals" "VintampedAmp|Vintamped Amp")
        set(_deploy_commands "")
        set(_deploy_depends "")
        foreach(_dir IN LISTS VINTAMPED_DEPLOY_VST3_DIRS)
            # Bundles from before the rename (#77) carry the same VST3 class ID;
            # remove them so hosts do not see the plugin twice.
            list(APPEND _deploy_commands COMMAND ${CMAKE_COMMAND} -E rm -rf "${_dir}/WDF.vst3")
        endforeach()
        if(VINTAMPED_DEPLOY_STANDALONE_DIR)
            list(APPEND _deploy_commands COMMAND ${CMAKE_COMMAND} -E rm -f "${VINTAMPED_DEPLOY_STANDALONE_DIR}/WDF.exe")
        endif()
        foreach(_entry IN LISTS _deploy_plugins)
            string(REPLACE "|" ";" _pair "${_entry}")
            list(GET _pair 0 _tgt)
            list(GET _pair 1 _file)
            list(APPEND _deploy_depends ${_tgt}_VST3 ${_tgt}_Standalone)
            foreach(_dir IN LISTS VINTAMPED_DEPLOY_VST3_DIRS)
                list(APPEND _deploy_commands
                    COMMAND ${CMAKE_COMMAND} -E copy_directory
                        "${CMAKE_CURRENT_BINARY_DIR}/${_tgt}_artefacts/$<CONFIG>/VST3/${_file}.vst3" "${_dir}/${_file}.vst3")
            endforeach()
            if(VINTAMPED_DEPLOY_STANDALONE_DIR)
                list(APPEND _deploy_commands
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${CMAKE_CURRENT_BINARY_DIR}/${_tgt}_artefacts/$<CONFIG>/Standalone/${_file}.exe"
                        "${VINTAMPED_DEPLOY_STANDALONE_DIR}/${_file}.exe")
            endif()
        endforeach()

        add_custom_target(deploy_binaries
            COMMENT "Copying the Vintamped, Vintamped Pedals and Vintamped Amp plugins to the configured deploy folders..."
            ${_deploy_commands}
            DEPENDS ${_deploy_depends}
            VERBATIM
        )

        add_custom_command(TARGET Vintamped_All POST_BUILD
            COMMAND ${CMAKE_COMMAND} --build "${CMAKE_BINARY_DIR}" --config $<CONFIG> --target deploy_binaries
            COMMENT "Deploying Vintamped to the configured folders..."
            VERBATIM
        )
    endif()
endif()


add_executable(acoustic_feedback_tests tests/test_acoustic_feedback.cpp)

add_executable(treble_booster_network_tests tests/test_treble_booster_network.cpp)

add_executable(op_amp_pedals_tests tests/test_op_amp_pedals.cpp)

add_executable(round_fuzz_versions_tests tests/test_round_fuzz_versions.cpp)

add_executable(brit_fuzz_mk2_tests tests/test_brit_fuzz_mk2.cpp)
add_executable(sustain_fuzz_tests tests/test_sustain_fuzz.cpp)
add_executable(pedal_chain_tests tests/test_pedal_chain.cpp)
add_executable(orange_phase_tests tests/test_orange_phase.cpp)
add_executable(blue_chorus_tests tests/test_blue_chorus.cpp)
add_executable(analog_echo_tests tests/test_analog_echo.cpp)
add_executable(red_comp_tests tests/test_red_comp.cpp)
add_executable(photo_vibe_tests tests/test_photo_vibe.cpp)

add_executable(brit_kt66_tremolo_tests tests/test_brit_kt66_tremolo.cpp)

add_executable(sim_cabinet_tests tests/test_sim_cabinet.cpp)
target_include_directories(sim_cabinet_tests PRIVATE src src/dsp)
target_compile_features(sim_cabinet_tests PRIVATE cxx_std_20)

add_executable(output_calibration_tests tests/test_output_calibration.cpp)
target_include_directories(output_calibration_tests PRIVATE src src/dsp)
target_compile_features(output_calibration_tests PRIVATE cxx_std_20)
target_compile_definitions(output_calibration_tests PRIVATE WDF_REFERENCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/docs/reference-data")

add_executable(triode_12ay7_tests tests/test_12ay7_curves.cpp)
target_include_directories(triode_12ay7_tests PRIVATE src src/dsp)

add_executable(triode_12ax7_tests tests/test_12ax7_curves.cpp)
target_include_directories(triode_12ax7_tests PRIVATE src src/dsp)
add_executable(tweed_pi_tests tests/test_tweed_pi.cpp)
target_include_directories(tweed_pi_tests PRIVATE src src/dsp)

add_executable(tweed_v2_pi_tests tests/test_tweed_v2_pi.cpp)
target_include_directories(tweed_v2_pi_tests PRIVATE src src/dsp)

add_executable(tweed_coupling_tests tests/test_tweed_coupling.cpp)
target_include_directories(tweed_coupling_tests PRIVATE src src/dsp)

# Original Bassman input/supply and manufacturer5881 curve verification.
add_executable(tweed_input_tests tests/test_tweed_input.cpp)
target_include_directories(tweed_input_tests PRIVATE src src/dsp)
add_executable(tweed_supply_tests tests/test_tweed_supply.cpp)
target_include_directories(tweed_supply_tests PRIVATE src src/dsp)
add_executable(tetrode_5881_tests tests/test_5881_curves.cpp)
target_include_directories(tetrode_5881_tests PRIVATE src src/dsp)
add_executable(tetrode_5881_fast_tests tests/test_5881_curves.cpp)
target_include_directories(tetrode_5881_fast_tests PRIVATE src src/dsp)
target_compile_definitions(tetrode_5881_fast_tests PRIVATE USE_FAST_5881=1)
add_executable(tweed_complete_tests tests/test_tweed_complete.cpp)
target_include_directories(tweed_complete_tests PRIVATE src src/dsp)

add_executable(tweed_transformer_tests tests/test_tweed_transformer.cpp)
target_include_directories(tweed_transformer_tests PRIVATE src src/dsp)

add_executable(triode_c1_tests tests/test_triode_c1.cpp)
target_include_directories(triode_c1_tests PRIVATE src src/dsp)
target_compile_features(triode_c1_tests PRIVATE cxx_std_20)
if(NOT MSVC)
    target_compile_options(triode_c1_tests PRIVATE -O3 -fno-fast-math -mavx2 -mfma -ffp-contract=off)
endif()
