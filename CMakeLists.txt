cmake_minimum_required(VERSION 3.22)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version")
endif()

project(GhostTune VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Windows: link the C++ runtime statically so users do not need the VC++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Use a local JUCE checkout if given (-DJUCE_DIR=...), otherwise download it.
if(DEFINED JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 9.0.6
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

set(GT_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GT_FORMATS AU)
endif()

juce_add_plugin(GhostTune
    COMPANY_NAME "ptwn.ghst."
    BUNDLE_ID "com.ptwnghst.ghosttune"
    PLUGIN_MANUFACTURER_CODE Ptwn
    PLUGIN_CODE Gtun
    FORMATS ${GT_FORMATS}
    PRODUCT_NAME "GhostTune"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Pitch Shift
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(GhostTune PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(GhostTune PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(GhostTune
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# GhostMix channel strip
add_subdirectory(GhostMix)

# GhostChords chord generator
add_subdirectory(GhostChords)

# GhostDrums drum pattern generator
add_subdirectory(GhostDrums)

# GhostSynth wavetable synth
add_subdirectory(GhostSynth)

# GhostChop sample chopper
add_subdirectory(GhostChop)

# GhostDub voice-to-MIDI
add_subdirectory(GhostDub)

# GhostSplit stem / drum splitter
add_subdirectory(GhostSplit)

# GhostTheory: music theory course + Ghost plugin lessons (embeds GhostSynth for the sound design lab)
add_subdirectory(GhostTheory)
