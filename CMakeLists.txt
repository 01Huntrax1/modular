cmake_minimum_required(VERSION 3.22)

project(ModularSynth VERSION 0.1.0 LANGUAGES C CXX)

# Surge baut mit statischer MSVC-Laufzeit; alle Teile muessen dieselbe benutzen.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Compiler-Cache fuer lokale Builds: wird benutzt, wenn sccache oder ccache installiert ist
option(MODULAR_USE_CCACHE "sccache/ccache benutzen, falls vorhanden" ON)
if(MODULAR_USE_CCACHE AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(MODULAR_CCACHE NAMES sccache ccache)
    if(MODULAR_CCACHE)
        set(CMAKE_C_COMPILER_LAUNCHER "${MODULAR_CCACHE}")
        set(CMAKE_CXX_COMPILER_LAUNCHER "${MODULAR_CCACHE}")
        message(STATUS "Compiler-Cache: ${MODULAR_CCACHE}")
    endif()
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(MODULAR_BUILD_TESTS "Engine-Tests bauen" ON)
option(MODULAR_BUILD_STANDALONE "Standalone-App bauen" ON)
option(MODULAR_BUILD_PLUGIN "Plugin (VST3/AU) bauen" ON)

# JUCE: entweder lokaler Checkout (-DMODULAR_JUCE_DIR=/pfad/zu/JUCE) oder automatisch per FetchContent.
set(MODULAR_JUCE_TAG "8.0.15" CACHE STRING "JUCE Git-Tag, der geladen wird")
set(MODULAR_JUCE_DIR "" CACHE PATH "Optionaler Pfad zu einem lokalen JUCE-Checkout")

if(MODULAR_JUCE_DIR)
    add_subdirectory(${MODULAR_JUCE_DIR} juce EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG ${MODULAR_JUCE_TAG}
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(juce)
endif()

# ---------------------------------------------------------------------------
# Mutable-DSP (MIT, siehe ThirdParty/mutable): Macro-Oszillatoren, Resonator, Texture, Modal, Meta-Modulator
# ---------------------------------------------------------------------------
file(GLOB_RECURSE MUTABLE_SOURCES CONFIGURE_DEPENDS ThirdParty/mutable/*.cc)
list(FILTER MUTABLE_SOURCES EXCLUDE REGEX "braids/settings\\.cc$")
add_library(MutableDsp STATIC ${MUTABLE_SOURCES})
target_include_directories(MutableDsp PUBLIC ThirdParty/mutable)
target_compile_definitions(MutableDsp PUBLIC TEST)
set_target_properties(MutableDsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(MutableDsp PRIVATE -O2 -w)
else()
    target_compile_options(MutableDsp PRIVATE /w)
endif()

# ---------------------------------------------------------------------------
# Engine: Modul-System, Patch-Graph und DSP-Module (ohne GUI)
# ---------------------------------------------------------------------------
include(cmake/Surge.cmake)
include(cmake/SurgeWt.cmake)

add_library(ModularEngine STATIC
    Source/Engine/Module.cpp
    Source/Engine/Patch.cpp
    Source/Engine/ModuleFactory.cpp
    Source/Engine/SourceModules.cpp
    Source/Engine/ProcessorModules.cpp
    Source/Engine/EffectModules.cpp
    Source/Engine/WestCoastModules.cpp
    Source/Engine/SystemModules.cpp
    Source/Engine/StudioModules.cpp
    Source/Engine/TileModules.cpp
    Source/Engine/CreamModules.cpp
    Source/Engine/TerminalModules.cpp
    Source/Engine/System100Modules.cpp
    Source/Engine/System100Extra.cpp
    Source/Engine/System55Modules.cpp
    Source/Engine/ExtraModules1.cpp
    Source/Engine/ExtraModules2.cpp
    Source/Engine/ExtraModules3.cpp
    Source/Engine/ExtraModules4.cpp
    Source/Engine/ExtraModules5.cpp
    Source/Engine/SamplerModule.cpp
    Source/Engine/System55Extra.cpp
    Source/Engine/System2500Modules.cpp
    Source/Engine/System2500Extra.cpp
    Source/Engine/SemiModularModules.cpp
    Source/Engine/NeutronModule.cpp
    Source/Engine/MutableModules.cpp
    Source/Engine/A100Filters.cpp
    Source/Engine/A100Sources.cpp
    Source/Engine/A100Control.cpp
    Source/Engine/TwistedModule.cpp
    Source/Engine/DeviceSpace.cpp
    Source/Engine/DeviceDrive.cpp
    Source/Engine/DeviceSynths.cpp
    Source/Engine/DevicePro.cpp
    Source/Engine/DeviceSeq.cpp
    Source/Engine/DeviceKeys.cpp
    Source/Engine/DeviceFxStr.cpp
    Source/Engine/DeviceEuro.cpp
    Source/Engine/DeviceDice.cpp
    Source/Engine/DeviceCoins.cpp
    Source/Engine/DeviceGrand.cpp
    Source/Engine/DeviceCoast.cpp
    Source/Engine/DeviceBeast.cpp
    Source/Engine/DeviceFlight.cpp
    Source/Engine/DeviceStudio500.cpp
    Source/Engine/DeviceStomp.cpp
    Source/Engine/DeviceAcid.cpp
    Source/Engine/DeviceVcvOpen.cpp
    Source/Engine/DeviceSurge.cpp
    Source/Engine/DeviceConsole.cpp
    Source/Engine/DeviceDrum909.cpp
    Source/Engine/DeviceRack500.cpp
    Source/Engine/DevicePocket.cpp
    ThirdParty/valley/Plateau/Dattorro.cpp
    ThirdParty/valley/dsp/filters/OnePoleFilters.cpp
    ThirdParty/valley/utilities/Utilities.cpp
    Source/Engine/Presets.cpp)

target_include_directories(ModularEngine PUBLIC Source)
# MSVC kennt M_PI sonst nicht (Valley, Surge)
target_compile_definitions(ModularEngine PRIVATE _USE_MATH_DEFINES)
if(MSVC)
    target_compile_options(ModularEngine PRIVATE /Zc:__cplusplus /bigobj)
endif()
target_link_libraries(ModularEngine
    PUBLIC
        juce::juce_core
        juce::juce_audio_basics
        MutableDsp
    PRIVATE
        surge-common
        SurgeWavetables
        juce::juce_dsp
        juce::juce_audio_formats
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
target_compile_definitions(ModularEngine PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0)

# ---------------------------------------------------------------------------
# Tests
# ---------------------------------------------------------------------------
if(MODULAR_BUILD_TESTS)
    enable_testing()
    add_executable(ModularTests Tests/EngineTests.cpp)
    target_link_libraries(ModularTests PRIVATE ModularEngine juce::juce_recommended_config_flags)
    add_test(NAME EngineTests COMMAND ModularTests)

    add_executable(ModularStress Tests/Stress.cpp)
    target_link_libraries(ModularStress PRIVATE ModularEngine juce::juce_recommended_config_flags)

    add_executable(ModularAudit Tests/Audit.cpp)
    target_link_libraries(ModularAudit PRIVATE ModularEngine juce::juce_recommended_config_flags)
endif()

# ---------------------------------------------------------------------------
# Plugin
# ---------------------------------------------------------------------------
if(MODULAR_BUILD_PLUGIN)
    if(APPLE)
        set(MODULAR_FORMATS VST3 AU)
    else()
        set(MODULAR_FORMATS VST3)
    endif()
    if(MODULAR_BUILD_STANDALONE)
        list(APPEND MODULAR_FORMATS Standalone)
    endif()

    # Zwei Plugins aus denselben Quellen: das Instrument und ein Effekt mit Audioeingang.
    function(modular_add_plugin target code synth category product)
        juce_add_plugin(${target}
            COMPANY_NAME "01Huntrax1"
            PLUGIN_MANUFACTURER_CODE Hntx
            PLUGIN_CODE ${code}
            IS_SYNTH ${synth}
            NEEDS_MIDI_INPUT TRUE
            NEEDS_MIDI_OUTPUT FALSE
            EDITOR_WANTS_KEYBOARD_FOCUS TRUE
            COPY_PLUGIN_AFTER_BUILD FALSE
            VST3_CATEGORIES ${category}
            FORMATS ${MODULAR_FORMATS}
            PRODUCT_NAME "${product}")

        target_sources(${target} PRIVATE
            Source/Plugin/PluginProcessor.cpp
            Source/UI/ModularEditor.cpp
            Source/UI/PatchCanvas.cpp
            Source/UI/ModuleComponent.cpp
            Source/UI/ModuleBrowser.cpp)

        target_compile_definitions(${target} PUBLIC
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0)

        target_link_libraries(${target}
            PRIVATE
                ModularEngine
                juce::juce_audio_utils
            PUBLIC
                juce::juce_recommended_config_flags
                juce::juce_recommended_warning_flags)
    endfunction()

    modular_add_plugin(ModularSynth Mdlr TRUE "Instrument;Synth" "Modular Synth")
    modular_add_plugin(ModularFX Mdfx FALSE "Fx" "Modular FX")

    if(MODULAR_BUILD_TESTS)
        add_executable(ModularRender Tests/Render.cpp)
        target_link_libraries(ModularRender PRIVATE ModularSynth ModularEngine juce::juce_audio_utils)
        target_include_directories(ModularRender PRIVATE Source)
    endif()
endif()
