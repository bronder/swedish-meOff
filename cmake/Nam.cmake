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
    # The profile maths (Eigen) runs about 13% cheaper built for AVX2 and FMA (every PC since about 2013-2015). Turn off with -DSHRED_NAM_AVX2=OFF for a build that
    # also runs on older CPUs. The standalone program checks at start-up (Source/dsp/CpuCheck.cpp) and says so, rather than crashing, on a PC without AVX2.
    option (SHRED_NAM_AVX2 "Build the profile (NAM) maths for AVX2" ON)
    if (MSVC AND SHRED_NAM_AVX2)
        target_compile_options (ShredNam PRIVATE /arch:AVX2)
        set (SHRED_NAM_NEEDS_AVX2 ON CACHE INTERNAL "the NAM object files need AVX2")
    endif ()
    set (SHRED_NAM_CORE_DIR "${namcore_SOURCE_DIR}" CACHE INTERNAL "NeuralAmpModelerCore source folder")
endif ()

include (${CMAKE_CURRENT_LIST_DIR}/Spring.cmake)
