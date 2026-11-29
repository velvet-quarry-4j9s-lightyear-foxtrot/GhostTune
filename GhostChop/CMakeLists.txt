# GhostChop sample chopper (VST3 / AU / Standalone). Added from the repo's root CMakeLists (JUCE is already available there).
set(GCH_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GCH_FORMATS AU)
endif()

juce_add_plugin(GhostChop
    COMPANY_NAME "ptwn.ghst."
    BUNDLE_ID "com.ptwnghst.ghostchop"
    PLUGIN_MANUFACTURER_CODE Ptwn
    PLUGIN_CODE Gchp
    FORMATS ${GCH_FORMATS}
    PRODUCT_NAME "GhostChop"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Sampler
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(GhostChop PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(GhostChop PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
target_link_libraries(GhostChop
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless tests (analysis, stretch, slicing, playback, export): cmake -DGCH_TESTS=ON
option(GCH_TESTS "Build the GhostChop test harness" OFF)
if(GCH_TESTS)
    juce_add_console_app(GhostChopTest PRODUCT_NAME "GhostChopTest")
    target_sources(GhostChopTest PRIVATE tests/harness.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(GhostChopTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1)
    target_link_libraries(GhostChopTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
