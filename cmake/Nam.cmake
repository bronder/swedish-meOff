# Neural Amp Modeler support: the library `ShredNam` (Source/dsp/NamModel.cpp + NeuralAmpModelerCore, MIT licence).
#
# NeuralAmpModelerCore is fetched at configure time, like JUCE, and is not part of this repository. It carries Eigen (MPL-2) as a submodule and
# nlohmann/json (MIT) in its tree. To build offline, give the folder of an existing clone:  -DFETCHCONTENT_SOURCE_DIR_NAMCORE=<path>
# An OBJECT library, so the model types that register themselves in static initialisers are not dropped by the linker. C++20 (the Core needs it); the app stays C++17 because NamModel.h shows no NAM types.
include (FetchContent)

if (NOT TARGET ShredNam)
    FetchContent_Declare (NamCore
        GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git
        GIT_TAG        98e6836298529c130241c3a54fc990a2c841f3ec   # 0.7.0
        GIT_SUBMODULES Dependencies/eigen
        SOURCE_SUBDIR  does-not-exist)   # only fetch: its own CMakeLists builds command-line tools we do not want
    FetchContent_MakeAvailable (NamCore)

    file (GLOB NAM_SOURCES_TOP "${namcore_SOURCE_DIR}/NAM/*.cpp")
    file (GLOB NAM_SOURCES_SUB "${namcore_SOURCE_DIR}/NAM/*/*.cpp" "${namcore_SOURCE_DIR}/NAM/*/*/*.cpp")

    add_library (ShredNam OBJECT ${CMAKE_CURRENT_LIST_DIR}/../Source/dsp/NamModel.cpp ${NAM_SOURCES_TOP} ${NAM_SOURCES_SUB})
    target_compile_features (ShredNam PRIVATE cxx_std_20)
    set_target_properties (ShredNam PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)
    target_include_directories (ShredNam PUBLIC ${CMAKE_CURRENT_LIST_DIR}/../Source/dsp)
    target_include_directories (ShredNam PRIVATE "${namcore_SOURCE_DIR}" "${namcore_SOURCE_DIR}/NAM" "${namcore_SOURCE_DIR}/Dependencies/nlohmann")
    target_include_directories (ShredNam SYSTEM PRIVATE "${namcore_SOURCE_DIR}/Dependencies/eigen")
    target_compile_definitions (ShredNam PRIVATE NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST PUBLIC SHRED_NAM=1)
    if (WIN32)
        target_compile_definitions (ShredNam PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    endif ()
    if (MSVC)
        target_compile_options (ShredNam PRIVATE /W1 /wd4244 /wd4267 /EHsc)
    endif ()
    # The profile maths (Eigen) runs about 13% cheaper built for AVX2 and FMA (every PC since about 2013-2015), but a program built that way stops on older PCs.
    # So on Windows the program ships the engine twice, as two DLLs beside it built from the same sources (shrednam_avx2.dll and shrednam_base.dll), and
    # picks one at start-up from what the processor can run (Source/dsp/NamModelProxy.cpp). The program itself carries no NAM code; only the tests and the
    # bench link the ShredNam object library above (built for any PC).
    if (WIN32 AND MSVC)
        foreach (variant base avx2)
            add_library (shrednam_${variant} SHARED ${CMAKE_CURRENT_LIST_DIR}/../Source/dsp/NamExports.cpp
                         ${CMAKE_CURRENT_LIST_DIR}/../Source/dsp/NamModel.cpp ${NAM_SOURCES_TOP} ${NAM_SOURCES_SUB})
            target_compile_features (shrednam_${variant} PRIVATE cxx_std_20)
            set_target_properties (shrednam_${variant} PROPERTIES CXX_EXTENSIONS OFF
                                   MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"   # no Visual C++ runtime to install
                                   PREFIX "")
            target_include_directories (shrednam_${variant} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../Source/dsp "${namcore_SOURCE_DIR}" "${namcore_SOURCE_DIR}/NAM"
                                        "${namcore_SOURCE_DIR}/Dependencies/nlohmann")
            target_include_directories (shrednam_${variant} SYSTEM PRIVATE "${namcore_SOURCE_DIR}/Dependencies/eigen")
            target_compile_definitions (shrednam_${variant} PRIVATE NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST NOMINMAX WIN32_LEAN_AND_MEAN)
            target_compile_options (shrednam_${variant} PRIVATE /W1 /wd4244 /wd4267 /EHsc)
        endforeach ()
        target_compile_options (shrednam_avx2 PRIVATE /arch:AVX2)
    endif ()
    set (SHRED_NAM_CORE_DIR "${namcore_SOURCE_DIR}" CACHE INTERNAL "NeuralAmpModelerCore source folder")
endif ()

include (${CMAKE_CURRENT_LIST_DIR}/Spring.cmake)
