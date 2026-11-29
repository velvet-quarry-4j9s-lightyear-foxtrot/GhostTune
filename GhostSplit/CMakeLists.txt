# GhostSplit: AI stem splitter + drum splitter (VST3 / AU / Standalone). Added from the repo's root CMakeLists.
# (Model downloads use the OS networking on macOS / Windows; JUCE_USE_CURL only matters on Linux, where it is off.)
# The AI engine (ONNX Runtime) and the Demucs models are downloaded at first use, not linked or bundled.
set(GSP_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND GSP_FORMATS AU)
endif()

juce_add_plugin(GhostSplit
    COMPANY_NAME "ptwn.ghst."
    BUNDLE_ID "com.ptwnghst.ghostsplit"
    PLUGIN_MANUFACTURER_CODE Ptwn
    PLUGIN_CODE Gspl
    FORMATS ${GSP_FORMATS}
    PRODUCT_NAME "GhostSplit"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Instrument Sampler
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

set(GSP_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp Source/Separator.cpp)
target_sources(GhostSplit PRIVATE ${GSP_SOURCES})
set(GSP_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
             JUCE_USE_MP3AUDIOFORMAT=1 JUCE_USE_FLAC=1 JUCE_USE_OGGVORBIS=1 JUCE_USE_WINDOWS_MEDIA_FORMAT=1)
target_compile_definitions(GhostSplit PUBLIC ${GSP_DEFS})
target_link_libraries(GhostSplit
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
if(UNIX AND NOT APPLE)
    target_link_libraries(GhostSplit PRIVATE dl)
endif()

# Headless tests (drum splitter, ONNX plumbing, real separation when models are present, plugin flow, screenshots)
option(GSP_TESTS "Build the GhostSplit tests" OFF)
if(GSP_TESTS)
    juce_add_console_app(GhostSplitTest PRODUCT_NAME "GhostSplitTest")
    target_sources(GhostSplitTest PRIVATE tests/harness.cpp ${GSP_SOURCES})
    target_compile_definitions(GhostSplitTest PRIVATE ${GSP_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(GhostSplitTest PRIVATE juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)
    if(UNIX AND NOT APPLE)
        target_link_libraries(GhostSplitTest PRIVATE dl)
    endif()
endif()
