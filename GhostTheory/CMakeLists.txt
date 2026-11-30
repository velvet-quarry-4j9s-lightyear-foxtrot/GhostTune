# GhostTheory: music theory course + Ghost plugin lessons (VST3 / AU / Standalone). Added from the repo's root CMakeLists.
# It compiles GhostSynth in (GHOSTSYNTH_EMBEDDED) for the sound design lab, so lab patches sound exactly like GhostSynth.
set(GTH_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GTH_FORMATS AU)
endif()

juce_add_plugin(GhostTheory
    COMPANY_NAME "ptwn.ghst."
    BUNDLE_ID "com.ptwnghst.ghosttheory"
    PLUGIN_MANUFACTURER_CODE Ptwn
    PLUGIN_CODE Gthy
    FORMATS ${GTH_FORMATS}
    PRODUCT_NAME "GhostTheory"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Tools
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

file(GLOB GTH_CONTENT CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Content/*.gtl)
juce_add_binary_data(GhostTheoryData SOURCES ${GTH_CONTENT} Resources/Bravura.otf)
set_target_properties(GhostTheoryData PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(GTH_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Ui.cpp
                ../GhostSynth/Source/PluginProcessor.cpp ../GhostSynth/Source/PluginEditor.cpp)
target_sources(GhostTheory PRIVATE ${GTH_SOURCES})
set(GTH_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 GHOSTSYNTH_EMBEDDED=1)
target_compile_definitions(GhostTheory PUBLIC ${GTH_DEFS})
target_link_libraries(GhostTheory
    PRIVATE GhostTheoryData juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# Headless tests: theory engine facts, every lesson parses and every quiz generates, audio, UI screenshots
option(GTH_TESTS "Build the GhostTheory tests" OFF)
if(GTH_TESTS)
    juce_add_console_app(GhostTheoryTest PRODUCT_NAME "GhostTheoryTest")
    target_sources(GhostTheoryTest PRIVATE tests/harness.cpp ${GTH_SOURCES})
    target_compile_definitions(GhostTheoryTest PRIVATE ${GTH_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(GhostTheoryTest PRIVATE GhostTheoryData juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
endif()
