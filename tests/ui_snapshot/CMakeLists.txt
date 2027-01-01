# Draws the editor to PNG files, one per page, with no audio device and no window: for looking at the interface.
#
#     cmake -S tests/ui_snapshot -B build-shots -G "Visual Studio 17 2022" -A x64
#     cmake --build build-shots --config Release
#     build-shots/AmpSimShots_artefacts/Release/AmpSimShots.exe <output folder>
cmake_minimum_required (VERSION 3.22)
project (AmpSimShots VERSION 0.1.0 LANGUAGES C CXX)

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

juce_add_console_app (AmpSimShots)

set (SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../Source)
target_sources (AmpSimShots PRIVATE
    main.cpp
    ${SRC}/PluginProcessor.cpp ${SRC}/NamHost.cpp ${SRC}/Tone3000.cpp ${SRC}/NamLibrary.cpp ${SRC}/PluginEditor.cpp ${SRC}/UI/ChainStrip.cpp ${SRC}/UI/Pages.cpp ${SRC}/UI/Foundry.cpp ${SRC}/UI/TopBar.cpp ${SRC}/UI/RecordWindow.cpp ${SRC}/UI/RecorderPanel.cpp ${SRC}/RecorderSession.cpp ${SRC}/Normalize.cpp ${SRC}/Video/Mp4Writer.cpp ${SRC}/Video/VideoRecorder.cpp ${SRC}/dsp/AmpDSP.cpp)
include (${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/FoundryArt.cmake)
amp_use_foundry_art (AmpSimShots)
target_include_directories (AmpSimShots PRIVATE ${SRC})
target_compile_definitions (AmpSimShots PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_CAMERA=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_compile_definitions (AmpSimShots PRIVATE NAM_EXAMPLES="${SHRED_NAM_CORE_DIR}/example_models")
target_link_libraries (AmpSimShots PRIVATE
    juce::juce_audio_utils juce::juce_cryptography juce::juce_audio_formats juce::juce_video juce::juce_dsp ShredNam ShredSpring juce::juce_recommended_config_flags)
