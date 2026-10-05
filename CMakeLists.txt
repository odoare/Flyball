cmake_minimum_required(VERSION 3.22)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# These MUST come before project(): that is where CMake configures the Apple
# toolchain and reads them. Set afterwards, CMAKE_OSX_DEPLOYMENT_TARGET is
# ignored outright and the architectures are unreliable.
#
# 10.13 is JUCE 8's floor. It has to be well below 11.0 or the plugin refuses
# to load on Catalina (10.15); the arm64 slice of a universal build is clamped
# up to 11.0 by the toolchain on its own, so this costs nothing.
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS deployment version")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Target architectures")
endif()

project(Dynette VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE is expected as a sibling of this repo; FxmeTools lives in-tree as a git
# submodule under lib/. The helper registers the JUCE module and adds FxmeCore,
# the JUCE-free half (the Regalia-Mitra sections, the gain computer, the
# spectrum analyser), as a second include root for the same <FxmeTools/...>
# spelling. Dynette compiles none of the WDL convolution sources, so it links
# the two targets directly rather than through fxmetools_attach().
add_subdirectory(../JUCE JUCE)
include(${CMAKE_CURRENT_SOURCE_DIR}/lib/FxmeTools/cmake/FxmeTools.cmake)

juce_add_plugin(Dynette
    COMPANY_NAME                "FX-Mechanics"
    COMPANY_WEBSITE             "www.fx-mechanics.com"
    PLUGIN_MANUFACTURER_CODE    FXME
    PLUGIN_CODE                 DYNT
    FORMATS                     AU VST3 Standalone
    COPY_PLUGIN_AFTER_BUILD     FALSE
    PRODUCT_NAME                "Dynette"
    DESCRIPTION                 "FX-Mechanics dynamic equalizer"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    VST3_CATEGORIES             Fx EQ Dynamics
    AU_MAIN_TYPE                kAudioUnitType_Effect
    BUNDLE_ID                   "com.FXMechanics.Dynette"
)

# Source files are discovered recursively so adding a new component does not
# require editing this file. Re-run the CMake configure after adding files.
file(GLOB_RECURSE DYNETTE_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h
)
target_sources(Dynette PRIVATE ${DYNETTE_SOURCES})
target_include_directories(Dynette PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp)

# Image assets (logo, icon, splash) and factory preset XML. PresetManager keeps
# every embedded "*_xml" resource whose root tag matches the APVTS state type
# ("Parameters") and ignores the rest. Binary-data names come from file names
# only: keep them distinct.
file(GLOB DYNETTE_ASSETS CONFIGURE_DEPENDS
                         ${CMAKE_CURRENT_SOURCE_DIR}/Source/Assets/*.png
                         ${CMAKE_CURRENT_SOURCE_DIR}/Source/Assets/*.jpg
                         ${CMAKE_CURRENT_SOURCE_DIR}/Source/Assets/*.xml)
if(DYNETTE_ASSETS)
    juce_add_binary_data(DynetteBinaryData SOURCES ${DYNETTE_ASSETS})
    set_target_properties(DynetteBinaryData PROPERTIES
        POSITION_INDEPENDENT_CODE TRUE
        INTERPROCEDURAL_OPTIMIZATION OFF)
    target_link_libraries(Dynette PRIVATE DynetteBinaryData)
    target_compile_definitions(Dynette PRIVATE DYNETTE_HAS_BINARY_DATA=1)
else()
    target_compile_definitions(Dynette PRIVATE DYNETTE_HAS_BINARY_DATA=0)
endif()

juce_generate_juce_header(Dynette)

target_compile_definitions(Dynette
    PUBLIC
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
)

target_link_libraries(Dynette
    PRIVATE
        FxmeTools
        FxmeCore
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_plugin_client
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_dsp
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# The plugin's own DSP (the band and the engine, JUCE-free) against FxmeCore
# alone, offline: -DDYNETTE_BUILD_TESTS=ON, target DynetteEngineTests.
option(DYNETTE_BUILD_TESTS "Build Dynette's headless engine tests" OFF)
if(DYNETTE_BUILD_TESTS)
    add_executable(DynetteEngineTests tests/EngineTests.cpp)
    target_include_directories(DynetteEngineTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp)
    target_link_libraries(DynetteEngineTests PRIVATE FxmeCore)
endif()
