cmake_minimum_required(VERSION 3.22)
# macOS: build for Apple Silicon and Intel. Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(MORPHIX VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Use -DJUCE_PATH=/path/to/JUCE for a local copy, otherwise it is downloaded.
if(JUCE_PATH)
  add_subdirectory(${JUCE_PATH} JUCE EXCLUDE_FROM_ALL)
else()
  include(FetchContent)
  FetchContent_Declare(juce GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 9.0.7 GIT_SHALLOW ON)
  FetchContent_MakeAvailable(juce)
endif()

set(MORPHIX_FORMATS VST3 Standalone)
if(APPLE)
  list(APPEND MORPHIX_FORMATS AU)
endif()

# Change the manufacturer name and codes before you distribute the plugin.
juce_add_plugin(Morphix
  PRODUCT_NAME "MORPHIX"
  COMPANY_NAME "Morphix Audio"
  BUNDLE_ID com.morphixaudio.morphix
  PLUGIN_MANUFACTURER_CODE Mrfx
  PLUGIN_CODE Mph1
  FORMATS ${MORPHIX_FORMATS}
  VST3_CATEGORIES Fx Modulation
  AU_MAIN_TYPE kAudioUnitType_MusicEffect
  NEEDS_MIDI_INPUT TRUE
  COPY_PLUGIN_AFTER_BUILD FALSE)

juce_generate_juce_header(Morphix)

target_sources(Morphix PRIVATE
  src/dsp/Engine.cpp
  src/state/Params.cpp
  src/state/Presets.cpp
  src/plugin/PluginProcessor.cpp
  src/ui/PluginEditor.cpp)

target_compile_definitions(Morphix PUBLIC
  JUCE_WEB_BROWSER=0
  JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Morphix
  PRIVATE juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(MORPHIX_BUILD_TESTS "Build the test runner and screenshot tool" ON)
if(MORPHIX_BUILD_TESTS)
  enable_testing()
  foreach(tool Tests Screenshot)
    set(target Morphix${tool})
    if(tool STREQUAL Tests)
      add_executable(${target} tests/Tests.cpp)
    else()
      add_executable(${target} tools/Screenshot.cpp)
    endif()
    # Link the plugin's shared code so the tests exercise exactly what ships.
    target_link_libraries(${target} PRIVATE Morphix juce::juce_audio_utils juce::juce_dsp)
    target_compile_definitions(${target} PRIVATE $<TARGET_PROPERTY:Morphix,COMPILE_DEFINITIONS>)
    target_include_directories(${target} PRIVATE $<TARGET_PROPERTY:Morphix,INCLUDE_DIRECTORIES>)
  endforeach()
  add_test(NAME dsp COMMAND MorphixTests)
endif()
