# Surge-XT-Engine (GPL-3.0-or-later) ohne Plugin-Huelle, so wie surge-rack sie nutzt.
# Unser JUCE bleibt die einzige Kopie: Surge bekommt nur Weiterleitungs-Header darauf.
set(SURGE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/ThirdParty/surge)

get_target_property(_juce_modules juce_core INTERFACE_SOURCES)
list(GET _juce_modules 0 _juce_core_src)
get_filename_component(_juce_core_dir ${_juce_core_src} DIRECTORY)
get_filename_component(JUCE_MODULE_DIR ${_juce_core_dir} DIRECTORY)

set(SHIM ${CMAKE_BINARY_DIR}/surge-juce-shim)
file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/cmake/surge-juce-shim/modules DESTINATION ${SHIM})
foreach(mod juce_audio_basics juce_dsp juce_core juce_audio_formats)
    file(WRITE ${SHIM}/modules/${mod}/${mod}.h "#include \"${JUCE_MODULE_DIR}/${mod}/${mod}.h\"\n")
endforeach()

# Surge legt sonst einen zweiten Alias juce::juce_dsp an, der mit unserem kollidiert.
set(_surge_common ${SURGE_DIR}/src/common/CMakeLists.txt)
file(READ ${_surge_common} _txt)
string(REPLACE "  add_library(juce::juce_dsp ALIAS juce_dsp_rack_sub)\n" "" _new "${_txt}")
string(REPLACE "  juce::juce_dsp\n)" "  juce_dsp_rack_sub\n)" _new "${_new}")
if(NOT _new STREQUAL _txt)
    file(WRITE ${_surge_common} "${_new}")
endif()

# Ohne eigenes Benutzerverzeichnis keine Fehlermeldung auf der Konsole.
set(_surge_storage ${SURGE_DIR}/src/common/SurgeStorage.cpp)
file(READ ${_surge_storage} _txt)
string(REPLACE "\"' is not a directory.\",\n                        \"Path Error\");" "\"' is not a directory.\",\n                        \"Path Error\", ErrorType::GENERAL_ERROR, config.createUserDirectory);" _new "${_txt}")
if(NOT _new STREQUAL _txt)
    file(WRITE ${_surge_storage} "${_new}")
endif()

# Die Kennlinien-Tabelle der BBD-Modelle liest bei grossen Pegeln neben den Speicher.
set(_surge_bbd ${SURGE_DIR}/src/common/dsp/effects/chowdsp/bbd_utils/BBDNonlin.h)
file(READ ${_surge_bbd} _txt)
string(REPLACE "auto idx = size_t((x - offset) * scale);" "const float pos = (x - offset) * scale;\n        auto idx = pos > 0.0f ? size_t(pos < float(table.size() - 1) ? pos : float(table.size() - 1)) : size_t(0);" _new "${_txt}")
if(NOT _new STREQUAL _txt)
    file(WRITE ${_surge_bbd} "${_new}")
endif()

# ohne CLAP-Huelle
set(_surge_src ${SURGE_DIR}/src/CMakeLists.txt)
file(READ ${_surge_src} _txt)
string(REPLACE "\nif(SURGE_BUILD_CLAP)\n" "\nif(FALSE)\n" _new "${_txt}")
if(NOT _new STREQUAL _txt)
    file(WRITE ${_surge_src} "${_new}")
endif()

set(SURGE_SKIP_JUCE_FOR_RACK TRUE CACHE BOOL "" FORCE)
set(SURGE_SKIP_LUA TRUE CACHE BOOL "" FORCE)
set(SURGE_SKIP_AIRWINDOWS TRUE CACHE BOOL "" FORCE)
set(SURGE_SKIP_ODDSOUND_MTS TRUE CACHE BOOL "" FORCE)
set(SURGE_SKIP_VST3 TRUE CACHE BOOL "" FORCE)
set(SURGE_SKIP_ALSA TRUE CACHE BOOL "" FORCE)
set(SURGE_SKIP_STANDALONE TRUE CACHE BOOL "" FORCE)
set(SURGE_COMPILE_BLOCK_SIZE 8 CACHE STRING "" FORCE)
set(SURGE_JUCE_PATH ${SHIM} CACHE PATH "" FORCE)

# CMake 4 lehnt die alte Mindestversion von libsamplerate sonst ab.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
add_subdirectory(${SURGE_DIR} surge EXCLUDE_FROM_ALL)
unset(CMAKE_POLICY_VERSION_MINIMUM)
if(MSVC)
    target_compile_options(surge-common PRIVATE /w /bigobj)
else()
    target_compile_options(surge-common PRIVATE -w)
endif()
