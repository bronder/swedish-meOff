# Makes the listening clips that compare this app's Spring reverb and Doubler with ToneGrid's (AGPL-3.0 / GPL-3.0 / MIT source, read from a
# separate checkout: nothing of ToneGrid is copied into this repository until the choice is made).
#
#     git clone https://github.com/gbenselum/tonegrid-source <somewhere>
#     cmake -S tools/clip_maker -B build-clip-maker -G "Visual Studio 17 2022" -A x64 -DTONEGRID_DIR=<somewhere>
#     cmake --build build-clip-maker --config Release
#     build-clip-maker/ClipMaker_artefacts/Release/ClipMaker.exe <dry guitar .wav> <output folder>
cmake_minimum_required (VERSION 3.22)
project (ClipMaker VERSION 0.1.0 LANGUAGES C CXX)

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

set (TONEGRID_DIR "" CACHE PATH "A checkout of https://github.com/gbenselum/tonegrid-source")
if (NOT EXISTS "${TONEGRID_DIR}/vendor/aelapse-spring/processors/springs/Springs.cpp")
    message (FATAL_ERROR "Set TONEGRID_DIR to a checkout of tonegrid-source")
endif ()

juce_add_console_app (ClipMaker)

set (SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../Source)
target_sources (ClipMaker PRIVATE
    main.cpp
    ${SRC}/PluginProcessor.cpp ${SRC}/NamHost.cpp ${SRC}/Tone3000.cpp ${SRC}/NamLibrary.cpp ${SRC}/PluginEditor.cpp ${SRC}/UI/ChainStrip.cpp ${SRC}/UI/Stage.cpp ${SRC}/UI/Pages.cpp ${SRC}/UI/Foundry.cpp ${SRC}/UI/TopBar.cpp ${SRC}/UI/RecordWindow.cpp ${SRC}/UI/RecorderPanel.cpp ${SRC}/RecorderSession.cpp ${SRC}/Normalize.cpp ${SRC}/Video/Mp4Writer.cpp ${SRC}/Video/VideoRecorder.cpp ${SRC}/dsp/AmpDSP.cpp
    ${TONEGRID_DIR}/Source/Effects/Reverb/SpringReverbProcessor.cpp ${TONEGRID_DIR}/vendor/aelapse-spring/processors/springs/Springs.cpp
    ${TONEGRID_DIR}/Source/Effects/StereoSpread/StereoSpreadProcessor.cpp)
include (${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/FoundryArt.cmake)
amp_use_foundry_art (ClipMaker)
target_include_directories (ClipMaker PRIVATE ${SRC} ${TONEGRID_DIR}/Source ${TONEGRID_DIR}/vendor/aelapse-spring/include ${TONEGRID_DIR}/vendor/aelapse-spring/gcem/include)
# Several whole processors sit on this program's stack at once (a processor is a few hundred kB); Windows' default 1 MB is then only just enough.
if (MSVC)
    target_link_options (ClipMaker PRIVATE /STACK:16777216)
endif ()
target_compile_features (ClipMaker PRIVATE cxx_std_20)
target_compile_definitions (ClipMaker PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_CAMERA=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_compile_definitions (ClipMaker PRIVATE NAM_EXAMPLES="${SHRED_NAM_CORE_DIR}/example_models")
target_link_libraries (ClipMaker PRIVATE
    juce::juce_audio_utils juce::juce_cryptography juce::juce_audio_formats juce::juce_video juce::juce_dsp ShredNam juce::juce_recommended_config_flags)
