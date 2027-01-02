cmake_minimum_required (VERSION 3.22)

# The product is called shred-meOff. A plugin's identity to hosts comes from the
# manufacturer and plugin codes below (not from the name), so the name can change
# without breaking a saved DAW session. The CMake target stays AmpSim, which no
# one sees. Company name is still a placeholder: settle it before giving builds out.
# Release builds for other people's PCs: link the C runtime in, so no Visual C++ redistributable is needed.
# Off by default; tools/release/package.ps1 turns it on.
option (SHRED_STATIC_RUNTIME "Link the MSVC runtime statically" OFF)
if (SHRED_STATIC_RUNTIME)
    set (CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif ()
set (SHRED_COMPANY "YourName" CACHE STRING "Company name written into the app and plugin metadata")

project (AmpSim VERSION 0.6.0 LANGUAGES C CXX)

# JUCE: a checkout in third_party/JUCE is used if present (pinned, works
# offline); otherwise the tagged release is fetched.
if (EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE/CMakeLists.txt")
    set (FETCHCONTENT_SOURCE_DIR_JUCE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/JUCE" CACHE PATH "JUCE source tree")
endif ()

include (FetchContent)
FetchContent_Declare (JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        9.0.7
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable (JUCE)

# One set of sources, two products: a standalone app and a VST3.
juce_add_plugin (AmpSim
    COMPANY_NAME                 "${SHRED_COMPANY}"
    PRODUCT_NAME                 "shred-meOff"
    ICON_BIG                     "${CMAKE_CURRENT_SOURCE_DIR}/Source/UI/icon/shred-meoff-512.png"
    ICON_SMALL                   "${CMAKE_CURRENT_SOURCE_DIR}/Source/UI/icon/shred-meoff-32.png"
    PLUGIN_MANUFACTURER_CODE     YNMC
    PLUGIN_CODE                  AMP0
    FORMATS                      Standalone VST3
    VST3_CATEGORIES              "Fx Distortion"
    IS_SYNTH                     FALSE
    NEEDS_MIDI_INPUT             TRUE
    NEEDS_MIDI_OUTPUT            FALSE
    IS_MIDI_EFFECT               FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS  FALSE
    COPY_PLUGIN_AFTER_BUILD      FALSE
    # macOS asks the user before the app may use the interface's input and the webcam; these are the texts it shows.
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT   "shred-meOff needs your audio input to play and record your guitar."
    CAMERA_PERMISSION_ENABLED    TRUE
    CAMERA_PERMISSION_TEXT       "shred-meOff uses the camera to film your playing alongside the recording.")

target_sources (AmpSim PRIVATE
    Source/PluginProcessor.cpp
    Source/NamHost.cpp
    Source/Tone3000.cpp
    Source/NamLibrary.cpp
    Source/PluginEditor.cpp
    Source/UI/ChainStrip.cpp
    Source/UI/Stage.cpp
    Source/UI/Pages.cpp
    Source/UI/Foundry.cpp
    Source/UI/TopBar.cpp
    Source/UI/RecordWindow.cpp
    Source/UI/RecorderPanel.cpp
    Source/RecorderSession.cpp
    Source/Normalize.cpp
    Source/Video/Mp4Writer.cpp
    Source/Video/VideoRecorder.cpp
    Source/dsp/AmpDSP.cpp)

# macOS: the MP4 writer and the 60 fps camera capture are Objective-C++ (AVFoundation), built with ARC.
if (APPLE)
    target_sources (AmpSim PRIVATE Source/Video/Mp4WriterMac.mm Source/Video/MacCapture.mm)
    set_source_files_properties (Source/Video/Mp4WriterMac.mm Source/Video/MacCapture.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries (AmpSim PRIVATE "-framework AVFoundation" "-framework CoreMedia" "-framework CoreVideo" "-framework VideoToolbox")
endif ()

# Browse TONE3000: the app's own Publishable key (the public client id from tone3000.com, Settings, API) so players need no key of their own.
# A RELEASE BUILD NEEDS IT SET, or Browse TONE3000 asks each player for a key of their own. Keep the value in a local build setting, outside the repository.
# Never put the Secret key here or anywhere in the repository: pass this on the command line, e.g. -DSHRED_TONE3000_CLIENT_ID=<publishable key>.
set (SHRED_TONE3000_CLIENT_ID "" CACHE STRING "TONE3000 Publishable key (client id) built into the app")
if (SHRED_TONE3000_CLIENT_ID)
    target_compile_definitions (AmpSim PUBLIC SHRED_TONE3000_CLIENT_ID="${SHRED_TONE3000_CLIENT_ID}")
endif ()

target_compile_definitions (AmpSim PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_CAMERA=1       # the webcam, for video recordings
    # VST3 only: there is no VST2 build for parameter IDs to stay compatible with.
    JUCE_VST3_CAN_REPLACE_VST2=0
    # ASIO drivers for low-latency monitoring in the standalone. The build then
    # depends on the terms of Steinberg's ASIO SDK.
    JUCE_ASIO=1)

# Media Foundation (the MP4 writer and JUCE's camera class) is loaded only when a video is recorded, so the app
# still starts on a Windows "N" edition that lacks it. The delay-load options belong on the targets that link.
if (MSVC)
    foreach (t AmpSim_Standalone AmpSim_VST3)
        if (TARGET ${t})
            target_link_libraries (${t} PRIVATE delayimp)
            target_link_options (${t} PRIVATE /DELAYLOAD:mfplat.dll /DELAYLOAD:mfreadwrite.dll /DELAYLOAD:mf.dll /DELAYLOAD:wmvcore.dll)
        endif ()
    endforeach ()
endif ()

include (cmake/FoundryArt.cmake)
include (cmake/Nam.cmake)
if (TARGET shrednam_base)
    add_library (ShredNamApi INTERFACE)
    target_include_directories (ShredNamApi INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/Source/dsp)
    target_compile_definitions (ShredNamApi INTERFACE SHRED_NAM=1)
    set (SHRED_NAM_LINK ShredNamApi)
else ()
    set (SHRED_NAM_LINK ShredNam)
endif ()
amp_use_foundry_art (AmpSim)

target_link_libraries (AmpSim PRIVATE
    juce::juce_audio_utils
    juce::juce_cryptography     # SHA-256 for the sign-in challenge
    juce::juce_audio_formats    # decoding IR files
    juce::juce_video            # the webcam (Windows DirectShow, nothing extra to ship)
    juce::juce_dsp
    ${SHRED_NAM_LINK}
    ShredSpring
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# The profile (NAM) engine. On Windows it lives in two DLLs beside the program (see cmake/Nam.cmake); the program only has the small proxy that picks one.
# Elsewhere the NAM object files go straight into each final target: the model types register themselves in static initialisers that nothing refers to, so
# a static library would drop them (the app then said "No config parser registered for architecture: ...").
if (TARGET shrednam_base)
    target_sources (AmpSim PRIVATE Source/dsp/NamModelProxy.cpp)
    foreach (t AmpSim_Standalone AmpSim_VST3)
        if (TARGET ${t})
            add_dependencies (${t} shrednam_base shrednam_avx2)
            add_custom_command (TARGET ${t} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:shrednam_base> $<TARGET_FILE:shrednam_avx2> $<TARGET_FILE_DIR:${t}>)
        endif ()
    endforeach ()
else ()
    foreach (t AmpSim_Standalone AmpSim_VST3)
        if (TARGET ${t})
            target_sources (${t} PRIVATE $<TARGET_OBJECTS:ShredNam>)
        endif ()
    endforeach ()
endif ()

# The tab engine (Source/Tab, plain C++, no JUCE). Off by default: nothing in the app uses it yet, and it needs the two libraries kept out of git
# (third_party/onnxruntime and the small OpenCV build, see third_party/DEPENDENCIES.md). Turn on with -DSHRED_TAB_ENGINE=ON; the app then links the
# static library `TabEngine`, defines SHRED_TAB_ENGINE=1 and, on Windows, ships onnxruntime.dll beside the program. How to call it: docs/tab-engine-interface.md.
option (SHRED_TAB_ENGINE "Build the tab engine into the app" OFF)
if (SHRED_TAB_ENGINE)
    set (TAB_ORT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime")
    set (TAB_CV "${CMAKE_CURRENT_SOURCE_DIR}/third_party/opencv/install")
    set (TAB_CVL "${TAB_CV}/x64/vc17/staticlib")
    foreach (p "${TAB_ORT}/include" "${TAB_CV}/include")
        if (NOT EXISTS "${p}")
            message (FATAL_ERROR "SHRED_TAB_ENGINE needs ${p}: unpack ONNX Runtime and build OpenCV as described in third_party/DEPENDENCIES.md")
        endif ()
    endforeach ()
    set (TAB_SRC Source/Tab/TabEngine.cpp Source/Tab/Technique.cpp Source/Tab/Notes.cpp Source/Tab/BasicPitch.cpp Source/Tab/Curves.cpp Source/Tab/Resample.cpp
                 Source/Tab/Tracker.cpp Source/Tab/Fusion.cpp Source/Tab/Geometry.cpp Source/Tab/Hands.cpp)
    add_library (TabEngine STATIC ${TAB_SRC})
    target_compile_features (TabEngine PUBLIC cxx_std_17)
    target_include_directories (TabEngine PUBLIC Source/Tab PRIVATE "${TAB_ORT}/include" "${TAB_CV}/include")
    target_link_libraries (TabEngine PUBLIC "${TAB_ORT}/lib/onnxruntime.lib"
        "${TAB_CVL}/libopencv_calib510.a" "${TAB_CVL}/libopencv_geometry510.a" "${TAB_CVL}/libopencv_features510.a" "${TAB_CVL}/libopencv_flann510.a"
        "${TAB_CVL}/libopencv_imgproc510.a" "${TAB_CVL}/libopencv_core510.a" "${TAB_CVL}/libzlib.a" "${TAB_CVL}/liblibclapack.a")
    target_link_libraries (AmpSim PRIVATE TabEngine)
    target_compile_definitions (AmpSim PUBLIC SHRED_TAB_ENGINE=1)
    foreach (t AmpSim_Standalone AmpSim_VST3)
        if (TARGET ${t})
            add_custom_command (TARGET ${t} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${TAB_ORT}/lib/onnxruntime.dll" "$<TARGET_FILE_DIR:${t}>")
        endif ()
    endforeach ()
endif ()
