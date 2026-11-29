# GhostSynth wavetable synth (VST3 / AU / Standalone). Added from the repo's root CMakeLists (JUCE is already available there).
set(GS_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GS_FORMATS AU)
endif()

juce_add_plugin(GhostSynth
    COMPANY_NAME "ptwn.ghst."
    BUNDLE_ID "com.ptwnghst.ghostsynth"
    PLUGIN_MANUFACTURER_CODE Ptwn
    PLUGIN_CODE Gsyn
    FORMATS ${GS_FORMATS}
    PRODUCT_NAME "GhostSynth"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(GhostSynth PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(GhostSynth PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(GhostSynth
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless tests (wavetables, voices, presets, FX): cmake -DGS_TESTS=ON
option(GS_TESTS "Build the GhostSynth test harness" OFF)
if(GS_TESTS)
    juce_add_console_app(GhostSynthTest PRODUCT_NAME "GhostSynthTest")
    target_sources(GhostSynthTest PRIVATE tests/harness.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(GhostSynthTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(GhostSynthTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
