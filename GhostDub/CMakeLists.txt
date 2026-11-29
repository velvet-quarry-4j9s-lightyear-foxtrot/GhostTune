# GhostDub voice-to-MIDI (VST3 / AU / Standalone). Added from the repo's root CMakeLists.
set(GDB_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GDB_FORMATS AU)
endif()

juce_add_plugin(GhostDub
    COMPANY_NAME "ptwn.ghst."
    BUNDLE_ID "com.ptwnghst.ghostdub"
    PLUGIN_MANUFACTURER_CODE Ptwn
    PLUGIN_CODE Gdub
    FORMATS ${GDB_FORMATS}
    PRODUCT_NAME "GhostDub"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "GhostDub listens to your voice and turns it into MIDI."
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Analyzer
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(GhostDub PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(GhostDub PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(GhostDub
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless tests (pitch accuracy, notes, chords, beatbox, take export): cmake -DGDB_TESTS=ON
option(GDB_TESTS "Build the GhostDub test harness" OFF)
if(GDB_TESTS)
    juce_add_console_app(GhostDubTest PRODUCT_NAME "GhostDubTest")
    target_sources(GhostDubTest PRIVATE tests/harness.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(GhostDubTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(GhostDubTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
