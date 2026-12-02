cmake_minimum_required(VERSION 3.22)

# Replit's Nix environment exposes shared system include paths through CFLAGS.
# CMake does not apply CFLAGS to C++, so pass those paths to JUCE's C++ sources too.
if(DEFINED ENV{REPLIT_NIX_CHANNEL} AND DEFINED ENV{CFLAGS})
    set(CMAKE_CXX_FLAGS_INIT "$ENV{CFLAGS}")
endif()

project(VoxSuite VERSION 0.1.0 LANGUAGES C CXX)

include(FetchContent)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.6
    GIT_SHALLOW TRUE
    GIT_SUBMODULES_RECURSE TRUE
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(VoxSuite
    COMPANY_NAME "VoxSuite Audio"
    PLUGIN_MANUFACTURER_CODE Vxsu
    PLUGIN_CODE Vxs1
    BUNDLE_ID "audio.voxsuite.vst3"
    FORMATS VST3
    PRODUCT_NAME "VoxSuite"
    DESCRIPTION "All-in-one vocal processing and tuning"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    NEEDS_CURL TRUE
)

target_sources(VoxSuite PRIVATE
    source/PluginProcessor.cpp
    source/PluginEditor.cpp
    source/GeminiTalkClient.cpp
    source/VocalDsp.cpp
)

target_compile_features(VoxSuite PRIVATE cxx_std_17)
target_compile_definitions(VoxSuite
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=1
        JUCE_VST3_CAN_REPLACE_VST2=0
)
target_link_libraries(VoxSuite
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
