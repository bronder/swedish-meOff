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

juce_add_console_app (AmpSimShots)

set (SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../Source)
target_sources (AmpSimShots PRIVATE
    main.cpp
    ${SRC}/PluginProcessor.cpp ${SRC}/PluginEditor.cpp ${SRC}/UI/ChainStrip.cpp ${SRC}/UI/Pages.cpp ${SRC}/UI/Foundry.cpp ${SRC}/UI/TopBar.cpp ${SRC}/UI/RecordWindow.cpp ${SRC}/Normalize.cpp ${SRC}/Video/Mp4Writer.cpp ${SRC}/Video/VideoRecorder.cpp ${SRC}/dsp/AmpDSP.cpp)
include (${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/FoundryArt.cmake)
amp_use_foundry_art (AmpSimShots)
target_include_directories (AmpSimShots PRIVATE ${SRC})
target_compile_definitions (AmpSimShots PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_CAMERA=1 JUCE_MODAL_LOOPS_PERMITTED=1)
target_link_libraries (AmpSimShots PRIVATE
    juce::juce_audio_utils juce::juce_audio_formats juce::juce_video juce::juce_dsp juce::juce_recommended_config_flags)

# The Tab page too, when asked: -DSHRED_TAB_ENGINE=ON (needs the same third_party libraries as the app).
option (SHRED_TAB_ENGINE "Include the Tab page" OFF)
if (SHRED_TAB_ENGINE)
    set (ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
    set (TAB_ORT "${ROOT}/third_party/onnxruntime")
    set (TAB_CV "${ROOT}/third_party/opencv/install")
    set (TAB_CVL "${TAB_CV}/x64/vc17/staticlib")
    file (GLOB TAB_SRC "${ROOT}/Source/Tab/*.cpp")
    add_library (TabEngineShots STATIC ${TAB_SRC})
    target_compile_features (TabEngineShots PUBLIC cxx_std_17)
    target_include_directories (TabEngineShots PUBLIC "${ROOT}/Source/Tab" PRIVATE "${TAB_ORT}/include" "${TAB_CV}/include")
    target_link_libraries (TabEngineShots PUBLIC "${TAB_ORT}/lib/onnxruntime.lib"
        "${TAB_CVL}/libopencv_calib510.a" "${TAB_CVL}/libopencv_geometry510.a" "${TAB_CVL}/libopencv_features510.a" "${TAB_CVL}/libopencv_flann510.a"
        "${TAB_CVL}/libopencv_imgproc510.a" "${TAB_CVL}/libopencv_core510.a" "${TAB_CVL}/libzlib.a" "${TAB_CVL}/liblibclapack.a")
    target_sources (AmpSimShots PRIVATE ${SRC}/UI/TabPage.cpp ${SRC}/UI/TabVideo.cpp)
    target_link_libraries (AmpSimShots PRIVATE TabEngineShots)
    target_compile_definitions (AmpSimShots PUBLIC SHRED_TAB_ENGINE=1)
    add_custom_command (TARGET AmpSimShots POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${TAB_ORT}/lib/onnxruntime.dll" "$<TARGET_FILE_DIR:AmpSimShots>")
endif ()
