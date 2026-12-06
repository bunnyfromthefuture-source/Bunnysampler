cmake_minimum_required(VERSION 3.22)
project(SamplePlayer87 VERSION 0.3.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(SamplePlayer87
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    COMPANY_NAME "Personal"
    PLUGIN_MANUFACTURER_CODE Smpl
    PLUGIN_CODE Sp87
    FORMATS VST3
    COPY_PLUGIN_AFTER_BUILD FALSE
    PRODUCT_NAME "Sample Player '87")

# MSBuild on Windows breaks on an apostrophe in the name of the internal static library,
# so that library gets a plain name. The plugin itself is still "Sample Player '87".
set_target_properties(SamplePlayer87 PROPERTIES
    OUTPUT_NAME "SamplePlayer87_SharedCode"
    ARCHIVE_OUTPUT_NAME "SamplePlayer87_SharedCode")

target_sources(SamplePlayer87 PRIVATE
    Source/SampleLibrary.cpp
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

target_compile_definitions(SamplePlayer87 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(SamplePlayer87 PRIVATE
    juce::juce_audio_utils
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
