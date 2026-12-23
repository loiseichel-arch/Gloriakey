cmake_minimum_required (VERSION 3.22)

# Universal binary (Apple Silicon + Intel), macOS 11 and later.
# These two must be set BEFORE project(): set after it, they are ignored.
set (CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set (CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")

project (GloriaKey VERSION 0.1.0 LANGUAGES C CXX)

set (CMAKE_CXX_STANDARD 17)
set (CMAKE_CXX_STANDARD_REQUIRED ON)

set (JUCE_PATH "" CACHE PATH "Local JUCE folder (empty = download)")
if (JUCE_PATH)
    add_subdirectory ("${JUCE_PATH}" JUCE)
else()
    include (FetchContent)
    FetchContent_Declare (JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.11
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable (JUCE)
endif()

# Planet Gloria: same company name and manufacturer code (Pglo) for every plugin.
# An instrument with a silent output, not an effect: Blue Cat PatchWork Synth
# does not run an effect that asks for an audio input.
juce_add_plugin (GloriaKey
    COMPANY_NAME              "Planet Gloria"
    BUNDLE_ID                 "com.planetgloria.gloriakey"
    PLUGIN_MANUFACTURER_CODE  Pglo
    PLUGIN_CODE               Glky
    PRODUCT_NAME              "GloriaKey"
    PLUGIN_NAME               "GloriaKey"
    FORMATS                   VST3
    IS_SYNTH                  TRUE
    NEEDS_MIDI_INPUT          TRUE
    NEEDS_MIDI_OUTPUT         TRUE
    IS_MIDI_EFFECT            FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES           Instrument
    COPY_PLUGIN_AFTER_BUILD   FALSE)

set (GLORIAKEY_SOURCES Source/PluginProcessor.cpp Source/PluginEditor.cpp)
target_sources (GloriaKey PRIVATE ${GLORIAKEY_SOURCES})
target_include_directories (GloriaKey PRIVATE Source)

# Patrick Hand and Caveat (SIL Open Font License), compiled into the plugin.
file (GLOB GLORIAKEY_FONTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Assets/Fonts/*.ttf")
juce_add_binary_data (GloriaKeyAssets SOURCES ${GLORIAKEY_FONTS})

target_compile_definitions (GloriaKey PUBLIC
    GLORIAKEY_HAS_FONTS=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
target_link_libraries (GloriaKey
    PRIVATE GloriaKeyAssets juce::juce_audio_utils
    PUBLIC  juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
if (UNIX AND NOT APPLE)
    target_compile_definitions (GloriaKey PUBLIC JUCE_ALSA=0 JUCE_JACK=0)
endif()

# tests: the music, the MIDI engine, the presets, pictures of the window.
# host_test: loads the built VST3 the way a host does.
option (GLORIAKEY_TESTS "Build the tests" OFF)
if (GLORIAKEY_TESTS)
    foreach (t tests host_test)
        juce_add_console_app (${t} PRODUCT_NAME "${t}")
        target_compile_definitions (${t} PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_ALSA=0 JUCE_JACK=0)
        target_link_libraries (${t} PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
    endforeach()
    target_sources (host_test PRIVATE tools/host_test.cpp)
    target_compile_definitions (host_test PRIVATE JUCE_PLUGINHOST_VST3=1)
    target_sources (tests PRIVATE tools/tests.cpp ${GLORIAKEY_SOURCES})
    target_include_directories (tests PRIVATE Source)
    target_link_libraries (tests PRIVATE GloriaKeyAssets)
    target_compile_definitions (tests PRIVATE GLORIAKEY_HAS_FONTS=1 JucePlugin_Name="GloriaKey" JucePlugin_VersionString="${PROJECT_VERSION}")
endif()
