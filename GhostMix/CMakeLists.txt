# GhostMix channel strip (VST3 / AU / Standalone). Added from the repo's root CMakeLists (JUCE is already available there).
set(GM_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GM_FORMATS AU)
endif()

juce_add_plugin(GhostMix
    COMPANY_NAME "ptwn.ghst."
    BUNDLE_ID "com.ptwnghst.ghostmix"
    PLUGIN_MANUFACTURER_CODE Ptwn
    PLUGIN_CODE Gmix
    FORMATS ${GM_FORMATS}
    PRODUCT_NAME "GhostMix"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(GhostMix PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/AssistSession.cpp Source/AssistTab.cpp)
target_compile_definitions(GhostMix PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_WINDOWS_MEDIA_FORMAT=1)
target_link_libraries(GhostMix
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless tests (Auto Level, limiter targeting, sidechain duck): cmake -DGM_TESTS=ON
option(GM_TESTS "Build the GhostMix test harness" OFF)
if(GM_TESTS)
    juce_add_console_app(GhostMixTest PRODUCT_NAME "GhostMixTest")
    target_sources(GhostMixTest PRIVATE tests/harness.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/AssistSession.cpp Source/AssistTab.cpp)
    target_compile_definitions(GhostMixTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(GhostMixTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
