cmake_minimum_required(VERSION 3.22)
project(WDFGuitarRig VERSION 0.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Enable SIMD / AVX2 optimization
if(MSVC)
    add_compile_options(/W4 /arch:AVX2 /fp:fast)
else()
    add_compile_options(-Wall -Wextra -mavx2 -mfma -ffast-math)
endif()

# Include directories
include_directories(
    src
    src/dsp
)

# Test Executable (Standalone C++20, No GUI)
add_executable(wdf_tests
    tests/test_wdf_linear.cpp
)
target_include_directories(wdf_tests PRIVATE
    src
    src/dsp
)
target_compile_features(wdf_tests PRIVATE cxx_std_20)

add_executable(wdf_nonlinear_tests
    tests/test_wdf_nonlinear.cpp
)
target_include_directories(wdf_nonlinear_tests PRIVATE
    src
    src/dsp
)
target_compile_features(wdf_nonlinear_tests PRIVATE cxx_std_20)

add_executable(wdf_adaptors_tests
    tests/test_wdf_adaptors.cpp
)
target_include_directories(wdf_adaptors_tests PRIVATE
    src
    src/dsp
)
target_compile_features(wdf_adaptors_tests PRIVATE cxx_std_20)

add_executable(speaker_tests
    tests/test_speaker.cpp
)
target_include_directories(speaker_tests PRIVATE
    src
    src/dsp
)
target_compile_features(speaker_tests PRIVATE cxx_std_20)

add_executable(convolver_tests
    tests/test_convolver.cpp
)
target_include_directories(convolver_tests PRIVATE
    src
    src/dsp
)
target_compile_features(convolver_tests PRIVATE cxx_std_20)

add_executable(pedals_tests
    tests/test_pedals.cpp
)
target_include_directories(pedals_tests PRIVATE
    src
    src/dsp
)
target_compile_features(pedals_tests PRIVATE cxx_std_20)

add_executable(preamps_tests
    tests/test_preamps.cpp
)
target_include_directories(preamps_tests PRIVATE
    src
    src/dsp
)
target_compile_features(preamps_tests PRIVATE cxx_std_20)

option(BUILD_PLUGIN "Build JUCE plugin target" ON)

if(BUILD_PLUGIN)
    # Fetch JUCE via FetchContent if not already present
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
    )
    FetchContent_MakeAvailable(JUCE)

    # Plugin Target
    juce_add_plugin(WDFGuitarRig
        COMPANY_NAME  MW-Guitars
        PLUGIN_MANUFACTURER_CODE MWGt
        PLUGIN_CODE Wdfg
        FORMATS VST3 CLAP Standalone
        PRODUCT_NAME WDF Guitar Rig
        IS_SYNTH FALSE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    )

    target_sources(WDFGuitarRig PRIVATE
        src/plugin/PluginProcessor.cpp
        src/plugin/PluginProcessor.h
        src/plugin/PluginEditor.cpp
        src/plugin/PluginEditor.h
    )

    target_link_libraries(WDFGuitarRig PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
    )
endif()
