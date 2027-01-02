# A check for the JUCE side of AmpSim: it builds the real processor into a
# console program that compares the processor's output with convolutions
# worked out in main.cpp. A project of its own, so the app's build is untouched.
#
#     cmake -S tests/perf_bench -B build-perf -G "Visual Studio 17 2022" -A x64
#     cmake --build build-perf --config Release
#     build-perf/AmpSimPerfBench_artefacts/Release/AmpSimPerfBench.exe
#
# It needs the same compiler as the app.
cmake_minimum_required (VERSION 3.22)
project (AmpSimPerfBench VERSION 0.1.0 LANGUAGES C CXX)

# Same JUCE as the app: the checkout in third_party/JUCE if present, otherwise fetched.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/JUCE/CMakeLists.txt")
    set (FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/JUCE" CACHE PATH "JUCE source tree")
endif ()

include (FetchContent)
FetchContent_Declare (JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable (JUCE)
include (${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/Nam.cmake)

juce_add_console_app (AmpSimPerfBench)

target_sources (AmpSimPerfBench PRIVATE
    main.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/PluginProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/NamHost.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/Tone3000.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/NamLibrary.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/PluginEditor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/UI/ChainStrip.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/UI/Stage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/UI/Pages.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/UI/Foundry.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/UI/TopBar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/UI/RecordWindow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/UI/RecorderPanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/RecorderSession.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/Normalize.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/Video/Mp4Writer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/Video/VideoRecorder.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../Source/dsp/AmpDSP.cpp)

include (${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/FoundryArt.cmake)
amp_use_foundry_art (AmpSimPerfBench)
target_include_directories (AmpSimPerfBench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../Source)

if (MSVC)
    target_compile_options (AmpSimPerfBench PRIVATE /arch:AVX2)
endif ()
target_compile_definitions (AmpSimPerfBench PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_CAMERA=1
    JUCE_ASIO=1)

target_compile_definitions (AmpSimPerfBench PRIVATE NAM_EXAMPLES="${SHRED_NAM_CORE_DIR}/example_models")
target_link_libraries (AmpSimPerfBench PRIVATE
    juce::juce_audio_utils
    juce::juce_cryptography
    juce::juce_audio_formats
    juce::juce_video
    juce::juce_dsp
    ShredNam
    ShredSpring
    juce::juce_recommended_config_flags)

# One long main() with many checks: give it a bigger stack than the 1 MB default.
if (MSVC)
    target_link_options (AmpSimPerfBench PRIVATE /STACK:16777216)
endif()

# main() keeps a great many processors and buffers in one frame; give the program a bigger stack than Windows' 1 MB.
if (MSVC)
    target_link_options (AmpSimPerfBench PRIVATE /STACK:33554432)
endif ()
