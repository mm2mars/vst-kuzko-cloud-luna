cmake_minimum_required(VERSION 3.22)

# Runtime statique : pas besoin d'installer les redistribuables Visual C++
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(KuzkoPane VERSION 1.0.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE est téléchargé automatiquement (GitHub) lors de la configuration
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(KuzkoPane
    COMPANY_NAME "Kuzko"
    PLUGIN_MANUFACTURER_CODE Kuzk
    PLUGIN_CODE Kzpn
    FORMATS VST3
    PRODUCT_NAME "Kuzko Pane"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(KuzkoPane PRIVATE
    Source/DSP/DelayLine.h
    Source/DSP/Biquad.h
    Source/DSP/Smoother.h
    Source/DSP/DoublerEngine.h
    Source/Plugin/PluginProcessor.h
    Source/Plugin/PluginProcessor.cpp
    Source/Plugin/PluginEditor.h
    Source/Plugin/PluginEditor.cpp)

target_include_directories(KuzkoPane PRIVATE Source)

target_compile_definitions(KuzkoPane PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(KuzkoPane
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags)

# Test optionnel du moteur DSP seul (sans JUCE) : cmake -B build -DKUZKO_BUILD_TESTS=ON
option(KUZKO_BUILD_TESTS "Compiler le test du moteur DSP" OFF)
if(KUZKO_BUILD_TESTS)
    add_executable(KuzkoPaneEngineTest tests/engine_test.cpp)
    target_include_directories(KuzkoPaneEngineTest PRIVATE Source/DSP)
endif()
