cmake_minimum_required(VERSION 3.22)
project(Nocturne VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.4
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(Nocturne
    COMPANY_NAME "NocturneAudio"
    BUNDLE_ID com.nocturneaudio.nocturne
    PLUGIN_MANUFACTURER_CODE Nctr
    PLUGIN_CODE Ntrn
    FORMATS VST3
    PRODUCT_NAME "Nocturne"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Reverb)

juce_add_binary_data(NocturneBinary SOURCES
    fullscreen.vert
    scene.frag)

target_sources(Nocturne PRIVATE
    PluginProcessor.cpp
    PluginEditor.cpp)

target_compile_definitions(Nocturne PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(MSVC)
    target_compile_options(Nocturne PRIVATE /utf-8)
endif()

target_link_libraries(Nocturne
    PRIVATE
        NocturneBinary
        juce::juce_audio_processors
        juce::juce_gui_basics
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags)
