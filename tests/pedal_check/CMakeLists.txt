# Draws the stage screen to PNG files (the main screen, then each large page over it), with no audio device and no window.
#
#     cmake -S tests/pedal_check -B build-pedal-check -G "Visual Studio 17 2022" -A x64
#     cmake --build build-pedal-check --config Release
#     build-pedal-check/PedalCheck_artefacts/Release/PedalCheck.exe <output folder> [width]
cmake_minimum_required (VERSION 3.22)
project (PedalCheck VERSION 0.1.0 LANGUAGES C CXX)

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

juce_add_console_app (PedalCheck)

set (SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../Source)
target_sources (PedalCheck PRIVATE
    main.cpp
    ${SRC}/PluginProcessor.cpp ${SRC}/NamHost.cpp ${SRC}/Tone3000.cpp ${SRC}/NamLibrary.cpp ${SRC}/PluginEditor.cpp ${SRC}/UI/ChainStrip.cpp ${SRC}/UI/Stage.cpp ${SRC}/UI/Pages.cpp ${SRC}/UI/Foundry.cpp ${SRC}/UI/TopBar.cpp ${SRC}/UI/RecordWindow.cpp ${SRC}/UI/RecorderPanel.cpp ${SRC}/RecorderSession.cpp ${SRC}/Normalize.cpp ${SRC}/Video/Mp4Writer.cpp ${SRC}/Video/VideoRecorder.cpp ${SRC}/dsp/AmpDSP.cpp)
include (${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/FoundryArt.cmake)
amp_use_foundry_art (PedalCheck)
target_include_directories (PedalCheck PRIVATE ${SRC})
# Several whole processors sit on this program's stack at once (a processor is a few hundred kB); Windows' default 1 MB is then only just enough.
if (MSVC)
    target_link_options (PedalCheck PRIVATE /STACK:16777216)
endif ()
target_compile_definitions (PedalCheck PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_CAMERA=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_compile_definitions (PedalCheck PRIVATE NAM_EXAMPLES="${SHRED_NAM_CORE_DIR}/example_models")
target_link_libraries (PedalCheck PRIVATE
    juce::juce_audio_utils juce::juce_cryptography juce::juce_audio_formats juce::juce_video juce::juce_dsp ShredNam ShredSpring juce::juce_recommended_config_flags)
