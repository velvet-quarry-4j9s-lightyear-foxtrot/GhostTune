# GhostDrums drum pattern generator (VST3 / AU / Standalone). Added from the repo's root CMakeLists (JUCE is already available there).
set(GD_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GD_FORMATS AU)
endif()

juce_add_plugin(GhostDrums
    COMPANY_NAME "ptwn.ghst."
    BUNDLE_ID "com.ptwnghst.ghostdrums"
    PLUGIN_MANUFACTURER_CODE Ptwn
    PLUGIN_CODE Gdrm
    FORMATS ${GD_FORMATS}
    PRODUCT_NAME "GhostDrums"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT TRUE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Generator
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(GhostDrums PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_compile_definitions(GhostDrums PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries(GhostDrums
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless tests (generator, MIDI files, kit render): cmake -DGD_TESTS=ON
option(GD_TESTS "Build the GhostDrums test harness" OFF)
if(GD_TESTS)
    juce_add_console_app(GhostDrumsTest PRODUCT_NAME "GhostDrumsTest")
    target_sources(GhostDrumsTest PRIVATE tests/harness.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(GhostDrumsTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(GhostDrumsTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
