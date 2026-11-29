include(FetchContent)

# JUCE is pinned to an exact release for reproducible builds (spec §4.2).
# 8.0.15 = commit 91ad83ae34a81e0833b1a2b0866f54846370ae53
# Offline/local builds: pass -DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

set(FENIX_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FENIX_FORMATS AU)
endif()

juce_add_plugin(FenixGroove
    COMPANY_NAME                "FENIX"
    BUNDLE_ID                   com.fenix.groove
    PLUGIN_MANUFACTURER_CODE    Fnix
    PLUGIN_CODE                 Fgrv
    FORMATS                     ${FENIX_FORMATS}
    # File-system-safe product name; the UI shows the "FEN!X GROOVE" brand.
    PRODUCT_NAME                "FENIX GROOVE"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Synth Generator
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice)

target_sources(FenixGroove PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/PianoRoll.cpp
    Source/SystemClipboardFiles.cpp)

target_compile_definitions(FenixGroove PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE=0)

target_link_libraries(FenixGroove
    PRIVATE
        fenix_groove_core
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Headless fake-host smoke test of the real processor + editor.
# It reuses the plugin's compiled JUCE code (the FenixGroove shared-code library),
# so it only needs the same include paths and defines, not a second copy of JUCE.
add_executable(FenixGrooveSmokeTest tests/PluginSmokeTest.cpp)
target_include_directories(FenixGrooveSmokeTest PRIVATE $<TARGET_PROPERTY:FenixGroove,INCLUDE_DIRECTORIES>)
target_compile_definitions(FenixGrooveSmokeTest PRIVATE $<TARGET_PROPERTY:FenixGroove,COMPILE_DEFINITIONS>)
target_link_libraries(FenixGrooveSmokeTest PRIVATE FenixGroove fenix_groove_core)
add_test(NAME plugin_smoke_test COMMAND FenixGrooveSmokeTest)
